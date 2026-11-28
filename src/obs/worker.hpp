/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <atomic>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <string>
#include <thread>

#include "../core/dispatch.hpp"
#include "../core/queue.hpp"
#include "../core/refusals.hpp"

namespace overlay {

/* WorkerOptions — кто выполняет запросы и куда отдавать ответ. */
struct WorkerOptions {
	Handlers handlers;
	std::function<void(long long session, std::string reply)> reply;
};

/*
 * Worker — поток запросов сервера: связь только кладёт кадр, ответ ждёт здесь.
 *
 * Заметки:
 * - Запрос к OBS может ждать графику или интерфейс; поток связи при этом читает и пингует.
 * - В журнал идут тип запроса и код итога, данных нет никогда: там может оказаться секрет. Отказы и
 *   кадры без id — не чаще строки в минуту с их числом (`RefusalTally`).
 */
class Worker {
public:
	/* start — запустить поток. */
	void start(WorkerOptions options);

	/* stop — остановить поток; можно звать повторно. */
	void stop();

	/* offer — положить кадр запроса; ложь — очередь полна. */
	bool offer(long long session, const std::string &frame);

	/* forget — связь кончилась: забыть всё, что ещё ждёт. */
	void forget();

private:
	void run();
	void handle(long long session, const std::string &frame);

	WorkerOptions options;
	std::thread thread;
	std::mutex mutex;
	std::condition_variable wake;
	std::atomic<bool> running{false};
	WorkQueue queue;
	long long session = 0;
	RefusalTally refusals;
	RefusalTally drops;
};

} // namespace overlay
