/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "clip_thread.hpp"

#include <chrono>
#include <future>
#include <string>
#include <thread>
#include <vector>

#include "testing.hpp"

/* Поток файлов клипов: без работы его нет, работы идут по одной, а на выходе из OBS очередь доигрывается быстро. */

namespace {

using Clock = std::chrono::steady_clock;
using overlay::clip::FileThread;

const std::chrono::seconds PATIENCE = std::chrono::seconds(10); // сколько тест ждёт поток
const std::chrono::seconds HOLD_CAP = std::chrono::seconds(5);  // дольше подделка резки не висит

/* collected — итоги, пока их не станет `count` или не выйдет терпение. */
int collected(FileThread &files, int count)
{
	Clock::time_point until = Clock::now() + PATIENCE;
	int seen = 0;

	while (seen < count && Clock::now() < until && files.started()) {
		for (const FileThread::Done &done : files.take_done()) {
			done();
			seen++;
		}

		std::this_thread::sleep_for(std::chrono::milliseconds(1));
	}

	return seen;
}

/* noting — работа, что пишет свою букву в журнал: сама — строчную, итогом — заглавную. */
FileThread::Work noting(std::string &log, char letter)
{
	return [&log, letter](const std::atomic<bool> &) {
		log += letter;

		return [] {
		};
	};
}

/* hold — работа ждёт, пока её не попросят кончить. */
void hold(const std::atomic<bool> &stop)
{
	Clock::time_point until = Clock::now() + HOLD_CAP;

	while (!stop && Clock::now() < until) {
		std::this_thread::sleep_for(std::chrono::milliseconds(1));
	}
}

/* await_begun — работа уже снята с очереди и идёт. */
void await_begun(const std::atomic<bool> &begun)
{
	Clock::time_point patience = Clock::now() + PATIENCE;

	while (!begun && Clock::now() < patience) {
		std::this_thread::sleep_for(std::chrono::milliseconds(1));
	}
}

} // namespace

OVERLAY_TEST(TheFileThreadIsNotThereWithoutWork)
{
	std::atomic<int> wakes{0};
	FileThread files([&wakes] { wakes++; });

	bool before = files.started();

	files.stop();

	CHECK(!before);
	CHECK(!files.started());
	CHECK(wakes == 0);
}

OVERLAY_TEST(FileWorkGoesInItsOrderOnItsOwnThread)
{
	std::atomic<int> wakes{0};
	FileThread files([&wakes] { wakes++; });
	std::string log;
	std::thread::id worker = std::this_thread::get_id();

	files.run(noting(log, 'a'));
	files.run(noting(log, 'b'));
	files.run([&log, &worker](const std::atomic<bool> &) {
		worker = std::this_thread::get_id();
		log += 'c';

		return [] {
		};
	});

	int seen = collected(files, 3);

	files.stop();

	CHECK(seen == 3);
	CHECK(log == "abc");
	CHECK(worker != std::this_thread::get_id());
	CHECK(wakes >= 1);
}

OVERLAY_TEST(TheResultOfFileWorkRunsWhereItIsTaken)
{
	FileThread files([] {});
	std::thread::id taker;

	files.run([&taker](const std::atomic<bool> &) {
		return [&taker] {
			taker = std::this_thread::get_id();
		};
	});

	int seen = collected(files, 1);

	files.stop();

	CHECK(seen == 1);
	CHECK(taker == std::this_thread::get_id());
}

/* Выход из OBS во время резки: резка видит флаг и кончается, а удаление и индекс за ней успевают. */
OVERLAY_TEST(TheExitCutsLongWorkShortAndLosesNoShortOne)
{
	FileThread files([] {});
	std::atomic<bool> begun{false};
	std::string log;

	files.run([&begun, &log](const std::atomic<bool> &stop) {
		begun = true;
		hold(stop);
		log += stop ? 's' : 'l';

		return [] {
		};
	});
	files.run(noting(log, 'd'));

	await_begun(begun);
	files.drain();

	size_t results = files.take_done().size();

	files.run(noting(log, 'i'));
	files.stop();
	files.run(noting(log, 'x'));

	CHECK(results == 2);
	CHECK(log == "sdi");
	CHECK(!files.started());
}

/* Последний индекс выхода: он ждёт в очереди, когда поток закрывают. */
OVERLAY_TEST(WorkThatWaitsWhenTheThreadClosesIsStillDone)
{
	FileThread files([] {});
	std::atomic<bool> begun{false};
	std::string log;

	files.run([&begun, &log](const std::atomic<bool> &stop) {
		begun = true;
		hold(stop);
		log += 's';

		return nullptr;
	});
	files.run(noting(log, 'i'));

	await_begun(begun);
	files.stop();

	CHECK(log == "si");
}

/* Итог последней резки: работа снята с очереди, но ещё идёт, когда выход ждёт поток. */
OVERLAY_TEST(TheDrainWaitsForWorkThatHasLeftTheQueue)
{
	FileThread files([] {});
	std::atomic<bool> begun{false};
	std::atomic<bool> ended{false};

	files.run([&begun, &ended](const std::atomic<bool> &stop) {
		begun = true;
		hold(stop);
		std::this_thread::sleep_for(std::chrono::milliseconds(50));
		ended = true;

		return [] {
		};
	});

	await_begun(begun);
	files.drain();

	bool waited = ended;
	size_t results = files.take_done().size();

	files.stop();

	CHECK(waited);
	CHECK(results == 1);
}

OVERLAY_TEST(AThrowingFileWorkDoesNotKillTheThread)
{
	FileThread files([] {});
	std::string log;

	files.run([](const std::atomic<bool> &) -> FileThread::Done { throw std::string("disk"); });
	files.run(noting(log, 'a'));

	files.drain();
	files.stop();

	CHECK(log == "a");
}
