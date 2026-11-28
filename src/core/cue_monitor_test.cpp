/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "cue_monitor.hpp"
#include "testing.hpp"

namespace overlay::cue {

OVERLAY_TEST(MonitorFallsBackToTypeWithoutNewSymbol)
{
	MonitorCall call = pick_monitor(nullptr);

	CHECK(call == MonitorCall::Type);
}

OVERLAY_TEST(MonitorTakesEnabledWhenLibobsHasIt)
{
	int symbol = 0;

	MonitorCall call = pick_monitor(&symbol);

	CHECK(call == MonitorCall::Enabled);
}

} // namespace overlay::cue
