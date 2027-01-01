/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "clip_plan.hpp"

#include <string>

#include "testing.hpp"

/* Когда буфер идёт и как он кончается: без OBS, шагами, что получил бы его слой. */

namespace {

using overlay::Clock;
using overlay::clip::AirMoment;
using overlay::clip::BufferPlan;
using overlay::clip::Failure;
using overlay::clip::Step;
using std::chrono::seconds;

const Clock::time_point START = Clock::now();

/* wanted — флаг открыт, сервер просил, эфира ещё нет. */
BufferPlan wanted()
{
	BufferPlan plan;

	plan.take_flag(true);
	plan.take_wanted(true);

	return plan;
}

/* running — эфир идёт, выход завёлся в `START`. */
BufferPlan running()
{
	BufferPlan plan = wanted();

	plan.take_air(AirMoment::Started, START);
	plan.started(START);

	return plan;
}

/* tailing — эфир кончился на двадцатой секунде буфера, хвост пишется. */
BufferPlan tailing()
{
	BufferPlan plan = running();

	plan.take_air(AirMoment::Stopping, START + seconds(20));
	plan.writing(true);

	return plan;
}

bool says(const BufferPlan &plan, const char *word)
{
	return std::string(plan.word()) == word;
}

} // namespace

OVERLAY_TEST(AClosedFlagNeverStartsTheBuffer)
{
	BufferPlan plan;

	CHECK(plan.take_wanted(true) == Step::None);
	CHECK(plan.take_air(AirMoment::Started, START) == Step::None);
	CHECK(says(plan, "off"));
	CHECK(!plan.running());
}

OVERLAY_TEST(TheBufferStartsWithTheStream)
{
	BufferPlan plan = wanted();
	bool waited = says(plan, "waiting");

	Step step = plan.take_air(AirMoment::Started, START);

	plan.started(START);

	CHECK(waited);
	CHECK(step == Step::Start);
	CHECK(says(plan, "running"));
	CHECK(plan.running());
}

/* Выход, заведённый раньше основного эфира, запустил бы кодировщик за него. */
OVERLAY_TEST(AStreamThatIsOnlyStartingStartsNoBuffer)
{
	BufferPlan plan = wanted();

	Step early = plan.take_air(AirMoment::Starting, START);
	bool waits = says(plan, "waiting");
	Step then = plan.take_air(AirMoment::Started, START + seconds(2));

	CHECK(early == Step::None);
	CHECK(waits);
	CHECK(then == Step::Start);
}

OVERLAY_TEST(AnEndNobodyAskedForChangesNothing)
{
	BufferPlan going = running();
	BufferPlan broken = running();

	broken.failed(Failure::Stopped);

	CHECK(going.ended() == Step::None);
	CHECK(going.running());
	CHECK(says(going, "running"));
	CHECK(broken.ended() == Step::None);
	CHECK(says(broken, "failed"));
	CHECK(std::string(broken.reason()) == "stopped");
}

OVERLAY_TEST(TheBufferStartsInTheMiddleOfAStream)
{
	BufferPlan plan;

	plan.take_air(AirMoment::Started, START);

	CHECK(plan.take_flag(true) == Step::None);
	CHECK(says(plan, "off"));
	CHECK(plan.take_wanted(true) == Step::Start);
}

OVERLAY_TEST(ARepeatedWishStartsNothingTwice)
{
	BufferPlan plan = running();

	CHECK(plan.running());
	CHECK(plan.take_wanted(true) == Step::None);
	CHECK(plan.take_flag(true) == Step::None);
	CHECK(plan.take_air(AirMoment::Started, START) == Step::None);
}

OVERLAY_TEST(NoLongerWantedStopsWithoutATail)
{
	BufferPlan plan = running();

	CHECK(plan.take_wanted(false) == Step::Stop);
	CHECK(says(plan, "off"));
	CHECK(!plan.running());
}

OVERLAY_TEST(AClosedFlagStopsWithoutATail)
{
	BufferPlan plan = running();

	CHECK(plan.take_flag(false) == Step::Stop);
	CHECK(says(plan, "off"));
}

OVERLAY_TEST(TheEndOfTheStreamWritesATailThenStops)
{
	BufferPlan plan = running();

	Step stopping = plan.take_air(AirMoment::Stopping, START + seconds(20));
	bool tail = plan.tailing();
	Step begun = plan.writing(true);
	Step written = plan.writing(false);

	CHECK(stopping == Step::WriteTail);
	CHECK(tail);
	CHECK(begun == Step::None);
	CHECK(written == Step::Stop);
	CHECK(plan.ended() == Step::None);
	CHECK(says(plan, "waiting"));
}

/* Обрыв без `STOPPING`: OBS сдался переподключаться и сразу сказал `STOPPED`. */
OVERLAY_TEST(AStreamThatDiedByItselfLeavesATailToo)
{
	BufferPlan plan = running();

	CHECK(plan.take_air(AirMoment::Stopped, START + seconds(20)) == Step::WriteTail);
}

