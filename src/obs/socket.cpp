/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "socket.hpp"

#include "../core/socket_wait.hpp"

namespace overlay {

namespace {

const long CONNECT_TIMEOUT_MS = 10000;                       // TCP и TLS
const Clock::duration OPEN_LIMIT = std::chrono::seconds(15); // всё рукопожатие, с ответом на апгрейд
const Clock::duration SEND_LIMIT = std::chrono::seconds(5);  // сколько ждать, пока сокет примет кадр
const std::chrono::milliseconds WAIT_LIMIT(20);              // сон над сокетом между проходами
const size_t MESSAGE_LIMIT = 1024 * 1024;

} // namespace

Socket::~Socket()
{
	if (curl != nullptr) {
		curl_easy_cleanup(curl);
	}

	curl_slist_free_all(headers);
}

bool Socket::open(const SocketOptions &options)
{
	keep_going = options.keep_going;
	curl = curl_easy_init();

	if (curl == nullptr) {
		last_reason = "libcurl has no handle";

		return false;
	}

	if (!options.bearer.empty()) {
		std::string header = "Authorization: Bearer " + options.bearer;

		headers = curl_slist_append(headers, header.c_str());
		curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
	}

	curl_easy_setopt(curl, CURLOPT_URL, options.url.c_str());
	curl_easy_setopt(curl, CURLOPT_CONNECT_ONLY, 2L);
	curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, CONNECT_TIMEOUT_MS);
	curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
	// поиск имени libcurl не отменяет: без этого обрыв ждал бы ответа DNS, а его ждёт окно OBS
	curl_easy_setopt(curl, CURLOPT_QUICK_EXIT, 1L);
	curl_easy_setopt(curl, CURLOPT_USERAGENT, "overlay-uz-plugin");
	curl_easy_setopt(curl, CURLOPT_SSL_OPTIONS, static_cast<long>(CURLSSLOPT_REVOKE_BEST_EFFORT));
	curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
	curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, on_progress);
	curl_easy_setopt(curl, CURLOPT_XFERINFODATA, this);

	open_deadline = Clock::now() + OPEN_LIMIT;

	CURLcode code = curl_easy_perform(curl);
	bool too_long = Clock::now() >= open_deadline;

	open_deadline = Clock::time_point::max();
	curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &http_status);

	if (code != CURLE_OK) {
		last_reason = too_long ? "the server did not finish the handshake in 15 s" : curl_easy_strerror(code);

		return false;
	}

	heard_at = Clock::now();

	return true;
}

/*
 * pump — читает, пока есть что читать.
 *
 * Заметки:
 * - Сообщение может прийти кусками (`bytesleft`) и частями (`CURLWS_CONT`): оно собирается целиком,
 *   не больше 1 МБ.
 * - На пинг сервера libcurl отвечает сама.
 */
bool Socket::pump(const OnMessage &on_message)
{
	char buffer[65536];

	while (keep_going == nullptr || *keep_going) {
		size_t got = 0;
		const curl_ws_frame *meta = nullptr;
		CURLcode code = curl_ws_recv(curl, buffer, sizeof(buffer), &got, &meta);

		if (code == CURLE_AGAIN) {
			return true;
		}

		if (code != CURLE_OK || meta == nullptr) {
			last_reason = curl_easy_strerror(code);

			return false;
		}

		heard_at = Clock::now();

		if ((meta->flags & CURLWS_CLOSE) != 0) {
			last_close_code = close_code_of(buffer, got);
			last_reason = "the server closed the link with code " + std::to_string(last_close_code);

			return false;
		}

		if ((meta->flags & (CURLWS_PING | CURLWS_PONG)) != 0) {
			continue;
		}

		message.append(buffer, got);

		if (message.size() > MESSAGE_LIMIT) {
			last_reason = "the server sent a message over 1 MB";

			return false;
		}

		bool whole = meta->bytesleft == 0 && (meta->flags & CURLWS_CONT) == 0;

		if (whole) {
			std::string finished;

			finished.swap(message);

			if (!on_message(finished)) {
				return false;
			}
		}
	}

	return true;
}

void Socket::wait_readable()
{
	wait_socket(false);
}

bool Socket::send_text(const std::string &frame)
{
	return send_raw(frame, CURLWS_TEXT);
}

bool Socket::ping()
{
	return send_raw("", CURLWS_PING);
}

void Socket::say_goodbye()
{
	const char payload[] = {0x03, static_cast<char>(0xe8)};
	size_t sent = 0;

	curl_ws_send(curl, payload, sizeof(payload), &sent, 0, CURLWS_CLOSE);
}

/*
 * send_raw — отправляет кадр; libcurl может взять его не весь.
 *
 * Заметки:
 * - Остаток досылается, пока сокет не примет его или не пройдут 5 с.
 */
bool Socket::send_raw(const std::string &frame, unsigned int flags)
{
	size_t offset = 0;
	Clock::time_point deadline = Clock::now() + SEND_LIMIT;

	while (keep_going == nullptr || *keep_going) {
		size_t sent = 0;
		CURLcode code = curl_ws_send(curl, frame.data() + offset, frame.size() - offset, &sent, 0, flags);

		offset += sent;

		if (code == CURLE_OK && offset >= frame.size()) {
			return true;
		}

		if (code != CURLE_OK && code != CURLE_AGAIN) {
			last_reason = curl_easy_strerror(code);

			return false;
		}

		if (Clock::now() >= deadline) {
			last_reason = "the server does not take frames";

			return false;
		}

		wait_socket(true);
	}

	return false;
}

void Socket::wait_socket(bool writing)
{
	curl_socket_t link_socket = CURL_SOCKET_BAD;

	curl_easy_getinfo(curl, CURLINFO_ACTIVESOCKET, &link_socket);

	if (link_socket == CURL_SOCKET_BAD) {
		return;
	}

	wait_ready(static_cast<SocketHandle>(link_socket), writing ? Wanted::Write : Wanted::Read, WAIT_LIMIT);
}

/* on_progress — libcurl спрашивает, продолжать ли рукопожатие: срок вышел или плагин встал — нет. */
int Socket::on_progress(void *param, curl_off_t, curl_off_t, curl_off_t, curl_off_t)
{
	const Socket *socket = static_cast<const Socket *>(param);

	bool wanted = socket->keep_going == nullptr || *socket->keep_going;

	return wanted && Clock::now() < socket->open_deadline ? 0 : 1;
}

} // namespace overlay
