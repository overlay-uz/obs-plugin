/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "clip_thread.hpp"

#include <utility>

namespace overlay::clip {

namespace {

/* run_safely — работа, что бросила, кончилась без итога: поток файлов живёт дальше. */
FileThread::Done run_safely(const FileThread::Work &work, const std::atomic<bool> &stop)
{
	try {
		return work(stop);
	} catch (...) {
		return nullptr;
	}
}

} // namespace

FileThread::FileThread(std::function<void()> given) : wake(std::move(given)) {}

FileThread::~FileThread()
{
	stop();
}

void FileThread::run(Work work)
{
	{
		std::lock_guard<std::mutex> lock(mutex);

		if (closed) {
			return;
		}

		queue.push_back(std::move(work));

		if (!thread.joinable()) {
			thread = std::thread([this] { live(); });
		}
	}

	changed.notify_all();
}

std::vector<FileThread::Done> FileThread::take_done()
{
	std::lock_guard<std::mutex> lock(mutex);

	return std::exchange(done, {});
}

void FileThread::drain()
{
	std::unique_lock<std::mutex> lock(mutex);

	stopping = true;
	changed.wait(lock, [this] { return queue.empty() && !working; });
}

void FileThread::stop()
{
	std::thread last;

	{
		std::lock_guard<std::mutex> lock(mutex);

		stopping = true;
		closed = true;
		last = std::move(thread);
	}

	changed.notify_all();

	if (last.joinable()) {
		last.join();
	}
}

bool FileThread::started()
{
	std::lock_guard<std::mutex> lock(mutex);

	return thread.joinable();
}

/* live — жизнь потока: работа, её итог, следующая; кончается, когда закрыт и очередь пуста. */
void FileThread::live()
{
	std::unique_lock<std::mutex> lock(mutex);

	for (;;) {
		changed.wait(lock, [this] { return closed || !queue.empty(); });

		if (queue.empty()) {
			return;
		}

		Work work = std::move(queue.front());

		queue.pop_front();
		working = true;
		lock.unlock();

		Done result = run_safely(work, stopping);

		lock.lock();
		working = false;

		if (result) {
			done.push_back(std::move(result));
		}

		lock.unlock();
		changed.notify_all();
		wake();
		lock.lock();
	}
}

} // namespace overlay::clip
