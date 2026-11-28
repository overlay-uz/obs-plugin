/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "pairing.hpp"

#include <util/base.h>
#include <plugin-support.h>

#include "../core/overlay.hpp"
#include "socket.hpp"

namespace overlay {

namespace {

const Clock::duration PING_PERIOD = std::chrono::seconds(10);
const Clock::duration SILENCE_LIMIT = std::chrono::seconds(30);
const Clock::duration WAIT_LIMIT = std::chrono::minutes(11); // сервер сам закрывает на 10-й минуте

} // namespace

void Pairing::start(PairingOptions given)
{
	cancel();

	options = std::move(given);
	running = true;
	thread = std::thread(&Pairing::run, this);
}

void Pairing::cancel()
{
	running = false;

	if (thread.joinable()) {
		thread.join();
	}
}

/*
 * run — поток привязки: код, ожидание подтверждения, токен.
 *
 * Заметки:
 * - Исключение не выходит из потока и не роняет OBS: привязка кончается, как после обрыва.
 */
void Pairing::run()
{
	bool got_code = false;
	bool got_token = false;
	int close_code = NO_CLOSE_CODE;
	long refused = 0;

	try {
		Socket socket;
		SocketOptions socket_options;

		socket_options.url = pair_socket_url(options.server);
		socket_options.keep_going = &running;

		if (!socket.open(socket_options)) {
			refused = socket.status();
			obs_log(LOG_WARNING, "pairing: %s (HTTP %ld)", socket.reason().c_str(), refused);
		} else {
			OnMessage on_message = [this, &got_code, &got_token](const std::string &message) {
				PairFrame frame = parse_pair_frame(message);

				if (frame.kind == PairKind::Code) {
					got_code = true;
					options.code(frame.code);
				}

				if (frame.kind == PairKind::ShowCode) {
					options.show_code();
				}

				if (frame.kind == PairKind::Paired) {
					got_token = true;
					options.paired(frame.token);
				}

				return !got_token;
			};
			Clock::time_point start = Clock::now();
			Clock::time_point last_ping = start;
			bool alive = socket.send_text(options.hello());

			while (running && alive) {
				socket.wait_readable();
				alive = socket.pump(on_message);

				Clock::time_point now = Clock::now();

				if (alive && now - last_ping >= PING_PERIOD) {
					alive = socket.ping();
					last_ping = now;
				}

				bool silent = now - socket.last_heard() >= SILENCE_LIMIT;

				alive = alive && !silent && now - start < WAIT_LIMIT;
			}

			close_code = socket.close_code();

			if (!running) {
				socket.say_goodbye();
			}
		}
	} catch (...) {
		obs_log(LOG_ERROR, "pairing failed inside the plugin");
	}

	if (running && !got_token) {
		options.ended(refused != 0 ? pair_refused(refused) : pair_end(got_code, close_code));
	}
}

} // namespace overlay
