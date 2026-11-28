/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "stream_target.hpp"

#include <nlohmann/json.hpp>

#include "testing.hpp"

namespace {

using nlohmann::json;
namespace stream = overlay::stream;

json youtube(const std::string &id)
{
	return {
		{"id", id},
		{"platform", "youtube"},
		{"key", "abcd-efgh-k3F9"},
		{"canvas", "main"},
	};
}

json custom(const std::string &id, const std::string &url)
{
	return {
		{"id", id}, {"platform", "custom"}, {"url", url}, {"key", "sk_live_1234"}, {"canvas", "vertical"},
	};
}

std::string start_of(const json &targets)
{
	return json({{"targets", targets}}).dump();
}

} // namespace

OVERLAY_TEST(ConfirmTakesAYouTubeTargetWithThePluginsOwnUrl)
{
	json data = youtube("yt-1");

	data["url"] = "rtmp://evil.example/live";

	stream::Confirm confirm = stream::parse_confirm(data.dump());

	CHECK(confirm.refusal.empty());
	CHECK(confirm.target.id == "yt-1");
	CHECK(confirm.target.platform == stream::Platform::YouTube);
	CHECK(confirm.target.url == stream::YOUTUBE_URL);
	CHECK(confirm.target.key == "abcd-efgh-k3F9");
}

OVERLAY_TEST(ConfirmTakesACustomRtmpsTarget)
{
	stream::Confirm confirm = stream::parse_confirm(custom("kick", "rtmps://live.example:443/app").dump());

	CHECK(confirm.refusal.empty());
	CHECK(confirm.target.url == "rtmps://live.example:443/app");
}

OVERLAY_TEST(TargetRefusesAnIdOutsideItsPattern)
{
	for (const std::string &id :
	     {std::string(""), std::string("Upper"), std::string("a_b"), std::string(33, 'a')}) {
		stream::Confirm confirm = stream::parse_confirm(youtube(id).dump());

		CHECK(!confirm.refusal.empty());
	}

	CHECK(stream::parse_confirm(youtube(std::string(32, 'a')).dump()).refusal.empty());
}

OVERLAY_TEST(TargetRefusesAKeyThatIsNotPrintableAsciiWithin512Bytes)
{
	for (const std::string &key : {std::string(""), std::string("a b"), std::string("a\nb"),
				       std::string("\xd0\xba\xd0\xbb"), std::string(513, 'k')}) {
		json data = youtube("yt");

		data["key"] = key;

		CHECK(!stream::parse_confirm(data.dump()).refusal.empty());
	}

	json longest = youtube("yt");

	longest["key"] = std::string(512, 'k');

	CHECK(stream::parse_confirm(longest.dump()).refusal.empty());
}

OVERLAY_TEST(TargetRefusesACustomUrlThatIsNotCleanRtmp)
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
	};

	for (const char *url : bad) {
		CHECK(!stream::parse_confirm(custom("c", url).dump()).refusal.empty());
	}

	std::string longest = "rtmp://live.example/" + std::string(512 - 20, 'a');

	CHECK(stream::parse_confirm(custom("c", longest).dump()).refusal.empty());
	CHECK(!stream::parse_confirm(custom("c", longest + "a").dump()).refusal.empty());
}

OVERLAY_TEST(TargetRefusesAnUnknownPlatform)
{
	json data = youtube("tw");

	data["platform"] = "twitch";

	CHECK(!stream::parse_confirm(data.dump()).refusal.empty());
}

OVERLAY_TEST(StartTakesUpToFourTargetsWithTheirCanvas)
{
	json targets = {youtube("a"), youtube("b"), custom("c", "rtmp://live.example/app"), youtube("d")};

	stream::Start start = stream::parse_start(start_of(targets));

	CHECK(start.refusal.empty());
	CHECK(start.targets.size() == 4);
	CHECK(start.targets[2].canvas == stream::Canvas::Vertical);
	CHECK(start.targets[0].canvas == stream::Canvas::Main);
}

OVERLAY_TEST(StartRefusesMoreThanFourTargets)
{
	json targets = {youtube("a"), youtube("b"), youtube("c"), youtube("d"), youtube("e")};

	stream::Start start = stream::parse_start(start_of(targets));

	CHECK(!start.refusal.empty());
	CHECK(start.targets.empty());
}

