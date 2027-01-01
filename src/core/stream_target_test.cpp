/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "stream_target.hpp"

#include "testing.hpp"

namespace {

namespace stream = overlay::stream;

} // namespace

OVERLAY_TEST(IdFollowsItsPattern)
{
	for (const std::string &id :
	     {std::string(""), std::string("Upper"), std::string("a_b"), std::string(33, 'a')}) {
		CHECK(!stream::is_id(id));
	}

	CHECK(stream::is_id(std::string(32, 'a')));
	CHECK(stream::is_id("t-1"));
}

OVERLAY_TEST(KeyIsPrintableAsciiWithin512Bytes)
{
	for (const std::string &key : {std::string(""), std::string("a b"), std::string("a\nb"),
				       std::string("\xd0\xba\xd0\xbb"), std::string(513, 'k')}) {
		CHECK(!stream::is_key(key));
	}

	CHECK(stream::is_key(std::string(512, 'k')));
	CHECK(stream::is_key("abcd-efgh-k3F9"));
}

OVERLAY_TEST(CustomUrlIsCleanRtmpWithAPlainHost)
{
	const char *bad[] = {
		"https://live.example/app",
		"rtmp://user:pass@live.example/app",
		"rtmp://live.example/a pp",
		"rtmp://live.example/a\tb",
		"rtmp:///app",
		"srt://live.example:9000",
		"rtmp://live.example\\x/app",
		"",
		"rtmp://youtube.com#.evil.example/x",
		"rtmp://[::1]/app",
		"rtmp://live.example:99999x/app",
		"rtmp://live_example/app",
		"rtmp://-live.example/app",
		"rtmp://live.example:/app",
		"rtmp://live.example?x=1/app",
		"rtmp://live.example/app#x",
	};

	for (const char *url : bad) {
		CHECK(!stream::is_custom_url(url));
	}

	std::string longest = "rtmp://live.example/" + std::string(512 - 20, 'a');

	CHECK(stream::is_custom_url(longest));
	CHECK(!stream::is_custom_url(longest + "a"));
	CHECK(stream::is_custom_url("rtmps://Live.Example:443/app"));
}

OVERLAY_TEST(HostOfShowsTheHostWithoutPortOrPath)
{
	CHECK(stream::host_of(stream::YOUTUBE_URL) == "a.rtmps.youtube.com");
	CHECK(stream::host_of("rtmp://Live.Example/app/x") == "live.example");
	CHECK(stream::host_of("rtmps://Live.Example:443/app") == "live.example");
	CHECK(stream::host_of("rtmp://youtube.com#.evil.example/x").empty());
	CHECK(stream::host_of("https://live.example/").empty());
}

OVERLAY_TEST(KeyHintIsTheLastFourSigns)
{
	CHECK(stream::key_hint("abcd-efgh-k3F9") == "k3F9");
	CHECK(stream::key_hint("ab") == "ab");
}

OVERLAY_TEST(ShownNameIsYouTubeOrTheHost)
{
	stream::Target target;

	target.url = "rtmp://live.example/app";

	CHECK(stream::shown_name(target) == "live.example");

	target.platform = stream::Platform::YouTube;

	CHECK(stream::shown_name(target) == "YouTube");
}

OVERLAY_TEST(CodecFitsOnlyWhatThePlatformTakes)
{
	CHECK(stream::codec_fits(stream::Platform::YouTube, "h264"));
	CHECK(stream::codec_fits(stream::Platform::YouTube, "hevc"));
	CHECK(stream::codec_fits(stream::Platform::YouTube, "av1"));
	CHECK(!stream::codec_fits(stream::Platform::YouTube, "prores"));
	CHECK(!stream::codec_fits(stream::Platform::Custom, ""));
}

OVERLAY_TEST(CanvasAndPlatformWordsAreTheWireWords)
{
	CHECK(std::string(stream::canvas_word(stream::Canvas::Vertical)) == "vertical");
	CHECK(std::string(stream::canvas_word(stream::Canvas::Main)) == "main");
	CHECK(std::string(stream::platform_word(stream::Platform::YouTube)) == "youtube");
	CHECK(std::string(stream::platform_word(stream::Platform::Custom)) == "custom");
}

OVERLAY_TEST(TwitchKeyStartsWithLiveAndHasOnlyKeySigns)
{
	CHECK(stream::is_twitch_key("live_123456789_AbCdEf0123"));
	CHECK(!stream::is_twitch_key("live_"));
	CHECK(!stream::is_twitch_key("abc_live_1"));
	CHECK(!stream::is_twitch_key("live_12-34"));
	CHECK(!stream::is_twitch_key("live_1 2"));
}

OVERLAY_TEST(TwitchServerIsAutoOrATwitchIngest)
{
	CHECK(stream::is_twitch_server("auto"));
	CHECK(stream::is_twitch_server("rtmp://euc10.contribute.live-video.net/app/"));
	CHECK(stream::is_twitch_server("rtmps://live.twitch.tv/app"));
	CHECK(!stream::is_twitch_server("rtmp://evil.example/app"));
	CHECK(!stream::is_twitch_server("rtmp://evillive-video.net/app"));
	CHECK(!stream::is_twitch_server("rtmps://fa723fc1b171.global-contribute.live-video.net:443/app"));
	CHECK(!stream::is_twitch_server("https://euc10.contribute.live-video.net/app"));
	CHECK(!stream::is_twitch_server(""));
}

OVERLAY_TEST(TwitchServerListPutsAutoFirstAndDropsStrangers)
{
	std::vector<stream::ServerItem> listed = {
		{"Auto (Recommended)", "auto"},
		{"Europe: Frankfurt", "rtmp://euc10.contribute.live-video.net/app/"},
		{"Nowhere", "rtmp://evil.example/app"},
		{"Europe: Frankfurt", "rtmp://euc10.contribute.live-video.net/app/"},
	};

	std::vector<stream::ServerItem> servers = stream::twitch_servers(listed);

	CHECK(servers.size() == 2);
	CHECK(servers[0].value == "auto" && servers[0].name.empty());
	CHECK(servers[1].name == "Europe: Frankfurt");
	CHECK(stream::twitch_servers({}).size() == 1);
}
