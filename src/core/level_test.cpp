/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "level.hpp"

#include <atomic>
#include <chrono>
#include <cmath>
#include <fstream>
#include <limits>
#include <sstream>
#include <string>
#include <thread>

#include <nlohmann/json.hpp>

#include "testing.hpp"

#ifndef OVERLAY_OBS_DIR
#define OVERLAY_OBS_DIR "../obs"
#endif

namespace {

using overlay::Clock;
using std::chrono::milliseconds;

const Clock::time_point START = Clock::time_point(std::chrono::hours(1));
const milliseconds PATIENCE = std::chrono::seconds(30); // сон, который не проснулся, роняет тест, а не вешает его

/* resting — измеритель между тактами: уровень через 40 мс, отчёт через секунду, вход — через две. */
overlay::MeterRest resting()
{
	overlay::MeterRest rest;

	rest.next_level = START + milliseconds(40);
	rest.next_report = START + milliseconds(1000);
	rest.next_attach = START + milliseconds(2000);

	return rest;
}

/* PaceWorld — такты по 40 мс через темп страниц; `run` считает, сколько из них ушло. */
struct PaceWorld {
	overlay::PagePace pace;
	Clock::time_point now = START;

	int run(float peak_db, milliseconds length)
	{
		int sent = 0;

		for (milliseconds passed(0); passed < length; passed += overlay::LEVEL_PERIOD) {
			sent += pace.due(peak_db, now) ? 1 : 0;
			now += overlay::LEVEL_PERIOD;
		}

		return sent;
	}
};

std::string meter_source()
{
	std::ifstream file(std::string(OVERLAY_OBS_DIR) + "/meter.cpp");
	std::stringstream text;

	text << file.rdbuf();

	return text.str();
}

} // namespace

OVERLAY_TEST(LevelMapsSixtyDecibelsToTheBar)
{
	CHECK(overlay::level_of(0.0f) == 1.0f);
	CHECK(overlay::level_of(6.0f) == 1.0f);
	CHECK(overlay::level_of(-30.0f) == 0.5f);
	CHECK(overlay::level_of(-60.0f) == 0.0f);
	CHECK(overlay::level_of(-90.0f) == 0.0f);
}

OVERLAY_TEST(LevelOfSilenceIsZero)
{
	CHECK(overlay::level_of(-std::numeric_limits<float>::infinity()) == 0.0f);
	CHECK(overlay::level_of(std::nanf("")) == 0.0f);
}

OVERLAY_TEST(PeakHoldTakesTheLoudestTick)
{
	overlay::PeakHold hold;

	hold.hear(-40.0f);
	hold.hear(-12.0f);
	hold.hear(-30.0f);

	CHECK(hold.take() == -12.0f);
}

OVERLAY_TEST(PeakHoldStartsOverAfterTake)
{
	overlay::PeakHold hold;

	hold.hear(-12.0f);
	hold.take();
	hold.hear(-40.0f);

	CHECK(hold.take() == -40.0f);
	CHECK(overlay::level_of(hold.take()) == 0.0f);
}

OVERLAY_TEST(MeterDataCarriesTheSecondAndItsPeak)
{
	overlay::MeterCounts counts;

	counts.sent = 25;
	counts.failed = 1;
	counts.code = 100;
	counts.listening = true;
	counts.peak_db = -12.5f;

	nlohmann::json data = nlohmann::json::parse(overlay::meter_data(counts));

	CHECK(data["sent"] == 25);
	CHECK(data["failed"] == 1);
	CHECK(data["code"] == 100);
	CHECK(data["listening"] == true);
	CHECK(data["peak"] == -12.5);
}

OVERLAY_TEST(MeterPeakOfSilenceIsTheQuietestNumber)
{
	overlay::MeterCounts counts;

	CHECK(nlohmann::json::parse(overlay::meter_data(counts))["peak"] == -100.0);

	counts.peak_db = -INFINITY;

	CHECK(nlohmann::json::parse(overlay::meter_data(counts))["peak"] == -100.0);
}

OVERLAY_TEST(BarOfALevelIsItsShareOfTheTop)
{
	CHECK(overlay::bar_of(0.0f) == 0);
	CHECK(overlay::bar_of(0.5f) == 500);
	CHECK(overlay::bar_of(1.0f) == overlay::BAR_TOP);
}

