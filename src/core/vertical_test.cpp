/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "vertical.hpp"

#include <nlohmann/json.hpp>

#include "testing.hpp"

namespace {

using nlohmann::json;
namespace vertical = overlay::vertical;

const char *const BACKGROUND = "https://app.overlay.uz/widgets/background/?key=abc&out=vertical";
const char *const OVERLAY = "https://app.overlay.uz/scene/?out=vertical&key=abc";

overlay::AppOrigin production()
{
	return overlay::app_origin("wss://app.overlay.uz/ws");
}

json camera()
{
	return {
		{"role", "camera"},
		{"sourceUuid", "cam-1"},
		{"left", 0},
		{"top", 1200},
		{"width", 1080},
		{"height", 720},
		{"crop",
		 {
			 {"left", 10},
			 {"right", 20},
		 }},
	};
}

json setup_of(const json &feeds)
{
	return {
		{"on", true},
		{"backgroundUrl", BACKGROUND},
		{"overlayUrl", OVERLAY},
		{"feeds", feeds},
	};
}

vertical::SetupParsed parsed(const json &data)
{
	return vertical::parse_setup(data.dump(), production());
}

vertical::DualFacts twitch()
{
	vertical::DualFacts facts;

	facts.on = true;
	facts.has_multitrack_url = true;
	facts.our_uuid = "ours";

	return facts;
}

} // namespace

OVERLAY_TEST(SetupTakesOurVerticalPagesAndFeeds)
{
	vertical::SetupParsed result = parsed(setup_of(json::array({camera()})));

	CHECK(result.refusal.empty());
	CHECK(result.setup.on);
	CHECK(result.setup.feeds.size() == 1);
	CHECK(result.setup.feeds[0].source_uuid == "cam-1");
	CHECK(result.setup.feeds[0].crop.right == 20);
	CHECK(result.setup.feeds[0].crop.top == 0);
}

OVERLAY_TEST(SetupOffNeedsNothingElse)
{
	vertical::SetupParsed result = parsed({{"on", false}});

	CHECK(result.refusal.empty());
	CHECK(!result.setup.on);
	CHECK(!parsed({{"on", "yes"}}).refusal.empty());
}

OVERLAY_TEST(SetupRefusesAPageWithoutTheVerticalOutput)
{
	const char *bad[] = {
		"https://app.overlay.uz/widgets/background/?key=abc",
		"https://app.overlay.uz/widgets/background/?out=verticalx",
		"https://evil.example/widgets/background/?out=vertical",
		"https://app.overlay.uz/scene/?out=vertical",
		"https://app.overlay.uz/widgets/background/#?out=vertical",
	};

	for (const char *url : bad) {
		json data = setup_of(json::array());

		data["backgroundUrl"] = url;

		CHECK(!parsed(data).refusal.empty());
	}
}

OVERLAY_TEST(SetupRefusesAFeedOutside1080By1920)
{
	json wide = camera();
	json low = camera();
	json empty = camera();
	json negative = camera();

	wide["left"] = 1;
	low["top"] = 1201;
	empty["height"] = 0;
	negative["left"] = -1;

	for (const json &feed : {wide, low, empty, negative}) {
		CHECK(!parsed(setup_of(json::array({feed}))).refusal.empty());
	}
}

OVERLAY_TEST(SetupRefusesThreeFeedsARepeatedRoleAndAStrangeRole)
{
	json game = camera();
	json strange = camera();

	game["role"] = "game";
	strange["role"] = "chat";

	CHECK(parsed(setup_of(json::array({camera(), game, camera()}))).refusal == "feeds is not a list of up to 2");
	CHECK(!parsed(setup_of(json::array({camera(), camera()}))).refusal.empty());
	CHECK(!parsed(setup_of(json::array({strange}))).refusal.empty());
	CHECK(parsed(setup_of(json::array({camera(), game}))).refusal.empty());
}

OVERLAY_TEST(SetupRefusesABadCropAndAMissingUuid)
{
	json crop = camera();
	json uuid = camera();

	crop["crop"]["left"] = -5;
	uuid.erase("sourceUuid");

	CHECK(!parsed(setup_of(json::array({crop}))).refusal.empty());
	CHECK(!parsed(setup_of(json::array({uuid}))).refusal.empty());
}

