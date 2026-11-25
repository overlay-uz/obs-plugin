/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "dock_actions.hpp"

#include <nlohmann/json.hpp>

#include "dock_testing.hpp"
#include "testing.hpp"

namespace {

using nlohmann::json;
using overlay::Clock;
using overlay::Milliseconds;
using overlay::dock::Actions;

const Clock::time_point START = Clock::time_point() + Milliseconds(9000000);

/* Counter — ключи `once` по порядку: k1, k2, … */
struct Counter {
	int next = 0;

	std::string operator()() { return "k" + std::to_string(++next); }
};

overlay::dock::View view_at(long long rev)
{
	return overlay::dock::parse_view(overlay::dock::testing::small_view(rev)).view;
}

overlay::dock::View other_life(long long rev)
{
	json data = json::parse(overlay::dock::testing::small_view(rev));

	data["life"] = 1767300000000;

	return overlay::dock::parse_view(data.dump()).view;
}

overlay::dock::Pressed press_of(const std::string &element)
{
	overlay::dock::Pressed pressed;

	pressed.element = element;

	return pressed;
}

overlay::dock::Ack answer(const std::string &once, bool ok)
{
	overlay::dock::Ack ack;

	ack.once = once;
	ack.ok = ok;

	return ack;
}

} // namespace

OVERLAY_TEST(ActionCarriesLifeRevAndOnce)
{
	Actions actions{Counter()};
	overlay::dock::Pressed pressed = press_of("live.actions.skip");

	pressed.arg = "card-41";

	json data = json::parse(actions.send(pressed, view_at(4), START));

	CHECK(data["once"] == "k1");
	CHECK(data["life"] == 1767225600000LL);
	CHECK(data["rev"] == 4);
	CHECK(data["element"] == "live.actions.skip");
	CHECK(data["arg"] == "card-41");
	CHECK(!data.contains("values"));
}

OVERLAY_TEST(ActionCarriesValuesOfItsNumbers)
{
	Actions actions{Counter()};
	overlay::dock::Pressed pressed = press_of("live.screens.brb");

	pressed.values = {{"live.screens.minutes", 15}, {"totals.totals.members", std::nullopt}};

	json data = json::parse(actions.send(pressed, view_at(4), START));

	CHECK(data["values"]["live.screens.minutes"] == 15);
	CHECK(data["values"]["totals.totals.members"].is_null());
}

OVERLAY_TEST(ControlStaysLockedUntilAckAndNextView)
{
	Actions actions{Counter()};

	actions.send(press_of("live.actions.breach"), view_at(4), START);

	CHECK(actions.locked("live.actions.breach", START + Milliseconds(5000)));
	CHECK(!actions.locked("live.actions.clear", START));

	actions.ack(answer("k1", true), START + Milliseconds(100));

	CHECK(actions.locked("live.actions.breach", START + Milliseconds(200)));

	actions.viewed(view_at(5));

	CHECK(!actions.locked("live.actions.breach", START + Milliseconds(200)));
}

OVERLAY_TEST(ViewBeforeAckUnlocksAtTheAck)
{
	Actions actions{Counter()};

	actions.send(press_of("live.actions.breach"), view_at(4), START);
	actions.viewed(view_at(5));
	actions.ack(answer("k1", true), START + Milliseconds(100));

	CHECK(!actions.locked("live.actions.breach", START + Milliseconds(100)));
}

OVERLAY_TEST(AckWithoutNewViewUnlocksAfterASecond)
{
	Actions actions{Counter()};

	actions.send(press_of("live.actions.clear"), view_at(4), START);
	actions.ack(answer("k1", true), START);

	CHECK(actions.locked("live.actions.clear", START + Milliseconds(999)));
	CHECK(!actions.locked("live.actions.clear", START + Milliseconds(1000)));
}

OVERLAY_TEST(RefusalUnlocksAtOnceWithItsWords)
{
	Actions actions{Counter()};
	overlay::dock::Ack refused = answer("k1", false);

	refused.error = "card is gone";
	actions.send(press_of("live.actions.skip"), view_at(4), START);

	std::optional<overlay::dock::Answered> answered = actions.ack(refused, START);

	CHECK(answered.has_value() && !answered->ok);
	CHECK(answered->error == "card is gone");
	CHECK(answered->element == "live.actions.skip");
	CHECK(!actions.locked("live.actions.skip", START));
}

OVERLAY_TEST(UnknownAckIsIgnored)
{
	Actions actions{Counter()};

	actions.send(press_of("live.actions.skip"), view_at(4), START);

	CHECK(!actions.ack(answer("k9", true), START).has_value());
	CHECK(actions.waiting() == 1);
}

