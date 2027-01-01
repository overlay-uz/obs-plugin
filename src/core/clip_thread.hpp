/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

namespace overlay::clip {

/*
 * FileThread — поток файлов клипов: одна работа за раз, по порядку; итог забирает поток интерфейса.
 *
 * Заметки:
 * - Потока нет, пока не пришла первая работа: закрытый флаг не стоит ничего.
 * - На выходе (`drain`) очередь не бросается, а доигрывается с поднятым флагом: резка по нему кончается сразу, а
 *   удаление и индекс успевают.
 */
class FileThread {
public:
	using Done = std::function<void()>;
	using Work = std::function<Done(const std::atomic<bool> &stop)>;

	/* wake — итог готов: позвать `take_done` в своём потоке; зовётся из потока файлов. */
	explicit FileThread(std::function<void()> wake);
	~FileThread();

	FileThread(const FileThread &) = delete;
	FileThread &operator=(const FileThread &) = delete;

	/* run — поставить работу; после `stop` — ничего. */
	void run(Work work);

	/* take_done — итоги сделанного, по порядку. */
	std::vector<Done> take_done();

	/* drain — поднять флаг и дождаться пустой очереди; работы после него ещё принимаются. */
	void drain();

	/* stop — дождаться потока; можно звать повторно. */
	void stop();

	/* started — есть ли поток. */
	bool started();

private:
	void live();

	const std::function<void()> wake;
	std::mutex mutex;
	std::condition_variable changed;
	std::deque<Work> queue;
	std::vector<Done> done;
	std::thread thread;
	std::atomic<bool> stopping{false};
	bool working = false;
	bool closed = false;
};

} // namespace overlay::clip
