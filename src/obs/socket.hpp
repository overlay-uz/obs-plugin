/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <atomic>
#include <functional>
#include <string>

#include <curl/curl.h>

#include "../core/backoff.hpp"

namespace overlay {

/* SocketOptions — куда звонить, чем представиться и когда бросить попытку. */
struct SocketOptions {
	std::string url;
	std::string bearer;
	const std::atomic<bool> *keep_going = nullptr;
};

/* OnMessage — целое сообщение сервера; ложь — связь пора кончать. */
using OnMessage = std::function<bool(const std::string &message)>;

/*
 * Socket — WebSocket к серверу на libcurl, которую OBS везёт с собой (TLS через Schannel Windows).
 *
 * Заметки:
 * - `CURLSSLOPT_REVOKE_BEST_EFFORT`: у Let's Encrypt нет OCSP, а Schannel проверяет отзыв.
 * - Токен идёт только заголовком `Authorization`, не в адресе, и в журнал не попадает.
 * - Рукопожатие ограничено 15 с через обратный вызов прогресса, а не `CURLOPT_TIMEOUT_MS`: этот срок
 *   libcurl считает и в отправке по WebSocket (`ws.c`), и он оборвал бы живую связь.
 */
class Socket {
public:
	Socket() = default;
	Socket(const Socket &) = delete;
	Socket &operator=(const Socket &) = delete;
	~Socket();

	/* open — позвонить; ложь — не вышло, причина в `reason`. */
	bool open(const SocketOptions &options);

	/* pump — прочитать всё, что уже пришло; ложь — связь кончилась. */
	bool pump(const OnMessage &on_message);

	/* wait_readable — ждать данные сервера, не дольше 20 мс. */
	void wait_readable();

	/* send_text — отправить кадр целиком; ложь — связь кончилась. */
	bool send_text(const std::string &frame);

	/* ping — пинг протокола; ложь — связь кончилась. */
	bool ping();

	/* say_goodbye — кадр закрытия 1000, без ожидания ответа. */
	void say_goodbye();

	/* status — код HTTP ответа на апгрейд; 0 — ответа не было. */
	long status() const { return http_status; }

	/* close_code — код из кадра закрытия сервера; `NO_CLOSE_CODE` — связь просто оборвалась. */
	int close_code() const { return last_close_code; }

	/* reason — слова о том, почему связь кончилась. */
	const std::string &reason() const { return last_reason; }

	/* last_heard — когда сервер в последний раз что-то прислал. */
	Clock::time_point last_heard() const { return heard_at; }

private:
	bool send_raw(const std::string &frame, unsigned int flags);
	void wait_socket(bool writing);

	static int on_progress(void *param, curl_off_t, curl_off_t, curl_off_t, curl_off_t);

	CURL *curl = nullptr;
	curl_slist *headers = nullptr;
	const std::atomic<bool> *keep_going = nullptr;
	std::string message;
	std::string last_reason;
	int last_close_code = NO_CLOSE_CODE;
	long http_status = 0;
	Clock::time_point heard_at;
	Clock::time_point open_deadline = Clock::time_point::max();
};

} // namespace overlay
