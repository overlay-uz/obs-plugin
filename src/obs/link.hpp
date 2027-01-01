/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "../core/backoff.hpp"
#include "../core/hello_gate.hpp"
#include "socket.hpp"

namespace overlay {

/* LinkState — что показать в доке о связи. */
enum class LinkState { Connected, Lost, Replaced };

/* LinkOptions — куда звонить, куда отдавать запросы и кому рассказывать о связи. */
struct LinkOptions {
	std::string server;
	std::string bearer;
	std::function<std::string()> hello;
	std::function<void()> greeted; // hello ушёл: можно говорить о себе (состояние целей и холста)
	std::function<bool(long long session, const std::string &frame)> offer;
	std::function<void(long long session)> ended;
	std::function<std::vector<std::string>()> due;
	std::function<std::vector<std::string>()> bytes; // кадры дорог (`Roads`): из них не теряется ни один
	std::function<void(LinkState state)> state;
	std::function<void()> revoked;
};

/*
 * Link — связь плагина с сервером: плагин сам звонит по WebSocket с токеном устройства и держит
 * связь.
 *
 * Заметки:
 * - Поток связи только читает, пишет и пингует: запросы уходят в поток запросов (`Worker`), где их
 *   ответ может ждать сколько угодно, не задерживая пинги.
 * - После конца связи — `plan_redial`: только 4002 забирает токен и кончает звонки (`revoked`).
 * - События не копятся без связи: после переподключения сервер спрашивает состояние заново.
 */
class Link {
public:
	/* start — начать звонить серверу. */
	void start(LinkOptions options);

	/* stop — закрыть связь и дождаться потока; можно звать повторно. */
	void stop();

	/* send_frame — кадр события серверу, из любого потока. */
	void send_frame(std::string frame);

	/* send_reply — ответ на запрос жизни связи `session`; другая жизнь его уже не ждёт. */
	void send_reply(long long session, std::string frame);

private:
	void run();
	int live_once(Backoff &backoff);
	void serve(Socket &socket);
	void end_life();
	bool take_message(Socket &socket, const std::string &message);
	bool flush(Socket &socket);
	void note(const std::string &reason);
	void wait(Milliseconds delay);

	LinkOptions options;
	std::thread thread;
	std::mutex mutex;
	std::condition_variable wake;
	std::atomic<bool> running{false};
	std::deque<std::string> outgoing;
	HelloGate gate; // кадры новой жизни ждут, пока уйдёт hello
	bool open = false;
	long long session = 0;
	long long dropped = 0;
	std::string last_reason;
};

} // namespace overlay
