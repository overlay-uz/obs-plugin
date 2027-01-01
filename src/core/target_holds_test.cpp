/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "target_holds.hpp"

#include "testing.hpp"

namespace {

using nlohmann::json;
namespace local = overlay::local;
namespace stream = overlay::stream;

local::StoredTarget target_on(stream::Platform platform, const std::string &url)
{
	local::StoredTarget target;

	target.id = "t1";
	target.platform = platform;
	target.url = url;

	return target;
}

/* free_room — комната на Free: Twitch и YouTube привязаны, площадки тарифа — только они. */
overlay::HoldFacts free_room()
{
	overlay::HoldFacts facts;

	facts.main = local::MainKind::Custom;
	facts.links.twitch = true;
	facts.links.youtube = true;
	facts.flags = overlay::read_room_flags({{"platforms", json::array({"twitch", "youtube"})}});

	return facts;
}

} // namespace

OVERLAY_TEST(APlatformOutsideTheTierIsHeldBeforeItStarts)
{
	local::StoredTarget kick = target_on(stream::Platform::Custom, "rtmps://ingest.kick.example/app");
	local::Live live;

	overlay::put_holds(kick, free_room(), live);

	CHECK(live.locked);
	CHECK(local::held(live));
	CHECK(std::string(local::wire_state(kick, live)) == "off");
}

OVERLAY_TEST(TwitchAndYoutubeStartInTheFreeTier)
{
	local::StoredTarget youtube = target_on(stream::Platform::YouTube, "");
	local::StoredTarget twitch = target_on(stream::Platform::Twitch, "auto");
	local::Live youtube_live;
	local::Live twitch_live;

	overlay::put_holds(youtube, free_room(), youtube_live);
	overlay::put_holds(twitch, free_room(), twitch_live);

	CHECK(!local::held(youtube_live));
	CHECK(!local::held(twitch_live));
	CHECK(std::string(local::wire_state(youtube, youtube_live)) == "waiting");
}

OVERLAY_TEST(LinkingAndTheTierJudgeAnOwnRtmpByOneWord)
{
	overlay::HoldFacts unlinked_free = free_room();
	std::vector<std::string> urls = {
		"rtmps://a.rtmps.youtube.com/live2",
		"rtmps://fra05.contribute.live-video.net/app",
		"rtmp://ingest.global-contribute.live-video.net/app",
		"rtmps://fa723fc1b171.global-contribute.live-video.net:443/app",
	};

	unlinked_free.links = overlay::RoomLinks();

	for (const std::string &url : urls) {
		local::StoredTarget own = target_on(stream::Platform::Custom, url);
		local::Live live;

		overlay::put_holds(own, unlinked_free, live);

		CHECK(live.unlinked == !live.locked);
	}
}

OVERLAY_TEST(AKickIvsHostIsAnotherPlatformForTheTier)
{
	local::StoredTarget kick =
		target_on(stream::Platform::Custom, "rtmps://fa723fc1b171.global-contribute.live-video.net:443/app");
	local::Live live;

	overlay::put_holds(kick, free_room(), live);

	CHECK(live.locked);
	CHECK(!live.unlinked);
	CHECK(stream::counted_platform(kick.platform, kick.url) == stream::Platform::Custom);
}

OVERLAY_TEST(AnOwnRtmpToAYoutubeIngestStartsInTheFreeTier)
{
	local::StoredTarget own = target_on(stream::Platform::Custom, "rtmps://a.rtmps.youtube.com/live2");
	local::Live live;

	overlay::put_holds(own, free_room(), live);

	CHECK(!live.locked);
	CHECK(!local::held(live));
}

OVERLAY_TEST(AnyTierHoldsNoPlatform)
{
	overlay::HoldFacts facts = free_room();
	local::StoredTarget kick = target_on(stream::Platform::Custom, "rtmps://ingest.kick.example/app");
	local::Live live;

	facts.flags = overlay::read_room_flags({{"platforms", nullptr}});
	overlay::put_holds(kick, facts, live);

	CHECK(!local::held(live));
}

OVERLAY_TEST(ALiveTargetRunsOnWhenTheTierShrinks)
{
	local::StoredTarget kick = target_on(stream::Platform::Custom, "rtmps://ingest.kick.example/app");
	local::Live live;

	live.running = true;
	live.state = overlay::multistream::State::Live;
	overlay::put_holds(kick, free_room(), live);

	CHECK(live.locked);
	CHECK(live.running);
	CHECK(std::string(local::wire_state(kick, live)) == "live");
}

