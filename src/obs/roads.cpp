/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "roads.hpp"

#include <system_error>

#include "../core/frame.hpp"

namespace overlay {

namespace {

const size_t DUE_BYTES = 256 * 1024; // байт дорог за один проход связи: её события не ждут за ними
const size_t READ_BYTES = 16 * 1024; // байт за одно чтение соединения
const size_t READS_AT_ONCE = 8;      // чтений одной дороги за проход: остальные не ждут
const int BUSY_WAIT_MS = 250;        // дороги есть: сроки книги проверяются не реже
const int QUIET_WAIT_MS = 60 * 1000; // дорог нет: поток спит до просьбы

/* reason_of — чем кончилось соединение, словом договора. */
const char *reason_of(CURLcode code)
{
	switch (code) {
	case CURLE_COULDNT_RESOLVE_HOST:
	case CURLE_COULDNT_RESOLVE_PROXY:
		return road::NAME_UNKNOWN;
	case CURLE_OPERATION_TIMEDOUT:
		return road::TIMED_OUT;
	default:
		return road::UNREACHABLE;
	}
}

} // namespace

Roads::Roads(Say given) : say(std::move(given)) {}

Roads::~Roads()
{
	stop();
}

road::RoadHandlers Roads::handlers(long long life)
{
	road::RoadHandlers made;

	made.open = [this, life](long long road, const std::string &place) {
		return open({road, life}, place);
	};
	made.send = [this, life](long long road, const std::string &bytes) {
		Answer answer;

		{
			std::lock_guard<std::mutex> lock(mutex);

			answer = book.send({road, life}, bytes, Clock::now());
		}

		wake();

		return answer;
	};
	made.close = [this, life](long long road) {
		Answer answer;

		{
			std::lock_guard<std::mutex> lock(mutex);

			answer = book.close({road, life});
		}

		wake();

		return answer;
	};

	return made;
}

/* open — дорога в книге; первая просьба заводит поток, если OBS ещё не выходит. Поток не встал — дороги нет. */
Answer Roads::open(const road::Call &call, const std::string &place)
{
	std::unique_lock<std::mutex> lock(mutex);

	if (closed) {
		return Answer();
	}

	if (!running && !stand_up()) {
		say("the donation roads cannot start: no memory or no thread");

		return road::refused(road::UNREACHABLE);
	}

	Answer answer = book.open(call, place, Clock::now());

	lock.unlock();
	wake();

	return answer;
}

/* stand_up — завести поток дорог; ложь — не вышло, и следующая просьба попробует снова. */
bool Roads::stand_up()
{
	multi = curl_multi_init();

	if (multi == nullptr) {
		return false;
	}

	try {
		thread = std::thread(&Roads::run, this);
	} catch (const std::system_error &) {
		curl_multi_cleanup(multi);
		multi = nullptr;

		return false;
	}

	running = true;

	return true;
}

/* wake — поток дорог смотрит в книгу сейчас. */
void Roads::wake()
{
	if (running) {
		curl_multi_wakeup(multi);
	}
}

std::vector<std::string> Roads::due()
{
	std::vector<road::Event> events;
	std::vector<std::string> frames;

	{
		std::lock_guard<std::mutex> lock(mutex);

		events = book.due(DUE_BYTES);
	}

	for (const road::Event &event : events) {
		frames.push_back(event_frame(event.type, event.data));
	}

	if (!frames.empty()) {
		wake();
	}

	return frames;
}

void Roads::link_ended(long long life)
{
	{
		std::lock_guard<std::mutex> lock(mutex);

		book.end(life);
	}

	wake();
}

void Roads::stop()
{
	{
		std::lock_guard<std::mutex> lock(mutex);

		closed = true;
		book.forget();
	}

	if (!running) {
		return;
	}

	leaving = true;
	curl_multi_wakeup(multi);
	thread.join();
	running = false;
	curl_multi_cleanup(multi);
	multi = nullptr;
}

/*
 * run — поток дорог: просьбы книги, соединения, байты в обе стороны, сон до следующего дела.
 *
 * Заметки:
 * - Исключение не выходит из потока и не роняет OBS: дороги этого прохода закрыты, поток живёт.
 */
void Roads::run()
{
	while (!leaving) {
		try {
			turn();
		} catch (...) {
			say("the donation roads failed inside the plugin");

			std::lock_guard<std::mutex> lock(mutex);

			book.forget();
		}

		std::vector<curl_waitfd> extra = waits();

		CURLMcode slept = curl_multi_poll(multi, extra.data(), static_cast<unsigned int>(extra.size()),
						  wires.empty() ? QUIET_WAIT_MS : BUSY_WAIT_MS, nullptr);

		// с ошибкой он отвечает сразу: без сна поток занял бы целое ядро
		if (slept != CURLM_OK) {
			std::this_thread::sleep_for(Milliseconds(BUSY_WAIT_MS));
		}
	}

	for (auto &entry : wires) {
		drop(entry.second);
	}

	wires.clear();
}

/* turn — один проход: что закрыть, что начать, что соединилось, что нести. */
void Roads::turn()
{
	std::vector<road::Start> starts;
	std::vector<road::Note> notes;

	{
		std::lock_guard<std::mutex> lock(mutex);

		book.tick(Clock::now());
		starts = book.starts();
		notes = book.notes();
	}

	for (const road::Note &note : notes) {
		say("a donation road to " + note.place + ": " + note.word);
	}

	drop_gone();

	for (const road::Start &start : starts) {
		begin(start);
	}

	int left = 0;

	curl_multi_perform(multi, &left);
	settle();

	for (auto &[id, wire] : wires) {
		if (wire.standing) {
			carry(id, wire);
		}
	}
}

/* drop_gone — соединения дорог, которых в книге больше нет. */
void Roads::drop_gone()
{
	for (auto entry = wires.begin(); entry != wires.end();) {
		bool alive = false;

		{
			std::lock_guard<std::mutex> lock(mutex);

			alive = book.alive(entry->first);
		}

		if (alive) {
			++entry;

			continue;
		}

		drop(entry->second);
		entry = wires.erase(entry);
	}
}

/*
 * begin — голое соединение TCP к хосту места: ни TLS, ни запроса libcurl не говорит.
 *
 * Заметки:
 * - Прокси libcurl берёт из `http_proxy` и `ALL_PROXY`, и дорога идёт сквозь него (`CURLOPT_HTTPPROXYTUNNEL`). Связь
 *   плагина (`wss://`) читает `https_proxy`, `HTTPS_PROXY` и `ALL_PROXY`: где назван только он, дорога идёт прямо.
 */
void Roads::begin(const road::Start &start)
{
	CURL *curl = curl_easy_init();

	if (curl == nullptr) {
		end(start.id, road::UNREACHABLE);

		return;
	}

	std::string address = "http://" + start.host + ":" + std::to_string(road::PORT);
	long limit = static_cast<long>(std::chrono::duration_cast<Milliseconds>(road::CONNECT_LIMIT).count());

	curl_easy_setopt(curl, CURLOPT_URL, address.c_str());
	curl_easy_setopt(curl, CURLOPT_CONNECT_ONLY, 1L);
	curl_easy_setopt(curl, CURLOPT_HTTPPROXYTUNNEL, 1L);
	curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, limit);
	curl_easy_setopt(curl, CURLOPT_FRESH_CONNECT, 1L);
	curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
	// поиск имени libcurl не отменяет: без этого выход из OBS ждал бы ответа DNS
	curl_easy_setopt(curl, CURLOPT_QUICK_EXIT, 1L);
	curl_easy_setopt(curl, CURLOPT_PRIVATE, reinterpret_cast<void *>(static_cast<intptr_t>(start.id)));

