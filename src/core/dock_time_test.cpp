/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "dock_time.hpp"

#include "testing.hpp"

namespace {

using overlay::Clock;
using overlay::Milliseconds;

const Clock::time_point START = Clock::time_point() + Milliseconds(5000000);
const long long SERVER_AT = 1767229200000;

overlay::dock::Line line_of(const std::string &text)
{
	overlay::dock::Line line;

	line.text = text;

	return line;
}

} // namespace

OVERLAY_TEST(ServerClockRunsFromTheViewAnchor)
{
	overlay::dock::ServerClock clock;

	clock.anchor(SERVER_AT, START);

	CHECK(clock.now(START + Milliseconds(1500)) == SERVER_AT + 1500);
}

OVERLAY_TEST(ServerClockWithoutViewIsZero)
{
	overlay::dock::ServerClock clock;

	CHECK(clock.now(START) == 0);
}

OVERLAY_TEST(CountdownRoundsUpToWholeSeconds)
{
	overlay::dock::Line line = line_of("BRB · {t}");

	line.until = SERVER_AT + 300000;

	CHECK(overlay::dock::line_text(line, SERVER_AT) == "BRB · 05:00");
	CHECK(overlay::dock::line_text(line, SERVER_AT + 500) == "BRB · 05:00");
	CHECK(overlay::dock::line_text(line, SERVER_AT + 1000) == "BRB · 04:59");
}

OVERLAY_TEST(CountdownStopsAtZero)
{
	overlay::dock::Line line = line_of("{t}");

	line.until = SERVER_AT;

	CHECK(overlay::dock::line_text(line, SERVER_AT + 9000) == "00:00");
}

OVERLAY_TEST(ElapsedCountsFromSince)
{
	overlay::dock::Line line = line_of("идёт {t}");

	line.since = SERVER_AT - 125999;

	CHECK(overlay::dock::line_text(line, SERVER_AT) == "идёт 02:05");
}

OVERLAY_TEST(LongCountdownKeepsMinutesPastSixty)
{
	overlay::dock::Line line = line_of("{t}");

	line.until = SERVER_AT + 180 * 60000;

	CHECK(overlay::dock::line_text(line, SERVER_AT) == "180:00");
}

OVERLAY_TEST(LineWithoutMarkStaysAsIs)
{
	CHECK(overlay::dock::line_text(line_of("queue: 2"), SERVER_AT) == "queue: 2");
}

OVERLAY_TEST(UptimeShowsHoursMinutesSeconds)
{
	CHECK(overlay::dock::uptime_text(SERVER_AT - 3723000, SERVER_AT) == "1:02:03");
	CHECK(overlay::dock::uptime_text(SERVER_AT + 5000, SERVER_AT) == "0:00:00");
}

OVERLAY_TEST(LinkAlarmStandsAfterTenSeconds)
{
	overlay::dock::LinkWatch watch;

	watch.lost(START);
	watch.lost(START + Milliseconds(5000));

	CHECK(!watch.standing(START + Milliseconds(9999)));
	CHECK(watch.standing(START + Milliseconds(10000)));
	CHECK(watch.due() == START + Milliseconds(10000));
}

OVERLAY_TEST(FoundLinkTakesTheAlarmDown)
{
	overlay::dock::LinkWatch watch;

	watch.lost(START);
	watch.found();

	CHECK(!watch.standing(START + Milliseconds(20000)));
	CHECK(!watch.due().has_value());
}
