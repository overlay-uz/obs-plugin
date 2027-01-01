/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "link.hpp"

#include <random>

#include <util/base.h>
#include <plugin-support.h>

#include "../core/config.hpp"
#include "../core/frame.hpp"

namespace overlay {

namespace {

const Clock::duration PING_PERIOD = std::chrono::seconds(10);
const Clock::duration SILENCE_LIMIT = std::chrono::seconds(30);
const size_t QUEUE_LIMIT = 1000;

} // namespace

void Link::start(LinkOptions given)
{
	stop();

	options = std::move(given);
	last_reason.clear();
	running = true;
	thread = std::thread(&Link::run, this);
}

void Link::stop()
{
	{
		std::lock_guard<std::mutex> lock(mutex);

		running = false;
	}

	wake.notify_all();

	if (thread.joinable()) {
		thread.join();
	}
}

void Link::send_frame(std::string frame)
{
	std::lock_guard<std::mutex> lock(mutex);

	if (!open || gate.hold(frame)) {
		return;
	}

	if (outgoing.size() >= QUEUE_LIMIT) {
		dropped++;

		return;
	}

	outgoing.push_back(std::move(frame));
}

void Link::send_reply(long long reply_session, std::string frame)
{
	std::lock_guard<std::mutex> lock(mutex);

	if (open && reply_session == session) {
		outgoing.push_back(std::move(frame));
	}
}

/*
 * run — поток связи: позвонить, служить, пока связь жива, решить по коду закрытия, снова.
 *
 * Заметки:
 * - Исключение не выходит из потока и не роняет OBS: оно в журнал, связь звонит заново.
 */
void Link::run()
{
	Backoff backoff;
	std::mt19937_64 generator{std::random_device{}()};

	obs_log(LOG_INFO, "dialing %s", where(options.server).c_str());

	while (running) {
		RedialInput input;

		try {
			input.close_code = live_once(backoff);
		} catch (...) {
			note("the link failed inside the plugin");
			end_life();
		}

		input.now = Clock::now();
		input.random = [&generator](Milliseconds limit) {
			return Milliseconds(std::uniform_int_distribution<long long>(0, limit.count())(generator));
		};

		Redial redial = plan_redial(input, backoff);

		if (redial.drop_token) {
			obs_log(LOG_WARNING, "the server says this device is gone: the token is dropped");
			options.revoked();

			return;
		}

		if (running) {
			options.state(input.close_code == CLOSE_REPLACED ? LinkState::Replaced : LinkState::Lost);
			wait(redial.wait);
		}
	}
}

/* live_once — одна жизнь связи; возвращает код закрытия сервера. */
int Link::live_once(Backoff &backoff)
{
	Socket socket;
	SocketOptions socket_options;

	socket_options.url = options.server;
	socket_options.bearer = options.bearer;
	socket_options.keep_going = &running;

	if (!socket.open(socket_options)) {
		note(socket.reason());

		return socket.close_code();
	}

	backoff.opened(Clock::now());
	serve(socket);

	if (!running) {
		socket.say_goodbye();
	}

	return socket.close_code();
}

/*
 * serve — первый кадр, затем по кругу чтение, отправка очереди и пинг.
 *
 * Заметки:
 * - Сокет ждётся не дольше 20 мс: события из очереди уходят не позже этого.
 * - От сервера 30 с ни кадра, ни понга — связь считается мёртвой, полуоткрытый сокет не держит её.
 */
void Link::serve(Socket &socket)
{
	Clock::time_point last_ping = Clock::now();

	last_reason.clear();

	obs_log(LOG_INFO, "connected to %s", where(options.server).c_str());

	{
		std::lock_guard<std::mutex> lock(mutex);

		outgoing.clear();
		gate.close();
		open = true;
		dropped = 0;
		session++;
	}

	options.state(LinkState::Connected);

	bool alive = socket.send_text(options.hello());

	{
		std::lock_guard<std::mutex> lock(mutex);

		for (std::string &frame : gate.open()) {
			outgoing.push_back(std::move(frame));
		}
	}

	if (alive && options.greeted) {
		options.greeted();
	}
	OnMessage on_message = [this, &socket](const std::string &message) {
		return take_message(socket, message);
	};

	while (running && alive) {
		socket.wait_readable();

		alive = socket.pump(on_message) && flush(socket);

		Clock::time_point now = Clock::now();

		if (alive && now - last_ping >= PING_PERIOD) {
			alive = socket.ping();
			last_ping = now;
		}

		if (alive && now - socket.last_heard() >= SILENCE_LIMIT) {
			note("the server is silent");
			alive = false;
		}
	}

	if (!socket.reason().empty()) {
		note(socket.reason());
	}

	end_life();
}

/* end_life — жизнь связи кончилась: запросы и события этой жизни больше никто не ждёт. */
void Link::end_life()
{
	options.ended(session);

	std::lock_guard<std::mutex> lock(mutex);

	open = false;
	outgoing.clear();

	if (dropped > 0) {
		obs_log(LOG_WARNING, "dropped %lld events: the server read them too slowly", dropped);
	}
}

/* take_message — запрос сервера в поток запросов; места нет — сразу 901, сервер спросит снова. */
bool Link::take_message(Socket &socket, const std::string &message)
{
	long long current = 0;

	{
		std::lock_guard<std::mutex> lock(mutex);

		current = session;
	}

	if (options.offer(current, message)) {
		return true;
	}

	std::string busy = busy_frame(message);

	return busy.empty() || socket.send_text(busy);
}

bool Link::flush(Socket &socket)
{
	std::deque<std::string> frames;

	for (std::string &frame : options.due()) {
		send_frame(std::move(frame));
	}

	{
		std::lock_guard<std::mutex> lock(mutex);

		frames.swap(outgoing);
	}

	for (std::string &frame : options.bytes()) {
		frames.push_back(std::move(frame));
	}

	for (const std::string &frame : frames) {
		if (!socket.send_text(frame)) {
			return false;
		}
	}

	return true;
}

void Link::note(const std::string &reason)
{
	if (reason == last_reason) {
		return;
	}

	last_reason = reason;
	obs_log(LOG_WARNING, "link to %s: %s", where(options.server).c_str(), reason.c_str());
}

void Link::wait(Milliseconds delay)
{
	std::unique_lock<std::mutex> lock(mutex);

	wake.wait_for(lock, delay, [this] { return !running; });
}

} // namespace overlay
