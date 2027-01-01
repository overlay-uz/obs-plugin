/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "room_links.hpp"

#include "testing.hpp"

namespace {

using nlohmann::json;
using overlay::stream::Platform;

overlay::RoomLinks both()
{
	overlay::RoomLinks links;

	links.twitch = true;
	links.youtube = true;

	return links;
}

} // namespace

OVERLAY_TEST(RoomLinksAreMissingUntilTheServerSaysThem)
{
	overlay::RoomLinks links = overlay::read_room_links(json::object());

	CHECK(!links.twitch);
	CHECK(!links.youtube);
}

OVERLAY_TEST(RoomLinksReadOnlyTrueBooleans)
{
	json given = {
		{"twitch", true},
		{"youtube", "yes"},
	};

	overlay::RoomLinks links = overlay::read_room_links(given);

	CHECK(links.twitch);
	CHECK(!links.youtube);
	CHECK(!overlay::read_room_links(json::array()).twitch);
}

OVERLAY_TEST(RoomLinksReadBackFromTheirJson)
{
	overlay::RoomLinks links;

	links.youtube = true;

	overlay::RoomLinks read = overlay::read_room_links(overlay::room_links_json(links));

	CHECK(read.youtube);
	CHECK(!read.twitch);
}

OVERLAY_TEST(IngestHostsOfObsServicesBelongToTheirPlatforms)
{
	CHECK(overlay::stream::ingest_platform("rtmp://a.rtmp.youtube.com/live2") == Platform::YouTube);
	CHECK(overlay::stream::ingest_platform("rtmps://A.RTMPS.YOUTUBE.COM:443/live2") == Platform::YouTube);
	CHECK(overlay::stream::ingest_platform("rtmp://live.twitch.tv/app") == Platform::Twitch);
	CHECK(overlay::stream::ingest_platform("rtmps://fra05.contribute.live-video.net/app") == Platform::Twitch);
	CHECK(overlay::stream::ingest_platform("rtmps://ingest.global-contribute.live-video.net:443/app") ==
	      Platform::Twitch);
}

OVERLAY_TEST(OtherHostsAreFree)
{
	CHECK(!overlay::stream::ingest_platform("rtmps://live-video.net/app").has_value());
	CHECK(!overlay::stream::ingest_platform("rtmp://notyoutube.com/live").has_value());
	CHECK(!overlay::stream::ingest_platform("rtmp://youtube.com.evil.example/live").has_value());
	CHECK(!overlay::stream::ingest_platform("rtmp://ovsu.okcdn.ru/input").has_value());
	CHECK(!overlay::stream::ingest_platform("not a url").has_value());
}

OVERLAY_TEST(OnlyTwitchsListedIvsHostsAreTwitch)
{
	CHECK(overlay::stream::ingest_platform("rtmp://ingest.global-contribute.live-video.net/app") ==
	      Platform::Twitch);
	CHECK(overlay::stream::ingest_platform("rtmp://euc10.contribute.live-video.net/app") == Platform::Twitch);
	CHECK(!overlay::stream::ingest_platform("rtmps://fa723fc1b171.global-contribute.live-video.net:443/app")
		       .has_value());
	CHECK(!overlay::stream::ingest_platform("rtmp://a.b.contribute.live-video.net/app").has_value());
	CHECK(!overlay::stream::ingest_platform("rtmp://contribute.live-video.net/app").has_value());
	CHECK(!overlay::stream::ingest_platform("rtmp://global-contribute.live-video.net/app").has_value());
}

OVERLAY_TEST(YoutubeAndTwitchTargetsNeedTheirLink)
{
	overlay::RoomLinks none;

	CHECK(overlay::missing_link(Platform::YouTube, "", none) == Platform::YouTube);
	CHECK(overlay::missing_link(Platform::Twitch, "auto", none) == Platform::Twitch);
	CHECK(!overlay::missing_link(Platform::YouTube, "", both()).has_value());
	CHECK(!overlay::missing_link(Platform::Twitch, "auto", both()).has_value());
}

OVERLAY_TEST(CustomTargetNeedsALinkOnlyForAnIngestOfYoutubeOrTwitch)
{
	overlay::RoomLinks youtube_only;

	youtube_only.youtube = true;

	CHECK(overlay::missing_link(Platform::Custom, "rtmp://live.twitch.tv/app", youtube_only) == Platform::Twitch);
	CHECK(!overlay::missing_link(Platform::Custom, "rtmp://a.rtmp.youtube.com/live2", youtube_only).has_value());
	CHECK(!overlay::missing_link(Platform::Custom, "rtmp://ovsu.okcdn.ru/input", overlay::RoomLinks()).has_value());
}

OVERLAY_TEST(LiveUnlinkedNamesOnlyARunningTarget)
{
	overlay::local::Row waiting;

	waiting.target.platform = Platform::Twitch;
	waiting.live.unlinked = true;

	overlay::local::Row running = waiting;

	running.target.platform = Platform::YouTube;
	running.live.running = true;

	CHECK(!overlay::live_unlinked({waiting}).has_value());
	CHECK(overlay::live_unlinked({waiting, running}) == Platform::YouTube);
}

OVERLAY_TEST(DashboardUrlIsBuiltFromTheServerHost)
{
	CHECK(overlay::dashboard_url("wss://app.overlay.uz/ws", overlay::DashboardPage::Connections) ==
	      "https://app.overlay.uz/dashboard/connections/");
	CHECK(overlay::dashboard_url("ws://localhost:5180/ws", overlay::DashboardPage::Dock) ==
	      "http://localhost:5180/dashboard/connections/#dock");
	CHECK(overlay::dashboard_url("wss://app.overlay.uz/ws", overlay::DashboardPage::VerticalLayouts) ==
	      "https://app.overlay.uz/dashboard/layouts/#vertical");
	CHECK(overlay::dashboard_url("https://app.overlay.uz/ws", overlay::DashboardPage::Dock).empty());
	CHECK(overlay::dashboard_url("wss://user@evil.example/ws", overlay::DashboardPage::Dock).empty());
}