OVERLAY_TEST(SourcesAreOurTwoNamedPagesWithAudioThroughObs)
{
	vertical::Setup setup = parsed(setup_of(json::array())).setup;

	std::vector<overlay::setup::Source> sources = vertical::sources_of(setup);

	CHECK(sources[0].name == "Overlay · Вертикаль · Фон");
	CHECK(sources[0].bottom);
	CHECK(sources[1].name == "Overlay · Вертикаль · Оверлей");
	CHECK(sources[1].audio);
	CHECK(json::parse(vertical::browser_settings(sources[1]))["height"] == 1920);
}

OVERLAY_TEST(PlacementIsTheFeedRectWithItsCrop)
{
	vertical::Feed feed = parsed(setup_of(json::array({camera()}))).setup.feeds[0];

	vertical::Placement placement = vertical::place(feed);

	CHECK(placement.x == 0);
	CHECK(placement.y == 1200);
	CHECK(placement.width == 1080);
	CHECK(placement.height == 720);
	CHECK(placement.crop.left == 10);
}

OVERLAY_TEST(GateTreatsARemovedCanvasAsMissing)
{
	vertical::CanvasFacts removed;

	removed.found = true;
	removed.removed = true;
	removed.has_video = true;

	vertical::CanvasFacts silent;

	silent.found = true;

	CHECK(vertical::gate_of(removed) == vertical::Gate::Missing);
	CHECK(vertical::gate_of(silent) == vertical::Gate::NoVideo);
	CHECK(vertical::gate_of(vertical::CanvasFacts()) == vertical::Gate::Missing);
}

OVERLAY_TEST(CanvasIsNeverCreatedOrResetOnAir)
{
	CHECK(vertical::canvas_step(vertical::Gate::Missing, true) == vertical::CanvasStep::Refuse);
	CHECK(vertical::canvas_step(vertical::Gate::NoVideo, true) == vertical::CanvasStep::Refuse);
	CHECK(vertical::canvas_step(vertical::Gate::Ready, true) == vertical::CanvasStep::Use);
	CHECK(vertical::canvas_step(vertical::Gate::Missing, false) == vertical::CanvasStep::Create);
	CHECK(vertical::canvas_step(vertical::Gate::NoVideo, false) == vertical::CanvasStep::Reset);
}

OVERLAY_TEST(SetupAnswerNamesEachStep)
{
	std::string answer = vertical::setup_answer(vertical::CanvasStep::Use,
						    {overlay::setup::Step::Create, overlay::setup::Step::Update});

	CHECK(json::parse(answer) == json({{"canvas", "found"}, {"background", "created"}, {"overlay", "updated"}}));
}

OVERLAY_TEST(DualFormatOnEnablesAndRemembersItWasOurs)
{
	vertical::DualPlan plan = vertical::dual_plan(twitch());

	CHECK(plan.code == 0);
	CHECK(plan.set_canvas);
	CHECK(plan.set_enabled);
	CHECK(plan.enabled);
	CHECK(plan.own);
}

OVERLAY_TEST(DualFormatOnKeepsTheStreamersOwnSetting)
{
	vertical::DualFacts facts = twitch();

	facts.enabled = true;

	vertical::DualPlan plan = vertical::dual_plan(facts);

	CHECK(plan.set_canvas);
	CHECK(!plan.set_enabled);
	CHECK(!plan.own);
}

OVERLAY_TEST(DualFormatOffUndoesOnlyWhatThePluginTurnedOn)
{
	vertical::DualFacts ours = twitch();
	vertical::DualFacts theirs = twitch();

	ours.on = false;
	ours.enabled = true;
	ours.own = true;
	ours.extra_canvas = "ours";
	theirs.on = false;
	theirs.enabled = true;
	theirs.extra_canvas = "foreign";

	vertical::DualPlan undo = vertical::dual_plan(ours);
	vertical::DualPlan keep = vertical::dual_plan(theirs);

	CHECK(undo.set_enabled);
	CHECK(!undo.enabled);
	CHECK(undo.remove_canvas);
	CHECK(!undo.own);
	CHECK(!keep.set_enabled);
	CHECK(!keep.remove_canvas);
}

OVERLAY_TEST(DualFormatRefusesOnAirAndWithoutEnhancedBroadcasting)
{
	vertical::DualFacts on_air = twitch();
	vertical::DualFacts youtube = twitch();

	on_air.streaming = true;
	youtube.has_multitrack_url = false;

	CHECK(vertical::dual_plan(on_air).code == vertical::STREAM_RUNNING);
	CHECK(vertical::dual_plan(youtube).code == vertical::NOT_CONFIGURABLE);
}