OVERLAY_TEST(OneEndOfAStreamWritesOneTail)
{
	BufferPlan plan = tailing();

	CHECK(plan.tailing());
	CHECK(plan.take_air(AirMoment::Stopping, START + seconds(20)) == Step::None);
	CHECK(plan.take_air(AirMoment::Stopped, START + seconds(21)) == Step::None);
	CHECK(plan.writing(false) == Step::Stop);
	CHECK(plan.take_air(AirMoment::Stopped, START + seconds(22)) == Step::None);
}

OVERLAY_TEST(ABufferUnderFiveSecondsLeavesNoTail)
{
	BufferPlan young = running();
	BufferPlan old = running();

	CHECK(young.take_air(AirMoment::Stopping, START + std::chrono::milliseconds(4999)) == Step::Stop);
	CHECK(old.take_air(AirMoment::Stopping, START + seconds(5)) == Step::WriteTail);
}

OVERLAY_TEST(TheTailWaitsForTheWriteAlreadyGoing)
{
	BufferPlan plan = running();

	plan.writing(true);

	Step stopping = plan.take_air(AirMoment::Stopping, START + seconds(20));
	Step first_written = plan.writing(false);

	plan.writing(true);

	CHECK(stopping == Step::None);
	CHECK(first_written == Step::WriteTail);
	CHECK(plan.writing(false) == Step::Stop);
}

OVERLAY_TEST(TheTailHoldsTheBufferFiveSecondsAtMost)
{
	BufferPlan plan = tailing();

	CHECK(plan.tick(START + seconds(20) + std::chrono::milliseconds(4999)) == Step::None);
	CHECK(plan.tick(START + seconds(25)) == Step::Stop);
	CHECK(plan.tick(START + seconds(26)) == Step::None);
}

/* Новый эфир настраивает кодировщик: прошлый хвост его больше не держит. */
OVERLAY_TEST(ANewStreamCutsTheTailShortAndStartsAgain)
{
	BufferPlan plan = tailing();

	Step starting = plan.take_air(AirMoment::Starting, START + seconds(22));
	Step started = plan.take_air(AirMoment::Started, START + seconds(23));
	Step ended = plan.ended();

	CHECK(starting == Step::Stop);
	CHECK(started == Step::None);
	CHECK(ended == Step::Start);
}

/* Просьба снята или флаг закрыт посреди хвоста: ждать его больше некому. */
OVERLAY_TEST(ATailNobodyWantsStopsAtOnce)
{
	BufferPlan unwanted = tailing();
	BufferPlan closed = tailing();

	CHECK(unwanted.take_wanted(false) == Step::Stop);
	CHECK(!unwanted.tailing());
	CHECK(unwanted.writing(false) == Step::None);
	CHECK(closed.take_flag(false) == Step::Stop);
	CHECK(!closed.tailing());
	CHECK(closed.tick(START + seconds(30)) == Step::None);
}

OVERLAY_TEST(AFailedBufferSaysWhyAndDoesNotTryAgain)
{
	BufferPlan plan = wanted();

	plan.take_air(AirMoment::Started, START);
	plan.failed(Failure::Encoder);

	CHECK(says(plan, "failed"));
	CHECK(std::string(plan.reason()) == "encoder");
	CHECK(plan.take_wanted(true) == Step::None);
	CHECK(says(plan, "failed"));
}

OVERLAY_TEST(EveryFailureHasItsWord)
{
	const std::pair<Failure, const char *> words[] = {
		{Failure::Output, "output"},
		{Failure::Encoder, "encoder"},
		{Failure::Start, "start"},
		{Failure::Stopped, "stopped"},
	};

	for (const auto &row : words) {
		BufferPlan plan = running();

		plan.failed(row.first);

		CHECK(std::string(plan.reason()) == row.second);
		CHECK(!plan.running());
	}

	CHECK(std::string(running().reason()).empty());
}

OVERLAY_TEST(AFailedBufferTriesAgainWithTheNextStream)
{
	BufferPlan plan = running();

	plan.failed(Failure::Stopped);
	plan.take_air(AirMoment::Stopped, START + seconds(30));

	bool waits = says(plan, "waiting");

	CHECK(waits);
	CHECK(plan.take_air(AirMoment::Started, START + seconds(60)) == Step::Start);
}

OVERLAY_TEST(AFailedBufferTriesAgainAfterOffAndOn)
{
	BufferPlan plan = running();

	plan.failed(Failure::Stopped);

	CHECK(plan.take_wanted(false) == Step::None);
	CHECK(plan.take_wanted(true) == Step::Start);
}

OVERLAY_TEST(TheExitStopsARunningBufferForGood)
{
	BufferPlan plan = running();
	BufferPlan tail = tailing();

	CHECK(plan.take_exit() == Step::Stop);
	CHECK(tail.take_exit() == Step::Stop);
	CHECK(plan.ended() == Step::None);
	CHECK(plan.take_wanted(true) == Step::None);
	CHECK(plan.take_air(AirMoment::Started, START + seconds(60)) == Step::None);
	CHECK(!plan.running());
}