OVERLAY_TEST(SecondAckOfOneActionIsIgnored)
{
	Actions actions{Counter()};

	actions.send(press_of("live.actions.skip"), view_at(4), START);
	actions.ack(answer("k1", true), START);

	CHECK(!actions.ack(answer("k1", false), START).has_value());
}

OVERLAY_TEST(SilentActionFailsAfterTwelveSeconds)
{
	Actions actions{Counter()};

	actions.send(press_of("live.actions.skip"), view_at(4), START);

	CHECK(actions.expire(START + Milliseconds(11999)).empty());
	CHECK(actions.next() == START + Milliseconds(12000));

	std::vector<overlay::dock::Failure> failed = actions.expire(START + Milliseconds(12000));

	CHECK(failed.size() == 1 && failed[0].error.empty());
	CHECK(!actions.locked("live.actions.skip", START + Milliseconds(12000)));
}

OVERLAY_TEST(ReconnectResendsToTheSameLifeWithTheSameOnce)
{
	Actions actions{Counter()};
	std::string sent = actions.send(press_of("live.actions.skip"), view_at(4), START);

	actions.linked();

	Actions::ViewOutcome outcome = actions.viewed(view_at(6));

	CHECK(outcome.resend.size() == 1 && outcome.resend[0] == sent);
	CHECK(outcome.failed.empty());
	CHECK(actions.viewed(view_at(7)).resend.empty());
}

OVERLAY_TEST(ViewWithoutReconnectResendsNothing)
{
	Actions actions{Counter()};

	actions.send(press_of("live.actions.skip"), view_at(4), START);

	CHECK(actions.viewed(view_at(5)).resend.empty());
	CHECK(actions.waiting() == 1);
}

OVERLAY_TEST(NewLifeFailsWhatWaits)
{
	Actions actions{Counter()};

	actions.send(press_of("live.actions.skip"), view_at(4), START);
	actions.linked();

	Actions::ViewOutcome outcome = actions.viewed(other_life(1));

	CHECK(outcome.resend.empty());
	CHECK(outcome.failed.size() == 1 && outcome.failed[0].new_life);
	CHECK(actions.waiting() == 0);
}

OVERLAY_TEST(AckParsesOnceOkAndError)
{
	std::optional<overlay::dock::Ack> ack =
		overlay::dock::parse_ack(R"({"once":"k1","ok":false,"error":"no\nway"})");

	CHECK(ack.has_value());
	CHECK(ack->once == "k1");
	CHECK(!ack->ok);
	CHECK(ack->error == "no way");
	CHECK(!overlay::dock::parse_ack(R"({"once":"k1"})").has_value());
	CHECK(!overlay::dock::parse_ack(R"({"ok":true})").has_value());
}

OVERLAY_TEST(CueTakesOnlyTheTwoDockCues)
{
	CHECK(overlay::dock::parse_cue(R"({"cue":"dock-hub"})")->name == "dock-hub");
	CHECK(overlay::dock::parse_cue(R"({"cue":"dock-health"})").has_value());
	CHECK(!overlay::dock::parse_cue(R"({"cue":"breach"})").has_value());
}

OVERLAY_TEST(CueCarriesItsVolumeAndFullWithoutOne)
{
	std::optional<overlay::dock::Cue> quiet = overlay::dock::parse_cue(R"({"cue":"dock-hub","volume":0.25})");
	std::optional<overlay::dock::Cue> silent = overlay::dock::parse_cue(R"({"cue":"dock-hub","volume":0})");
	std::optional<overlay::dock::Cue> full = overlay::dock::parse_cue(R"({"cue":"dock-health"})");

	CHECK(quiet.has_value() && quiet->volume == 0.25F);
	CHECK(silent.has_value() && silent->volume == 0.0F);
	CHECK(full.has_value() && full->volume == 1.0F);
}

OVERLAY_TEST(CueWithAVolumeOutsideZeroToOneIsRefused)
{
	CHECK(!overlay::dock::parse_cue(R"({"cue":"dock-hub","volume":1.5})").has_value());
	CHECK(!overlay::dock::parse_cue(R"({"cue":"dock-hub","volume":-0.1})").has_value());
	CHECK(!overlay::dock::parse_cue(R"({"cue":"dock-hub","volume":"loud"})").has_value());
	CHECK(!overlay::dock::parse_cue(R"({"cue":"dock-hub","volume":null})").has_value());
}

OVERLAY_TEST(DeepAckOrCueIsRefused)
{
	std::string deep = std::string(30000, '[') + std::string(30000, ']');

	CHECK(!overlay::dock::parse_ack(R"({"once":"k1","ok":true,"x":)" + deep + "}").has_value());
	CHECK(!overlay::dock::parse_cue(R"({"cue":"dock-hub","x":)" + deep + "}").has_value());
}
