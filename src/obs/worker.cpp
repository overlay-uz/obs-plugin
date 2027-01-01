/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "worker.hpp"

#include <util/base.h>
#include <plugin-support.h>

#include "../core/frame.hpp"

namespace overlay {

namespace {

const size_t LOG_TYPE_LIMIT = 64;

} // namespace

void Worker::start(WorkerOptions given)
{
	stop();

	options = std::move(given);
	running = true;
	thread = std::thread(&Worker::run, this);
}

void Worker::stop()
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

bool Worker::offer(long long frame_session, const std::string &frame)
{
	std::string type = frame_type(frame);

	{
		std::lock_guard<std::mutex> lock(mutex);

		if (!queue.push(type, frame)) {
			return false;
		}

		session = frame_session;
	}

	wake.notify_one();

	return true;
}

void Worker::forget()
{
	std::lock_guard<std::mutex> lock(mutex);

	queue.clear();
}

/*
 * run — поток запросов: взять кадр, выполнить, отдать ответ.
 *
 * Заметки:
 * - Исключение не выходит из потока и не роняет OBS: один кривой запрос теряет только свой ответ,
 *   а сервер судит его по своему сроку.
 */
void Worker::run()
{
	while (running) {
		std::string frame;
		long long frame_session = 0;
		bool taken = false;

		{
			std::unique_lock<std::mutex> lock(mutex);

			wake.wait(lock, [this, &frame, &taken] {
				taken = queue.pop(frame);

				return taken || !running;
			});
			frame_session = session;
		}

		if (!taken) {
			continue;
		}

		try {
			handle(frame_session, frame);
		} catch (...) {
			obs_log(LOG_ERROR, "a request failed inside the plugin");
		}
	}
}

void Worker::handle(long long frame_session, const std::string &frame)
{
	in_hand = frame_session;

	Handled handled = handle_frame(frame, options.handlers);
	std::string type = printable(handled.type, LOG_TYPE_LIMIT);
	Clock::time_point now = Clock::now();

	if (handled.refused && refusals.note(type, handled.code, now)) {
		const RefusalLine &line = refusals.line();

		obs_log(LOG_WARNING, "refused %d requests since the last line, the last \"%s\": code %d", line.count,
			line.type.c_str(), line.code);
	}

	if (handled.reply.empty()) {
		if (drops.note(type, BAD_FRAME_CODE, now)) {
			obs_log(LOG_WARNING, "dropped %d frames without an id since the last line", drops.line().count);
		}

		return;
	}

	options.reply(frame_session, std::move(handled.reply));
}

} // namespace overlay