	wires[start.id].curl = curl;
	curl_multi_add_handle(multi, curl);
}

/* settle — чем кончились соединения этого прохода. */
void Roads::settle()
{
	int left = 0;

	for (CURLMsg *message = curl_multi_info_read(multi, &left); message != nullptr;
	     message = curl_multi_info_read(multi, &left)) {
		if (message->msg != CURLMSG_DONE) {
			continue;
		}

		void *mark = nullptr;
		CURLcode code = message->data.result;

		curl_easy_getinfo(message->easy_handle, CURLINFO_PRIVATE, &mark);

		long long id = static_cast<long long>(reinterpret_cast<intptr_t>(mark));

		if (code != CURLE_OK) {
			end(id, reason_of(code));

			continue;
		}

		wires[id].standing = true;

		std::lock_guard<std::mutex> lock(mutex);

		book.connected(id, Clock::now());
	}
}

void Roads::carry(long long id, Wire &wire)
{
	if (write_out(id, wire)) {
		read_in(id, wire);
	}
}

/* write_out — что ждёт места, сколько оно берёт сейчас; ложь — соединения больше нет. */
bool Roads::write_out(long long id, Wire &wire)
{
	std::string bytes;

	{
		std::lock_guard<std::mutex> lock(mutex);

		bytes = book.to_write(id);
	}

	if (bytes.empty()) {
		return true;
	}

	size_t sent = 0;
	CURLcode code = curl_easy_send(wire.curl, bytes.data(), bytes.size(), &sent);

	if (code != CURLE_OK && code != CURLE_AGAIN) {
		end(id, road::BROKEN);

		return false;
	}

	std::lock_guard<std::mutex> lock(mutex);

	book.wrote(id, sent, Clock::now());

	return true;
}

