/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "dock_alarm.hpp"

#include <cstdio>
#include <string>
#include <vector>

#include "testing.hpp"

namespace {

using overlay::Clock;
using overlay::Milliseconds;
using overlay::dock::CueGate;
using overlay::dock::ServerAlarm;

const Clock::time_point START = Clock::time_point() + Milliseconds(5000000);

/* Step — что случилось с сервером на секунде `at`: `lost`, `found` или новая жизнь комнаты. */
struct Step {
	int at;
	std::string what;
};

/* Story — случай таблицы: что было и на каких секундах прозвучал сигнал. */
struct Story {
	const char *name;
	std::vector<Step> steps;
	int seconds;
	std::vector<int> rings;
};

Clock::time_point second(int at)
{
	return START + Milliseconds(1000LL * at);
}

/* rings_of — секунды сигнала, когда док смотрит раз в секунду. */
std::vector<int> rings_of(const Story &story)
{
	ServerAlarm alarm;
	std::vector<int> rings;

	for (int at = 0; at < story.seconds; at++) {
		for (const Step &step : story.steps) {
			if (step.at != at) {
				continue;
			}

			if (step.what == "lost") {
				alarm.lost(second(at));
			} else if (step.what == "found") {
				alarm.found();
			} else {
				alarm.seen(step.what, second(at));
			}
		}

		if (alarm.ring(second(at))) {
			rings.push_back(at);
		}
	}

	return rings;
}

const std::vector<Story> STORIES = {
	{"a server on the link is quiet", {{0, "life-1"}}, 1200, {}},
	{"a reconnect within ten seconds is quiet", {{0, "life-1"}, {5, "lost"}, {14, "found"}}, 600, {}},
	{"a server never met in this run of OBS is quiet at any hour", {{0, "lost"}}, 6 * 3600, {}},
	{"a socket that brought no view arms nothing", {{0, "lost"}, {5, "found"}, {6, "lost"}}, 3600, {}},
	{"a server met and lost rings at once, then ever rarer",
	 {{0, "life-1"}, {0, "lost"}},
	 1000,
	 {10, 40, 70, 370, 670, 970}},
	{"a server met after a start without it rings once it is lost",
	 {{0, "lost"}, {100, "found"}, {101, "life-1"}, {200, "lost"}},
	 300,
	 {210, 240, 270}},
	{"a repeated loss does not begin anew",
	 {{0, "life-1"}, {0, "lost"}, {20, "lost"}, {35, "lost"}},
	 80,
	 {10, 40, 70}},
	{"a server lost again rings anew",
	 {{0, "life-1"}, {0, "lost"}, {50, "found"}, {60, "lost"}},
	 130,
	 {10, 40, 70, 100}},
	{"two restarts are quiet", {{0, "life-1"}, {30, "life-2"}, {60, "life-3"}}, 600, {}},
	{"the third restart in five minutes rings while the window holds",
	 {{0, "life-1"}, {30, "life-2"}, {60, "life-3"}, {90, "life-4"}},
	 900,
	 {90, 120, 150}},
	{"three restarts over a longer time are quiet",
	 {{0, "life-1"}, {30, "life-2"}, {200, "life-3"}, {330, "life-4"}},
	 900,
	 {}},
	{"the same life seen again is no restart",
	 {{0, "life-1"}, {30, "life-1"}, {60, "life-1"}, {90, "life-1"}},
	 600,
	 {}},
};

} // namespace

OVERLAY_TEST(ServerAlarmRingsAsTheTableSays)
{
	for (const Story &story : STORIES) {
		bool as_told = rings_of(story) == story.rings;

		if (!as_told) {
			std::string heard;

			for (int at : rings_of(story)) {
				heard += " " + std::to_string(at);
			}

			printf("%s: rang at%s\n", story.name, heard.c_str());
		}

		CHECK(as_told);
	}
}

OVERLAY_TEST(ServerAlarmStandsWithoutASoundWhenTheServerWasNeverMet)
{
	ServerAlarm alarm;

	alarm.lost(START);

	CHECK(alarm.down(second(10)));
	CHECK(!alarm.ring(second(10)));
	CHECK(!alarm.due(second(10)).has_value());
}

OVERLAY_TEST(ServerAlarmKnowsWhenToLookAgain)
{
	ServerAlarm alarm;

	CHECK(!alarm.due(START).has_value());

	alarm.seen("life-1", START);

	alarm.lost(START);

	CHECK(alarm.due(START) == second(10));
	CHECK(alarm.ring(second(10)));
	CHECK(alarm.due(second(10)) == second(40));
	CHECK(alarm.ring(second(40)));
	CHECK(alarm.ring(second(70)));
	CHECK(alarm.due(second(70)) == second(370));

	alarm.found();

	CHECK(!alarm.ring(second(80)));
	CHECK(!alarm.due(second(80)).has_value());
}

OVERLAY_TEST(ServerAlarmForgetsTheServerOfAnUnlinkedDevice)
{
	ServerAlarm alarm;

	alarm.seen("life-1", START);
	alarm.seen("life-2", second(1));
	alarm.seen("life-3", second(2));
	alarm.lost(second(3));
	alarm.forget();
	alarm.seen("life-4", second(4));

	CHECK(!alarm.looping(second(4)));
	CHECK(!alarm.down(second(60)));

	alarm.forget();
	alarm.lost(second(70));

	CHECK(alarm.down(second(80)));
	CHECK(!alarm.ring(second(80)));
}

OVERLAY_TEST(CueGateRingsAnewForATroubleThatJoinsAStandingOne)
{
	CueGate gate;

	CHECK(gate.open({"lost"}, START));
	CHECK(!gate.open({"lost"}, second(10)));
	CHECK(gate.open({"restarts", "lost"}, second(11)));
	CHECK(!gate.open({"restarts"}, second(12)));
}