OVERLAY_TEST(DualWordFollowsTheProfile)
{
	vertical::DualFacts facts = twitch();

	CHECK(std::string(vertical::dual_word(facts)) == "off");

	facts.enabled = true;
	facts.extra_canvas = "ours";

	CHECK(std::string(vertical::dual_word(facts)) == "on");

	facts.has_multitrack_url = false;

	CHECK(std::string(vertical::dual_word(facts)) == "unavailable");
}

OVERLAY_TEST(StateKeepsOnlyItsFourFields)
{
	std::string given = R"({"canvas":"ready","on":true,"dualFormat":"on","scene":true,"url":"https://x/?key=k"})";

	json data = json::parse(vertical::clean_state(given));

	CHECK(data == json({{"canvas", "ready"}, {"on", true}, {"dualFormat", "on"}, {"scene", true}}));
	CHECK(vertical::clean_state(R"({"canvas":"broken","on":true,"dualFormat":"on","scene":true})").empty());
}

OVERLAY_TEST(VerticalKeepsAFeedOnlyWhileItIsOnTheProgramScene)
{
	CHECK(vertical::keeps_item(true, false));
	CHECK(vertical::keeps_item(false, true));
	CHECK(!vertical::keeps_item(false, false));
}

OVERLAY_TEST(DualPlanWritesOnlyWhatChanges)
{
	vertical::DualFacts done = twitch();
	vertical::DualFacts fresh = twitch();
	vertical::DualFacts off_air = twitch();

	done.enabled = true;
	done.extra_canvas = "ours";
	done.written = "ours";
	off_air.streaming = true;

	CHECK(!vertical::plan_writes(done, vertical::dual_plan(done)));
	CHECK(vertical::plan_writes(fresh, vertical::dual_plan(fresh)));
	CHECK(!vertical::plan_writes(off_air, vertical::dual_plan(off_air)));
}

OVERLAY_TEST(DualPlanOffWithNothingOursWritesNothing)
{
	vertical::DualFacts facts = twitch();

	facts.on = false;
	facts.enabled = true;
	facts.extra_canvas = "foreign";

	CHECK(!vertical::plan_writes(facts, vertical::dual_plan(facts)));
}

namespace {

/* left_behind — профиль с двойным форматом, что включил плагин на холсте «a», а стример уже в другой коллекции сцен. */
vertical::DualFacts left_behind()
{
	vertical::DualFacts facts = twitch();

	facts.on = false;
	facts.enabled = true;
	facts.own = true;
	facts.own_noted = true;
	facts.extra_canvas = "a";
	facts.written = "a";
	facts.our_uuid = "";

	return facts;
}

/* old_left_behind — то же в профиле 0.6–0.7.x: своего uuid плагин тогда не записывал. */
vertical::DualFacts old_left_behind()
{
	vertical::DualFacts facts = left_behind();

	facts.written = "";

	return facts;
}

/* after — профиль, каким его оставит план. */
vertical::DualFacts after(const vertical::DualFacts &facts, const vertical::DualPlan &plan)
{
	vertical::DualFacts next = facts;

	if (!vertical::plan_writes(facts, plan)) {
		return next;
	}

	next.extra_canvas = plan.set_canvas ? facts.our_uuid : plan.remove_canvas ? "" : facts.extra_canvas;
	next.enabled = plan.set_enabled ? plan.enabled : facts.enabled;
	next.own = plan.own;
	next.own_noted = true;
	next.written = plan.written;
	next.waits = plan.waits;

	return next;
}

/* followed — профиль после сверки с холстом. */
vertical::DualFacts followed(const vertical::DualFacts &facts)
{
	return after(facts, vertical::follow_plan(facts));
}

/* untouched — ключи OBS остались, как были. */
bool untouched(const vertical::DualFacts &before, const vertical::DualFacts &now)
{
	return now.extra_canvas == before.extra_canvas && now.enabled == before.enabled;
}

} // namespace

OVERLAY_TEST(ADeadCanvasOfOursLeavesTheProfile)
{
	vertical::DualFacts now = followed(left_behind());

	CHECK(now.extra_canvas.empty());
	CHECK(!now.enabled);
	CHECK(!now.own);
	CHECK(now.waits);
}