/* read_in — что пришло с места, пока книге есть куда его класть. */
void Roads::read_in(long long id, Wire &wire)
{
	char buffer[READ_BYTES];

	for (size_t reads = 0; reads < READS_AT_ONCE; reads++) {
		{
			std::lock_guard<std::mutex> lock(mutex);

			if (!book.wants_read(id)) {
				return;
			}
		}

		size_t got = 0;
		CURLcode code = curl_easy_recv(wire.curl, buffer, sizeof(buffer), &got);

		if (code == CURLE_AGAIN) {
			return;
		}

		if (code != CURLE_OK || got == 0) {
			end(id, code == CURLE_OK ? road::DONE : road::BROKEN);

			return;
		}

		std::lock_guard<std::mutex> lock(mutex);

		book.heard(id, std::string(buffer, got), Clock::now());
	}
}

/* end — дороги больше нет: причина — в книгу, соединение закроет следующий проход. */
void Roads::end(long long id, const char *reason)
{
	std::lock_guard<std::mutex> lock(mutex);

	book.failed(id, reason);
}

/* waits — чего ждут живые соединения: байт с места, пока им есть куда лечь, и готовности взять наши. */
std::vector<curl_waitfd> Roads::waits()
{
	std::vector<curl_waitfd> list;
	std::lock_guard<std::mutex> lock(mutex);

	for (auto &[id, wire] : wires) {
		curl_socket_t handle = CURL_SOCKET_BAD;

		if (!wire.standing || curl_easy_getinfo(wire.curl, CURLINFO_ACTIVESOCKET, &handle) != CURLE_OK ||
		    handle == CURL_SOCKET_BAD) {
			continue;
		}

		curl_waitfd one = {};

		one.fd = handle;
		one.events = static_cast<short>((book.wants_read(id) ? CURL_WAIT_POLLIN : 0) |
						(book.to_write(id).empty() ? 0 : CURL_WAIT_POLLOUT));

		if (one.events != 0) {
			list.push_back(one);
		}
	}

	return list;
}

/* drop — соединение закрыто. */
void Roads::drop(Wire &wire)
{
	curl_multi_remove_handle(multi, wire.curl);
	curl_easy_cleanup(wire.curl);
	wire.curl = nullptr;
}

} // namespace overlay