OVERLAY_TEST(BarOfWhatIsOffTheScaleStopsAtItsEdge)
{
	CHECK(overlay::bar_of(-0.5f) == 0);
	CHECK(overlay::bar_of(7.0f) == overlay::BAR_TOP);
	CHECK(overlay::bar_of(NAN) == 0);
}

OVERLAY_TEST(MeterThatIsOffLetsItsInputGo)
{
	overlay::MicTick tick;

	tick.off = true;
	tick.attached = true;
	tick.attach_due = true;

	CHECK(overlay::mic_step(tick) == overlay::MicStep::Detach);
}

OVERLAY_TEST(MeterThatIsOffLooksForNoInput)
{
	overlay::MicTick tick;

	tick.off = true;
	tick.attach_due = true;

	CHECK(overlay::mic_step(tick) == overlay::MicStep::Keep);
}

OVERLAY_TEST(MeterWithATargetLooksForItsInputWhenDue)
{
	overlay::MicTick tick;

	tick.attach_due = true;

	CHECK(overlay::mic_step(tick) == overlay::MicStep::Attach);
}

OVERLAY_TEST(MeterWithATargetWaitsForItsNextLook)
{
	overlay::MicTick tick;

	CHECK(overlay::mic_step(tick) == overlay::MicStep::Keep);
}

OVERLAY_TEST(MeterHoldingItsInputKeepsIt)
{
	overlay::MicTick tick;

	tick.attached = true;
	tick.attach_due = true;

	CHECK(overlay::mic_step(tick) == overlay::MicStep::Keep);
}

OVERLAY_TEST(MeterListensToNothingBeforeTheServerNamesAnInput)
{
	overlay::MicAim aim;
	overlay::MicTarget target;
	overlay::MicTick tick;

	CHECK(aim.take(target));

	tick.off = target.off;
	tick.attach_due = true;

	CHECK(overlay::mic_step(tick) == overlay::MicStep::Keep);
	CHECK(!aim.take(target));
}

OVERLAY_TEST(MeterTakesEachNewTargetOnce)
{
	overlay::MicAim aim;
	overlay::MicTarget target;
	overlay::MicTarget wanted;

	wanted.uuid = "mic-1";
	aim.aim(wanted);

	CHECK(aim.take(target));
	CHECK(target.uuid == "mic-1");
	CHECK(!target.off);
	CHECK(!aim.take(target));
}

OVERLAY_TEST(MeterThatIsOffSleepsWithoutADeadline)
{
	overlay::MeterRest rest = resting();

	rest.off = true;

	CHECK(!overlay::meter_wake(rest).has_value());
}

OVERLAY_TEST(MeterWithoutItsInputSleepsUntilItsNextLookOrReport)
{
	overlay::MeterRest rest = resting();

	CHECK(overlay::meter_wake(rest) == rest.next_report);

	rest.next_attach = START + milliseconds(500);

	CHECK(overlay::meter_wake(rest) == rest.next_attach);
}

OVERLAY_TEST(MeterHoldingItsInputWakesForItsNextLevel)
{
	overlay::MeterRest rest = resting();

	rest.attached = true;

	CHECK(overlay::meter_wake(rest) == rest.next_level);
}

OVERLAY_TEST(MeterThatIsOffButHoldsAnInputWakesToLetItGo)
{
	overlay::MeterRest rest = resting();

	rest.off = true;
	rest.attached = true;

	CHECK(overlay::meter_wake(rest) == rest.next_level);
}

OVERLAY_TEST(LevelTicksKeepTheirSchedule)
{
	Clock::time_point late = START + milliseconds(3);

	CHECK(overlay::next_level_at(START, late) == START + milliseconds(40));
}

OVERLAY_TEST(ALateLevelTickDoesNotReplayTheMissedOnes)
{
	Clock::time_point late = START + milliseconds(600);

	CHECK(overlay::next_level_at(START, late) == late);
}

