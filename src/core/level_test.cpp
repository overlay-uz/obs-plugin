/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "level.hpp"

#include <cmath>
#include <limits>

#include <nlohmann/json.hpp>

#include "testing.hpp"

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
