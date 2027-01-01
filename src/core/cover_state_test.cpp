/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "cover_state.hpp"

#include <nlohmann/json.hpp>

#include "events.hpp"
#include "testing.hpp"

/* Что уходит серверу: открылось — сразу, закрылось — через секунду подряд; данные — только имена. */

namespace {

namespace cover = overlay::cover;

using cover::Gate;
using cover::Moment;
using cover::Names;
using cover::Steady;
using overlay::Clock;

const Names BOARD = {"Фон"};
const Clock::time_point START = Clock::now();

Clock::time_point after(int ms)
{
	return START + std::chrono::milliseconds(ms);
}

/* resting — слежка, что уже сказала «закрыт» в начале часов. */
Steady resting()
{
	Steady steady;

	steady.look(BOARD, after(-2000));
	steady.look(BOARD, after(0));

	return steady;
}

} // namespace

OVERLAY_TEST(ACoverIsSaidOnlyAfterASecondInARow)
{
	Steady steady;

	CHECK(!steady.look(BOARD, after(0)).has_value());
	CHECK(!steady.look(BOARD, after(999)).has_value());
	CHECK(steady.look(BOARD, after(1000)) == std::optional<Names>(BOARD));
	CHECK(steady.said() == BOARD);
}

OVERLAY_TEST(AnOpeningIsSaidAtOnce)
{
	Steady steady = resting();

	CHECK(steady.said() == BOARD);
	CHECK(steady.look({}, after(1)) == std::optional<Names>(Names()));
	CHECK(steady.said().empty());
}

OVERLAY_TEST(TheSameWordIsNotSaidTwice)
{
	Steady steady = resting();

	CHECK(!steady.look(BOARD, after(1000)).has_value());

	steady.look({}, after(1001));

	CHECK(!steady.look({}, after(1002)).has_value());
}

OVERLAY_TEST(AFlickerWakesOnceAndRestsOnlyWhenItEnds)
{
	Steady steady = resting();
	int said = 0;

	for (int ms = 100; ms <= 3000; ms += 100) {
		bool closed = (ms / 100) % 2 == 0;

		said += steady.look(closed ? BOARD : Names(), after(ms)).has_value() ? 1 : 0;
	}

	CHECK(said == 1);
	CHECK(steady.said().empty());
	CHECK(!steady.look(BOARD, after(3900)).has_value());
	CHECK(steady.look(BOARD, after(4000)) == std::optional<Names>(BOARD));
}

OVERLAY_TEST(EachPageHasItsOwnSecond)
{
	Steady steady = resting();
	const Names both = {"Вторая плата", "Фон"};

	CHECK(!steady.look(both, after(100)).has_value());
	CHECK(steady.look(both, after(1100)) == std::optional<Names>(both));
	CHECK(steady.look({"Вторая плата"}, after(1101)) == std::optional<Names>(Names({"Вторая плата"})));
}

OVERLAY_TEST(CoveredLeavesWithItsNamesOnly)
{
	overlay::EventFilter filter(overlay::app_origin("wss://app.overlay.uz/ws"));
	std::string data = R"({"inputs":["Фон"],"game":"C:\\secret.exe","scene":"Игра"})";

	std::vector<std::string> frames = filter.take("OverlayCovered", data, Clock::now());

	CHECK(frames.size() == 1);
	CHECK(!frames.empty() &&
	      nlohmann::json::parse(frames[0]) ==
		      nlohmann::json::parse(R"({"type":"OverlayCovered","data":{"inputs":["Фон"]}})"));
}

OVERLAY_TEST(AnEmptyListLeavesToo)
{
	overlay::EventFilter filter(overlay::app_origin("wss://app.overlay.uz/ws"));

	std::vector<std::string> frames = filter.take("OverlayCovered", cover::state_data({}), Clock::now());

	CHECK(frames.size() == 1);
	CHECK(!frames.empty() && nlohmann::json::parse(frames[0])["data"]["inputs"] == nlohmann::json::array());
}

OVERLAY_TEST(CrookedCoveredStaysInObs)
{
	overlay::EventFilter filter(overlay::app_origin("wss://app.overlay.uz/ws"));

	CHECK(overlay::is_forwarded("OverlayCovered"));

	for (const char *data : {"", "[]", "{}", R"({"inputs":"Фон"})", R"({"inputs":["Фон",7]})"}) {
		CHECK(filter.take("OverlayCovered", data, Clock::now()).empty());
	}
}

OVERLAY_TEST(TheWatchWaitsForLoadingAndStopsForGoodOnExit)
{
	Gate gate;

	gate.take(Moment::Other);
	gate.take(Moment::Collected);
	CHECK(!gate.open());

	gate.take(Moment::Loaded);
	CHECK(gate.open());

	gate.take(Moment::Exiting);
	gate.take(Moment::Loaded);
	gate.take(Moment::Collected);
	CHECK(!gate.open());
}

OVERLAY_TEST(TheWatchLetsScenesGoWhileACollectionIsCleared)
{
	Gate gate;

	gate.take(Moment::Loaded);
	gate.take(Moment::Cleanup);
	CHECK(!gate.open());

	gate.take(Moment::Collected);
	CHECK(gate.open());
}