OVERLAY_TEST(HoldsKeepTheOtherTwoReasons)
{
	overlay::HoldFacts facts = free_room();
	local::StoredTarget youtube = target_on(stream::Platform::YouTube, "");
	local::Live unlinked;
	local::Live main;

	facts.links.youtube = false;
	overlay::put_holds(youtube, facts, unlinked);
	facts.main = local::MainKind::YouTube;
	overlay::put_holds(youtube, facts, main);

	CHECK(unlinked.unlinked);
	CHECK(local::held(unlinked));
	CHECK(main.main_stream);
	CHECK(!main.locked);
}

OVERLAY_TEST(AnOwnRtmpToTheMainPlatformIsTheMainStream)
{
	overlay::HoldFacts facts = free_room();
	local::StoredTarget own = target_on(stream::Platform::Custom, "rtmp://live.twitch.tv/app");
	local::Live live;

	facts.main = local::MainKind::Twitch;
	overlay::put_holds(own, facts, live);

	CHECK(live.main_stream);
	CHECK(overlay::start_hold(own, facts, overlay::StartWay::OnAir) == overlay::Hold::MainStream);
}

OVERLAY_TEST(TheHoldIsDecidedInOneOrder)
{
	overlay::HoldFacts facts = free_room();
	local::StoredTarget kick = target_on(stream::Platform::Custom, "rtmps://ingest.kick.example/app");
	local::StoredTarget youtube = target_on(stream::Platform::YouTube, "");

	overlay::Hold tier = overlay::start_hold(kick, facts, overlay::StartWay::OnAir);
	overlay::Hold free = overlay::start_hold(youtube, facts, overlay::StartWay::OnAir);

	facts.links.youtube = false;
	overlay::Hold unlinked = overlay::start_hold(youtube, facts, overlay::StartWay::OnAir);

	CHECK(tier == overlay::Hold::Tier);
	CHECK(free == overlay::Hold::None);
	CHECK(unlinked == overlay::Hold::Unlinked);
	CHECK(std::string(overlay::hold_word(tier)) == "its platform is outside the room's plan");
	CHECK(std::string(overlay::hold_word(free)).empty());
}

OVERLAY_TEST(ARestartOfALiveTargetSkipsOnlyTheTierHold)
{
	overlay::HoldFacts facts = free_room();
	local::StoredTarget kick = target_on(stream::Platform::Custom, "rtmps://ingest.kick.example/app");
	local::StoredTarget youtube = target_on(stream::Platform::YouTube, "");

	overlay::Hold tier = overlay::start_hold(kick, facts, overlay::StartWay::Restart);

	facts.links.youtube = false;
	overlay::Hold unlinked = overlay::start_hold(youtube, facts, overlay::StartWay::Restart);

	facts.main = local::MainKind::YouTube;
	overlay::Hold main = overlay::start_hold(youtube, facts, overlay::StartWay::Restart);

	CHECK(tier == overlay::Hold::None);
	CHECK(unlinked == overlay::Hold::Unlinked);
	CHECK(main == overlay::Hold::MainStream);
}

OVERLAY_TEST(SavingAnUnlinkedTargetIsRefusedAndALockedOneSaysPro)
{
	overlay::HoldFacts facts = free_room();
	local::TargetForm kick;
	local::TargetForm youtube;

	kick.platform = stream::Platform::Custom;
	kick.url = "rtmps://ingest.kick.example/app";
	youtube.platform = stream::Platform::YouTube;
	facts.links.youtube = false;

	overlay::SaveAnswer locked = overlay::save_answer(kick, facts);
	overlay::SaveAnswer unlinked = overlay::save_answer(youtube, facts);

	kick.enabled = false;
	overlay::SaveAnswer off = overlay::save_answer(kick, facts);

	CHECK(locked.refusal.empty());
	CHECK(locked.note == "Targets.InPro");
	CHECK(unlinked.refusal == "Targets.NeedsLink");
	CHECK(unlinked.note.empty());
	CHECK(off.note.empty());
}

OVERLAY_TEST(OnlyAStoppedLockedRowWaitsForPro)
{
	local::StoredTarget kick = target_on(stream::Platform::Custom, "rtmps://ingest.kick.example/app");
	local::Live stopped;
	local::Live running;

	running.running = true;
	running.state = overlay::multistream::State::Live;
	overlay::put_holds(kick, free_room(), stopped);
	overlay::put_holds(kick, free_room(), running);

	CHECK(local::waits_for_pro(stopped));
	CHECK(!local::waits_for_pro(running));
}