OVERLAY_TEST(TheCanvasOfAnotherCollectionTakesThePlaceOfTheDeadOne)
{
	vertical::DualFacts facts = left_behind();

	facts.our_uuid = "b";

	vertical::DualFacts now = followed(facts);

	CHECK(now.extra_canvas == "b");
	CHECK(now.written == "b");
	CHECK(now.enabled);
	CHECK(now.own);
	CHECK(!vertical::plan_writes(now, vertical::follow_plan(now)));
}

OVERLAY_TEST(TheDoubleFormatComesBackWithTheCanvas)
{
	vertical::DualFacts waiting = followed(left_behind());

	CHECK(!vertical::plan_writes(waiting, vertical::follow_plan(waiting)));

	waiting.our_uuid = "b";

	vertical::DualFacts now = followed(waiting);

	CHECK(now.extra_canvas == "b");
	CHECK(now.enabled);
	CHECK(now.own);
	CHECK(!now.waits);
}

OVERLAY_TEST(EnhancedBroadcastingOfTheStreamerOutlivesOurCanvas)
{
	vertical::DualFacts facts = left_behind();

	facts.own = false;

	vertical::DualFacts gone = followed(facts);

	CHECK(gone.extra_canvas.empty());
	CHECK(gone.enabled);
	CHECK(gone.waits);

	gone.our_uuid = "b";

	vertical::DualFacts back = followed(gone);

	CHECK(back.extra_canvas == "b");
	CHECK(back.enabled);
	CHECK(!back.own);
}

OVERLAY_TEST(ACanvasTheStreamerChoseIsNeverTouched)
{
	vertical::DualFacts alive = left_behind();

	alive.extra_canvas = "theirs";
	alive.extra_alive = true;
	alive.our_uuid = "b";

	vertical::DualFacts dead = alive;

	dead.extra_alive = false;
	dead.our_uuid = "";

	vertical::DualFacts instead = dead;

	instead.waits = true;

	CHECK(untouched(alive, followed(alive)));
	CHECK(untouched(dead, followed(dead)));
	CHECK(untouched(instead, followed(instead)));
	CHECK(!followed(instead).waits);
}

OVERLAY_TEST(AProfileThePluginNeverWroteStaysAsItIs)
{
	vertical::DualFacts facts;

	facts.has_multitrack_url = true;
	facts.enabled = true;
	facts.extra_canvas = "theirs";
	facts.our_uuid = "b";

	CHECK(!vertical::plan_writes(facts, vertical::follow_plan(facts)));

	facts.our_uuid = "";

	CHECK(!vertical::plan_writes(facts, vertical::follow_plan(facts)));
}

OVERLAY_TEST(ADeadCanvasOfAnOldProfileIsOurs)
{
	vertical::DualFacts own = old_left_behind();
	vertical::DualFacts not_own = old_left_behind();

	not_own.own = false;

	CHECK(followed(own).extra_canvas.empty());
	CHECK(!followed(own).enabled);
	CHECK(followed(own).waits);
	CHECK(followed(not_own).extra_canvas.empty());
	CHECK(followed(not_own).enabled);
}

OVERLAY_TEST(AnOldProfileIsJudgedAsOldOnlyOnce)
{
	vertical::DualFacts standing = old_left_behind();
	vertical::DualFacts theirs = old_left_behind();

	standing.our_uuid = "a";
	standing.extra_alive = true;
	theirs.extra_canvas = "theirs";
	theirs.extra_alive = true;

	CHECK(followed(standing).written == "a");
	CHECK(untouched(standing, followed(standing)));

	vertical::DualFacts later = followed(theirs);

	later.extra_alive = false;

	CHECK(untouched(theirs, later));
	CHECK(untouched(later, followed(later)));
}

OVERLAY_TEST(TheFollowerWaitsForTheEndOfTheStream)
{
	vertical::DualFacts facts = left_behind();

	facts.streaming = true;

	CHECK(!vertical::plan_writes(facts, vertical::follow_plan(facts)));
}

OVERLAY_TEST(TheReturnOfTheCanvasWaitsForEnhancedBroadcasting)
{
	vertical::DualFacts facts = followed(left_behind());

	facts.our_uuid = "b";
	facts.has_multitrack_url = false;

	CHECK(!vertical::plan_writes(facts, vertical::follow_plan(facts)));
	CHECK(followed(facts).waits);
}