OVERLAY_TEST(ATargetNamedBeforeTheSleepIsNotSleptThrough)
{
	overlay::MicAim aim;
	overlay::MicTarget target;
	Clock::time_point asleep_at = Clock::now();

	aim.take(target);
	aim.aim(overlay::MicTarget());
	aim.wait(asleep_at + PATIENCE);

	CHECK(Clock::now() - asleep_at < PATIENCE);
	CHECK(aim.take(target));
}

OVERLAY_TEST(ATargetNamedDuringTheSleepEndsIt)
{
	overlay::MicAim aim;
	overlay::MicTarget target;
	Clock::time_point asleep_at = Clock::now();

	aim.take(target);

	std::thread server([&aim] {
		std::this_thread::sleep_for(milliseconds(20));
		aim.aim(overlay::MicTarget());
	});

	aim.wait(asleep_at + PATIENCE);
	server.join();

	CHECK(Clock::now() - asleep_at < PATIENCE);
	CHECK(aim.take(target));
}

OVERLAY_TEST(ASleepWithoutADeadlineEndsOnlyByATargetOrTheStop)
{
	overlay::MicAim aim;
	overlay::MicTarget target;
	std::atomic<bool> stopped{false};

	aim.take(target);

	std::thread stop([&aim, &stopped] {
		std::this_thread::sleep_for(milliseconds(20));
		stopped = true;
		aim.close();
	});

	aim.wait(std::nullopt);

	CHECK(stopped);

	stop.join();
	aim.wait(std::nullopt);

	CHECK(aim.closed());
}

OVERLAY_TEST(TheMeterThreadSleepsOnlyUntilItsNextWork)
{
	std::string text = meter_source();
	size_t close = text.find("aim.close()");
	size_t join = text.find("thread.join()");

	CHECK(text.find("aim.wait(meter_wake(rest))") != std::string::npos);
	CHECK(text.find("sleep_for") == std::string::npos);
	CHECK(close != std::string::npos);
	CHECK(join != std::string::npos);
	CHECK(close < join);
}

OVERLAY_TEST(SilenceGoesToThePagesOnceASecond)
{
	PaceWorld world;

	CHECK(world.run(overlay::NOTHING_DB, milliseconds(10000)) == 10);
	CHECK(world.run(-20.5f, milliseconds(10000)) == 10);
}

OVERLAY_TEST(ALoudLevelGoesToThePagesAtTheFullPace)
{
	PaceWorld world;

	CHECK(world.run(overlay::PAGE_QUIET_DB, milliseconds(1000)) == 25);
	CHECK(world.run(-3.0f, milliseconds(1000)) == 25);
}

OVERLAY_TEST(ThePagesHearTheFullPaceUntilAShoutFades)
{
	PaceWorld world;

	world.run(-3.0f, overlay::LEVEL_PERIOD);

	CHECK(world.run(overlay::NOTHING_DB, milliseconds(9960)) == 249);
	CHECK(world.run(overlay::NOTHING_DB, milliseconds(10000)) == 10);
}

OVERLAY_TEST(TheFirstLoudTickDoesNotWaitForThePulse)
{
	PaceWorld world;

	world.run(overlay::NOTHING_DB, milliseconds(5080));

	CHECK(!world.pace.due(overlay::NOTHING_DB, world.now));

	world.now += overlay::LEVEL_PERIOD;

	CHECK(world.pace.due(-3.0f, world.now));
}

OVERLAY_TEST(ANewInputIsHeardByThePagesAtOnce)
{
	PaceWorld world;

	world.run(overlay::NOTHING_DB, milliseconds(5080));
	world.pace.restart();

	CHECK(world.pace.due(overlay::NOTHING_DB, world.now));
}

OVERLAY_TEST(AShoutKeepsFadingOnThePagesThroughANewInput)
{
	PaceWorld world;

	world.run(-3.0f, milliseconds(400));
	world.pace.restart();

	CHECK(world.run(overlay::NOTHING_DB, milliseconds(1000)) == 25);
}

OVERLAY_TEST(TheDockAndTheServerHearEveryTick)
{
	std::string text = meter_source();
	size_t paced = text.find("pace.due(");

	CHECK(paced != std::string::npos);
	CHECK(text.find("second_peak_db = std::max(") < paced);
	CHECK(text.find("shown = level_of(") < paced);
	CHECK(paced < text.find("emit_to_pages("));
}