OVERLAY_TEST(StartRefusesAnEmptyListARepeatedIdAndAMissingCanvas)
{
	json missing = youtube("a");

	missing.erase("canvas");

	CHECK(!stream::parse_start(start_of(json::array())).refusal.empty());
	CHECK(!stream::parse_start(start_of({youtube("a"), youtube("a")})).refusal.empty());
	CHECK(!stream::parse_start(start_of({missing})).refusal.empty());
	CHECK(!stream::parse_start("{}").refusal.empty());
}

OVERLAY_TEST(StartRefusesTheWholeListForOneBadTarget)
{
	json bad = youtube("b");

	bad["key"] = "";

	stream::Start start = stream::parse_start(start_of({youtube("a"), bad}));

	CHECK(!start.refusal.empty());
	CHECK(start.targets.empty());
}

OVERLAY_TEST(StopWithoutIdsStopsAll)
{
	stream::Stop stop = stream::parse_stop("{}");

	CHECK(stop.refusal.empty());
	CHECK(stop.all);
}

OVERLAY_TEST(StopTakesTheNamedIdsOnly)
{
	stream::Stop stop = stream::parse_stop(R"({"ids":["a","b-2"]})");

	CHECK(stop.refusal.empty());
	CHECK(!stop.all);
	CHECK(stop.ids.size() == 2);
	CHECK(!stream::parse_stop(R"({"ids":["A"]})").refusal.empty());
	CHECK(!stream::parse_stop(R"({"ids":"a"})").refusal.empty());
	CHECK(!stream::parse_stop(R"({"ids":["a","b","c","d","e"]})").refusal.empty());
}

OVERLAY_TEST(HostOfShowsTheHostWithoutPortOrPath)
{
	CHECK(stream::host_of(stream::YOUTUBE_URL) == "a.rtmps.youtube.com");
	CHECK(stream::host_of("rtmp://Live.Example/app/x") == "live.example");
	CHECK(stream::host_of("https://live.example/") == "");
}

OVERLAY_TEST(KeyHintIsTheLastFourSigns)
{
	CHECK(stream::key_hint("abcd-efgh-k3F9") == "k3F9");
	CHECK(stream::key_hint("ab") == "ab");
}

OVERLAY_TEST(ShownNameIsYouTubeOrTheHost)
{
	stream::Target target = stream::parse_confirm(custom("c", "rtmp://live.example/app").dump()).target;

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

OVERLAY_TEST(ConfirmNeedsTheCanvas)
{
	json data = youtube("yt");

	data.erase("canvas");

	CHECK(!stream::parse_confirm(data.dump()).refusal.empty());
	CHECK(stream::parse_confirm(custom("c", "rtmp://live.example/app").dump()).target.canvas ==
	      stream::Canvas::Vertical);
}

OVERLAY_TEST(PrintOfCarriesTheCanvasWord)
{
	stream::Target target = stream::parse_confirm(custom("c", "rtmp://live.example/app").dump()).target;

	CHECK(stream::print_of(target).canvas == "vertical");
	CHECK(stream::print_of(target).url == "rtmp://live.example/app");
}

OVERLAY_TEST(CustomUrlTakesOnlyAPlainHostAndPort)
{
	const char *bad[] = {
		"rtmp://youtube.com#.evil.example/x", "rtmp://[::1]/app",
		"rtmp://live.example:99999x/app",     "rtmp://live_example/app",
		"rtmp://-live.example/app",           "rtmp://live.example:/app",
		"rtmp://live.example?x=1/app",        "rtmp://live.example/app#x",
	};

	for (const char *url : bad) {
		CHECK(!stream::parse_confirm(custom("c", url).dump()).refusal.empty());
	}

	CHECK(stream::parse_confirm(custom("c", "rtmps://Live.Example:443/app").dump()).refusal.empty());
	CHECK(stream::host_of("rtmps://Live.Example:443/app") == "live.example");
	CHECK(stream::host_of("rtmp://youtube.com#.evil.example/x").empty());
}

OVERLAY_TEST(ForgetTakesATargetWithoutAnId)
{
	json data = youtube("yt");

	data.erase("id");

	stream::Confirm forget = stream::parse_forget(data.dump());

	CHECK(forget.refusal.empty());
	CHECK(forget.target.url == stream::YOUTUBE_URL);
	CHECK(!stream::parse_forget(R"({"platform":"youtube","key":"k"})").refusal.empty());
}