OVERLAY_TEST(SwitchingOffForgetsADeadCanvasAndTheWait)
{
	vertical::DualFacts waiting = followed(left_behind());
	vertical::DualFacts dead = left_behind();

	vertical::DualFacts off = after(waiting, vertical::dual_plan(waiting));
	vertical::DualFacts off_dead = after(dead, vertical::dual_plan(dead));

	CHECK(!off.waits);
	CHECK(off_dead.extra_canvas.empty());
	CHECK(!off_dead.enabled);
	CHECK(!off_dead.waits);

	off.our_uuid = "b";

	CHECK(!vertical::plan_writes(off, vertical::follow_plan(off)));
}

OVERLAY_TEST(TheDoubleFormatThatObsHasNotPickedUpWaitsForARestart)
{
	vertical::DualFacts late = twitch();

	late.enabled = true;
	late.own = true;
	late.built_enabled = false;

	vertical::DualFacts off = late;
	vertical::DualFacts theirs = late;
	vertical::DualFacts picked_up = late;

	off.enabled = false;
	theirs.own = false;
	picked_up.built_enabled = true;

	CHECK(vertical::dual_waits_for_restart(late));
	CHECK(!vertical::dual_waits_for_restart(off));
	CHECK(!vertical::dual_waits_for_restart(theirs));
	CHECK(!vertical::dual_waits_for_restart(picked_up));
}

OVERLAY_TEST(TheOutputsSeeEnhancedBroadcastingOnlyWhenObsBuildsThem)
{
	vertical::DualFacts copied = twitch();

	copied.enabled = true;
	copied.built_enabled = false;

	vertical::DualFacts fresh = twitch();
	vertical::DualFacts youtube = copied;
	vertical::DualFacts seen = copied;

	fresh.built_enabled = true;
	youtube.has_multitrack_url = false;
	seen.built_enabled = true;

	CHECK(vertical::outputs_see(copied, true));
	CHECK(!vertical::outputs_see(copied, false));
	CHECK(vertical::outputs_see(seen, false));
	CHECK(!vertical::outputs_see(fresh, false));
	CHECK(!vertical::outputs_see(youtube, true));
}

OVERLAY_TEST(AReturnFromAnotherCollectionNeedsNoRestart)
{
	vertical::DualFacts waiting = followed(left_behind());

	waiting.our_uuid = "b";

	vertical::DualFacts back = followed(waiting);
	vertical::DualFacts started_elsewhere = back;

	started_elsewhere.built_enabled = false;

	CHECK(!vertical::dual_waits_for_restart(back));
	CHECK(vertical::dual_waits_for_restart(started_elsewhere));
}

OVERLAY_TEST(OnlyTheVerticalBrowsersHideFromTheMixer)
{
	CHECK(vertical::hidden_in_mixer("Overlay · Вертикаль · Фон"));
	CHECK(vertical::hidden_in_mixer("Overlay · Вертикаль · Оверлей"));
	CHECK(!vertical::hidden_in_mixer("Overlay · Фон"));
	CHECK(!vertical::hidden_in_mixer("Overlay · Оверлей"));
	CHECK(!vertical::hidden_in_mixer("Mic/Aux"));
}

OVERLAY_TEST(CanvasWithoutVideoGetsItBackWhenNothingRunsOnIt)
{
	CHECK(vertical::heals_video(vertical::Gate::NoVideo, false));
	CHECK(!vertical::heals_video(vertical::Gate::NoVideo, true));
	CHECK(!vertical::heals_video(vertical::Gate::Ready, false));
	CHECK(!vertical::heals_video(vertical::Gate::Missing, false));
}

OVERLAY_TEST(VerticalSceneShowsWithoutAnyServerWord)
{
	vertical::ShowFacts facts;

	facts.scene = true;
	facts.wanted = true;
	facts.flag_open = true;

	CHECK(vertical::shows_scene(facts));
}

OVERLAY_TEST(VerticalSceneHidesWhenNothingWantsIt)
{
	vertical::ShowFacts facts;

	facts.scene = true;
	facts.flag_open = true;

	CHECK(!vertical::shows_scene(facts));
}

OVERLAY_TEST(VerticalSceneHidesWhileTheRoomFlagIsClosed)
{
	vertical::ShowFacts facts;

	facts.scene = true;
	facts.wanted = true;

	CHECK(!vertical::shows_scene(facts));
}

OVERLAY_TEST(VerticalSceneNeedsOurScene)
{
	vertical::ShowFacts facts;

	facts.wanted = true;
	facts.flag_open = true;

	CHECK(!vertical::shows_scene(facts));
}
