/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "refusals.hpp"

#include "testing.hpp"

OVERLAY_TEST(TheFirstRefusalIsWrittenAtOnce)
{
	overlay::RefusalTally tally;

	CHECK(tally.note("GetStreamServiceSettings", 900, overlay::Clock::now()));
	CHECK(tally.line().count == 1);
	CHECK(tally.line().type == "GetStreamServiceSettings");
	CHECK(tally.line().code == 900);
}

OVERLAY_TEST(AFloodOfRefusalsWritesOneLineAMinuteWithItsCount)
{
	overlay::RefusalTally tally;
	overlay::Clock::time_point start = overlay::Clock::now();
	int lines = 0;

	for (int i = 0; i < 1000; i++) {
		lines += tally.note("StartStream", 900, start + std::chrono::milliseconds(i)) ? 1 : 0;
	}

	CHECK(lines == 1);
	CHECK(tally.note("SetSceneItemEnabled", 903, start + std::chrono::minutes(1)));
	CHECK(tally.line().count == 1000);
	CHECK(tally.line().type == "SetSceneItemEnabled");
	CHECK(tally.line().code == 903);
}
