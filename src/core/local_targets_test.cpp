/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "local_targets.hpp"

#include <nlohmann/json.hpp>

#include "testing.hpp"

namespace {

using nlohmann::json;
namespace local = overlay::local;
namespace stream = overlay::stream;
namespace multistream = overlay::multistream;

const char *const KEY = "abcd-efgh-SECRETKEY-k3F9";
const char *const CUSTOM_URL = "rtmps://live.example:443/app/secret-path";

local::StoredTarget youtube(const std::string &id, stream::Canvas canvas)
{
	local::StoredTarget target;

	target.id = id;
	target.name = "Мой YouTube";
	target.canvas = canvas;
	target.sealed_key = "c2VhbGVk";
	target.hint = "k3F9";

	return target;
}

local::StoredTarget custom(const std::string &id)
{
	local::StoredTarget target = youtube(id, stream::Canvas::Main);

	target.platform = stream::Platform::Custom;
	target.url = CUSTOM_URL;

	return target;
}

local::TargetForm form_of(stream::Platform platform, const std::string &url, const std::string &key)
{
	local::TargetForm form;

	form.platform = platform;
	form.name = "Kick";
	form.url = url;
	form.key = key;

	return form;
}

local::Row row_of(const local::StoredTarget &target, multistream::State state, int code)
{
	local::Row row;

	row.target = target;
	row.live.running = state != multistream::State::Stopped;
	row.live.state = state;
	row.live.code = code;

	return row;
}

} // namespace

OVERLAY_TEST(FormTakesAYouTubeKeyAndACleanCustomUrl)
{
	CHECK(local::check_form(form_of(stream::Platform::YouTube, "", KEY), nullptr).empty());
	CHECK(local::check_form(form_of(stream::Platform::Custom, "rtmp://live.example/app", KEY), nullptr).empty());
}

OVERLAY_TEST(FormRefusesABadUrlKeyOrName)
{
	local::TargetForm long_name = form_of(stream::Platform::YouTube, "", KEY);

	long_name.name = std::string(65, 'n');

	CHECK(local::check_form(form_of(stream::Platform::Custom, "rtmp://youtube.com#.evil/x", KEY), nullptr) ==
	      "Targets.BadUrl");
	CHECK(local::check_form(form_of(stream::Platform::YouTube, "", "a b"), nullptr) == "Targets.BadKey");
	CHECK(local::check_form(form_of(stream::Platform::YouTube, "", std::string(513, 'k')), nullptr) ==
	      "Targets.BadKey");
	CHECK(local::check_form(long_name, nullptr) == "Targets.BadName");
}

OVERLAY_TEST(FormKeepsTheOldKeyOnlyWhenEditingTheSamePlace)
{
	local::StoredTarget youtube_target = youtube("t1", stream::Canvas::Main);
	local::StoredTarget custom_target = custom("t2");
	local::TargetForm renamed = form_of(stream::Platform::Custom, CUSTOM_URL, "");

	renamed.canvas = stream::Canvas::Vertical;

	CHECK(local::check_form(form_of(stream::Platform::YouTube, "", ""), &youtube_target).empty());
	CHECK(local::check_form(renamed, &custom_target).empty());
	CHECK(local::check_form(form_of(stream::Platform::YouTube, "", ""), nullptr) == "Targets.BadKey");
}

OVERLAY_TEST(FormNeedsTheKeyAgainForAnotherHost)
{
	local::StoredTarget youtube_target = youtube("t1", stream::Canvas::Main);
	local::StoredTarget custom_target = custom("t2");

	CHECK(local::check_form(form_of(stream::Platform::Custom, "rtmp://evil.example/app", ""), &custom_target) ==
	      "Targets.BadKey");
	CHECK(local::check_form(form_of(stream::Platform::Custom, "rtmp://evil.example/app", ""), &youtube_target) ==
	      "Targets.BadKey");
	CHECK(local::check_form(form_of(stream::Platform::YouTube, "", ""), &custom_target) == "Targets.BadKey");
}

OVERLAY_TEST(ShortKeyHasNoHint)
{
	CHECK(local::hint_of("short-key11").empty());
	CHECK(local::hint_of("long-enough-k3F9") == "k3F9");
}

OVERLAY_TEST(NewIdIsTheFirstFreeOne)
{
	CHECK(local::new_id({}) == "t1");
	CHECK(local::new_id({youtube("t1", stream::Canvas::Main), youtube("t3", stream::Canvas::Main)}) == "t2");
}

OVERLAY_TEST(StoredTargetsReadBackFromTheFile)
{
	std::vector<local::StoredTarget> saved = {youtube("t1", stream::Canvas::Vertical), custom("t2")};

	json file = {{"targets", local::targets_json(saved)}};
	std::vector<local::StoredTarget> read = local::read_targets(file);

	CHECK(read.size() == 2);
	CHECK(read[0].canvas == stream::Canvas::Vertical);
	CHECK(read[0].url.empty());
	CHECK(read[1].url == CUSTOM_URL);
	CHECK(read[1].sealed_key == "c2VhbGVk");
	CHECK(read[1].hint == "k3F9");
	CHECK(!file["targets"][0].contains("url"));
}

OVERLAY_TEST(StoredTargetsSkipCrookedRepeatedAndExtraRows)
{
	json list = local::targets_json({youtube("t1", stream::Canvas::Main), custom("t2")});

	list[1]["url"] = "https://evil.example/";
	list.push_back(list[0]);
	list.push_back({{"id", "t9"}});
	list.push_back("t10");

	for (int i = 11; i < 22; i++) {
		json extra = list[0];

		extra["id"] = "t" + std::to_string(i);
		list.push_back(extra);
	}

	std::vector<local::StoredTarget> read = local::read_targets({{"targets", list}});

	CHECK(read.size() == stream::TARGETS_LIMIT);
	CHECK(read[0].id == "t1");
	CHECK(read[1].id == "t11");
}

OVERLAY_TEST(YouTubeVerticalAloneNeedsAnEnabledHorizontalOne)
{
	local::StoredTarget vertical = youtube("t1", stream::Canvas::Vertical);
	local::StoredTarget horizontal = youtube("t2", stream::Canvas::Main);
	local::StoredTarget off = horizontal;

	off.enabled = false;

	CHECK(local::youtube_vertical_alone({vertical}));
	CHECK(local::youtube_vertical_alone({vertical, off, custom("t3")}));
	CHECK(!local::youtube_vertical_alone({vertical, horizontal}));
	CHECK(!local::youtube_vertical_alone({horizontal}));
	CHECK(!local::youtube_vertical_alone({}));
}

OVERLAY_TEST(WireStateFollowsTheTargetAndItsOutput)
{
	local::StoredTarget target = youtube("t1", stream::Canvas::Main);
	local::StoredTarget off = target;

	off.enabled = false;

	CHECK(std::string(local::wire_state(off, row_of(off, multistream::State::Live, 0).live)) == "off");
	CHECK(std::string(local::wire_state(target, local::Live())) == "waiting");
	CHECK(std::string(local::wire_state(target, row_of(target, multistream::State::Starting, 0).live)) ==
	      "starting");
	CHECK(std::string(local::wire_state(target, row_of(target, multistream::State::Live, 0).live)) == "live");
	CHECK(std::string(local::wire_state(target, row_of(target, multistream::State::Reconnecting, 0).live)) ==
	      "reconnecting");
	CHECK(std::string(local::wire_state(target, row_of(target, multistream::State::Stopped, -2).live)) == "failed");
}

OVERLAY_TEST(UnlinkedTargetIsOffUntilItsOutputRuns)
{
	local::StoredTarget target = youtube("t1", stream::Canvas::Main);
	local::Live blocked;

	blocked.unlinked = true;

	local::Live running = row_of(target, multistream::State::Live, 0).live;

	running.unlinked = true;

	CHECK(std::string(local::wire_state(target, blocked)) == "off");
	CHECK(std::string(local::wire_state(target, running)) == "live");
}

namespace {

/* hold_of — слово `hold` цели в отчёте, что дошёл бы до сервера; поля нет — пусто. */
std::string hold_of(const local::StoredTarget &target, const local::Live &live)
{
	local::StateInput input;

	input.rows = {{target, live}};

	json item = json::parse(local::clean_state(local::state_data(input)))["targets"][0];

	return item.value("hold", "");
}

} // namespace

OVERLAY_TEST(TheStateSaysWhatHoldsAnEnabledTarget)
{
	local::StoredTarget target = youtube("t1", stream::Canvas::Main);
	local::Live locked;
	local::Live unlinked;
	local::Live main;

	locked.locked = true;
	unlinked.locked = true;
	unlinked.unlinked = true;
	main.locked = true;
	main.unlinked = true;
	main.main_stream = true;

	CHECK(hold_of(target, locked) == "tier");
	CHECK(hold_of(target, unlinked) == "unlinked");
	CHECK(hold_of(target, main) == "main");
	CHECK(hold_of(target, local::Live()).empty());
}

OVERLAY_TEST(TheStateNamesNoHoldOfATargetThatRunsOrIsOff)
{
	local::StoredTarget target = youtube("t1", stream::Canvas::Main);
	local::StoredTarget off = target;
	local::Live running = row_of(target, multistream::State::Live, 0).live;
	local::Live held;

	off.enabled = false;
	running.locked = true;
	held.unlinked = true;

	CHECK(hold_of(target, running).empty());
	CHECK(hold_of(off, held).empty());
}

OVERLAY_TEST(StateCarriesNoKeyAndNoUrl)
{
	local::StateInput input;

	local::StoredTarget leaky = custom("t1");

	leaky.name = KEY;
	leaky.sealed_key = KEY;
	leaky.hint = "k3F9";
	input.rows = {row_of(leaky, multistream::State::Stopped, -2),
		      row_of(youtube("t2", stream::Canvas::Vertical), multistream::State::Live, 0)};
	input.rows[1].live.kbps = 6000;
	input.dual_format = true;

	std::string data = local::state_data(input);
	json state = json::parse(data);

	CHECK(data.find("SECRETKEY") == std::string::npos);
	CHECK(data.find("c2VhbGVk") == std::string::npos);
	CHECK(data.find("rtmp") == std::string::npos);
	CHECK(data.find("secret-path") == std::string::npos);
	CHECK(data.find("Мой") == std::string::npos);
	CHECK(data.find("k3F9") == std::string::npos);
	CHECK(state["targets"][0]["label"] == "live.example");
	CHECK(state["targets"][0]["state"] == "failed");
	CHECK(state["targets"][0]["code"] == "OBS_OUTPUT_CONNECT_FAILED");
	CHECK(state["targets"][1]["label"] == "YouTube");
	CHECK(state["targets"][1]["kbps"] == 6000);
	CHECK(state["dualFormat"]["on"] == true);
	CHECK(state["youtubeVerticalAlone"] == true);
	CHECK(local::clean_state(data) == data);
}

OVERLAY_TEST(StateSaysWhetherTheMainStreamRuns)
{
	local::StateInput input;

	CHECK(json::parse(local::state_data(input))["air"] == false);

	input.air = true;

	std::string data = local::state_data(input);

	CHECK(json::parse(data)["air"] == true);
	CHECK(json::parse(local::clean_state(data))["air"] == true);
}

OVERLAY_TEST(CleanStateDropsACrookedAirAndHold)
{
	std::string cleaned = local::clean_state(
		R"({"air":"rtmp://x","targets":[{"id":"t1","platform":"custom","label":"live.example","canvas":"main",)"
		R"("enabled":true,"state":"off","hold":"rtmp://x"}],"dualFormat":{"on":false},)"
		R"("youtubeVerticalAlone":false,"main":"twitch","verticalWanted":false})");

	CHECK(!cleaned.empty());
	CHECK(cleaned.find("rtmp") == std::string::npos);
}

OVERLAY_TEST(CleanStateDropsEveryFieldButItsOwn)
{
	std::string given =
		R"({"targets":[{"id":"t1","platform":"custom","label":"live.example","canvas":"main",)"
		R"("enabled":true,"state":"live","key":"SECRETKEY","url":"rtmp://live.example/app"}],)"
		R"("dualFormat":{"on":false,"key":"x"},"youtubeVerticalAlone":false,"main":"twitch","verticalWanted":false,"url":"rtmp://x"})";

	std::string cleaned = local::clean_state(given);

	CHECK(!cleaned.empty());
	CHECK(cleaned.find("SECRETKEY") == std::string::npos);
	CHECK(cleaned.find("rtmp") == std::string::npos);
	CHECK(cleaned.find("\"x\"") == std::string::npos);
}

OVERLAY_TEST(CleanStateRefusesALabelThatIsNotAHost)
{
	std::string url_label = R"({"targets":[{"id":"t1","platform":"custom","label":"rtmp://live.example/app",)"
				R"("canvas":"main","enabled":true,"state":"live"}],"dualFormat":{"on":false},)"
				R"("youtubeVerticalAlone":false,"main":"twitch","verticalWanted":false})";

	CHECK(local::clean_state(url_label).empty());
	CHECK(local::clean_state("[]").empty());
}

OVERLAY_TEST(MainStreamStartsTheEnabledTargets)
{
	local::StoredTarget off = youtube("t2", stream::Canvas::Main);

	off.enabled = false;

	std::vector<std::string> ids = local::on_air_ids({youtube("t1", stream::Canvas::Main), off, custom("t3")});

	CHECK(ids == std::vector<std::string>({"t1", "t3"}));
}

OVERLAY_TEST(CleanStateRefusesAForeignIdAndADotlessLabel)
{
	std::string foreign_id = R"({"targets":[{"id":"abcd1234","platform":"custom","label":"live.example",)"
				 R"("canvas":"main","enabled":true,"state":"live"}],"dualFormat":{"on":false},)"
				 R"("youtubeVerticalAlone":false,"main":"twitch","verticalWanted":false})";
	std::string dotless = R"({"targets":[{"id":"t1","platform":"custom","label":"secretkey1234",)"
			      R"("canvas":"main","enabled":true,"state":"live"}],"dualFormat":{"on":false},)"
			      R"("youtubeVerticalAlone":false,"main":"twitch","verticalWanted":false})";

	CHECK(local::clean_state(foreign_id).empty());
	CHECK(local::clean_state(dotless).empty());
}

OVERLAY_TEST(MainKindFollowsTheObsService)
{
	local::ServiceFacts twitch = {"rtmp_common", "Twitch", ""};
	local::ServiceFacts rtmps = {"rtmp_common", "YouTube - RTMPS", ""};
	local::ServiceFacts hls = {"rtmp_common", "YouTube - HLS", ""};
	local::ServiceFacts own_twitch = {"rtmp_custom", "", "rtmp://euc10.contribute.live-video.net/app"};
	local::ServiceFacts own_youtube = {"rtmp_custom", "", "rtmps://a.rtmps.youtube.com:443/live2"};
	local::ServiceFacts lookalike = {"rtmp_custom", "", "rtmps://ingest.live-video.net.evil.example/app"};

	CHECK(local::main_kind_of(twitch) == local::MainKind::Twitch);
	CHECK(local::main_kind_of(rtmps) == local::MainKind::YouTube);
	CHECK(local::main_kind_of(hls) == local::MainKind::YouTube);
	CHECK(local::main_kind_of(own_twitch) == local::MainKind::Twitch);
	CHECK(local::main_kind_of(own_youtube) == local::MainKind::YouTube);
	local::ServiceFacts glued = {"rtmp_custom", "", "rtmp://evillive-video.net/app"};

	CHECK(local::main_kind_of(lookalike) == local::MainKind::Custom);
	CHECK(local::main_kind_of(glued) == local::MainKind::Custom);
	CHECK(local::main_kind_of(
		      {"rtmp_custom", "", "rtmps://fa723fc1b171.global-contribute.live-video.net:443/app"}) ==
	      local::MainKind::Custom);
	CHECK(local::main_kind_of(local::ServiceFacts()) == local::MainKind::Custom);
}

OVERLAY_TEST(WindowOffersEveryPlatformButTheMainOne)
{
	using Platforms = std::vector<stream::Platform>;

	Platforms twitch_main = {stream::Platform::YouTube, stream::Platform::Custom};
	Platforms youtube_main = {stream::Platform::Twitch, stream::Platform::Custom};
	Platforms other_main = {stream::Platform::YouTube, stream::Platform::Twitch, stream::Platform::Custom};

	CHECK(local::offered_platforms(local::MainKind::Twitch) == twitch_main);
	CHECK(local::offered_platforms(local::MainKind::YouTube) == youtube_main);
	CHECK(local::offered_platforms(local::MainKind::Custom) == other_main);
}

OVERLAY_TEST(TargetOnTheMainPlatformIsTheMainStream)
{
	local::StoredTarget horizontal = youtube("t1", stream::Canvas::Main);
	local::StoredTarget vertical = youtube("t2", stream::Canvas::Vertical);
	local::StoredTarget twitch = youtube("t3", stream::Canvas::Main);

	twitch.platform = stream::Platform::Twitch;

	CHECK(local::is_main_target(horizontal, local::MainKind::YouTube));
	CHECK(!local::is_main_target(vertical, local::MainKind::YouTube));
	CHECK(local::is_main_target(twitch, local::MainKind::Twitch));
	CHECK(!local::is_main_target(twitch, local::MainKind::YouTube));
	CHECK(!local::is_main_target(horizontal, local::MainKind::Custom));
}

OVERLAY_TEST(CanvasIsWantedOnlyForAnEnabledVerticalOrOurDualFormat)
{
	local::StoredTarget vertical = youtube("t1", stream::Canvas::Vertical);
	local::StoredTarget off = vertical;

	off.enabled = false;

	CHECK(local::canvas_wanted({vertical}, false));
	CHECK(!local::canvas_wanted({off, youtube("t2", stream::Canvas::Main)}, false));
	CHECK(local::canvas_wanted({}, true));
	CHECK(!local::canvas_wanted({}, false));
}

OVERLAY_TEST(TwitchTargetIsHorizontalWithATwitchKey)
{
	local::TargetForm form = form_of(stream::Platform::Twitch, "auto", "live_123456789_AbCdEf");
	local::TargetForm vertical = form;
	local::TargetForm foreign_key = form;

	vertical.canvas = stream::Canvas::Vertical;
	foreign_key.key = "abcd-efgh-ijkl-mnop";

	CHECK(local::check_form(form, nullptr).empty());
	CHECK(local::check_form(vertical, nullptr) == "Targets.TwitchVertical");
	CHECK(local::check_form(foreign_key, nullptr) == "Targets.BadTwitchKey");
}

OVERLAY_TEST(TwitchTargetGoesToItsChosenServer)
{
	local::StoredTarget stored = youtube("t1", stream::Canvas::Main);

	stored.platform = stream::Platform::Twitch;
	stored.url = "rtmp://euc10.contribute.live-video.net/app/";

	stream::Target target = local::target_of(stored, "live_1_a");

	CHECK(target.url == "rtmp://euc10.contribute.live-video.net/app/");
	CHECK(stream::shown_name(target) == "Twitch");
	CHECK(stream::codec_fits(stream::Platform::Twitch, "h264"));
	CHECK(!stream::codec_fits(stream::Platform::Twitch, "hevc"));
}

OVERLAY_TEST(StateNamesTheMainAndATwitchTarget)
{
	local::StateInput input;
	local::StoredTarget twitch = youtube("t1", stream::Canvas::Main);

	twitch.platform = stream::Platform::Twitch;
	input.rows = {row_of(twitch, multistream::State::Live, 0)};
	input.main = local::MainKind::YouTube;

	std::string data = local::state_data(input);
	json state = json::parse(data);

	CHECK(state["main"] == "youtube");
	CHECK(state["targets"][0]["platform"] == "twitch");
	CHECK(state["targets"][0]["label"] == "Twitch");
	CHECK(local::clean_state(data) == data);
}

OVERLAY_TEST(CleanStateRefusesAnUnknownMain)
{
	std::string state = R"({"targets":[],"dualFormat":{"on":false},"youtubeVerticalAlone":false,"main":"kick",)"
			    R"("verticalWanted":false})";
	std::string missing = R"({"targets":[],"dualFormat":{"on":false},"youtubeVerticalAlone":false})";

	CHECK(local::clean_state(state).empty());
	CHECK(local::clean_state(missing).empty());
}

OVERLAY_TEST(StoredTwitchTargetIsNeverVertical)
{
	local::StoredTarget twitch = youtube("t1", stream::Canvas::Vertical);

	twitch.platform = stream::Platform::Twitch;

	CHECK(local::read_targets({{"targets", local::targets_json({twitch})}}).empty());
}

OVERLAY_TEST(TargetOfTheMainStreamReadsOff)
{
	local::StoredTarget target = youtube("t1", stream::Canvas::Main);
	local::Live live;

	live.main_stream = true;

	CHECK(std::string(local::wire_state(target, live)) == "off");
}

OVERLAY_TEST(StateSaysWhetherTheVerticalIsWanted)
{
	local::StateInput input;

	input.vertical_wanted = true;

	std::string data = local::state_data(input);

	CHECK(json::parse(data)["verticalWanted"] == true);
	CHECK(local::clean_state(data) == data);
}

OVERLAY_TEST(SectionShowsNothingOffAir)
{
	local::MainLine main = {"Twitch", false, 6000};

	CHECK(local::section_rows(main, {row_of(youtube("t1", stream::Canvas::Main), multistream::State::Live, 0)},
				  true)
		      .empty());
}

OVERLAY_TEST(SectionListsTheMainThenWhatSendsOrFails)
{
	local::MainLine main = {"Twitch", true, 6000};
	local::Row live = row_of(youtube("t1", stream::Canvas::Vertical), multistream::State::Live, 0);
	local::Row failed = row_of(custom("t2"), multistream::State::Stopped, -2);
	local::Row starting = row_of(youtube("t3", stream::Canvas::Main), multistream::State::Starting, 0);

	live.live.kbps = 5900;

	std::vector<local::SectionRow> rows = local::section_rows(main, {live, failed, starting}, true);

	CHECK(rows.size() == 4);
	CHECK(rows[0].main && rows[0].name == "Twitch" && rows[0].kbps == 6000);
	CHECK(rows[1].name == "YouTube" && rows[1].vertical && rows[1].kbps == 5900 && !rows[1].trouble);
	CHECK(rows[2].name == "live.example" && rows[2].trouble &&
	      std::string(rows[2].code) == "OBS_OUTPUT_CONNECT_FAILED");
	CHECK(rows[3].dual && rows[3].vertical);
}

OVERLAY_TEST(MbpsHasOneDecimal)
{
	CHECK(local::mbps_text(5900) == "5.9");
	CHECK(local::mbps_text(6049) == "6.0");
	CHECK(local::mbps_text(0) == "0.0");
}

OVERLAY_TEST(TwitchServerDefaultsToAutoAndIsChecked)
{
	local::StoredTarget twitch = youtube("t1", stream::Canvas::Main);
	json list;

	twitch.platform = stream::Platform::Twitch;
	twitch.url = stream::TWITCH_AUTO;
	list = local::targets_json({twitch});
	list[0].erase("url");

	std::vector<local::StoredTarget> read = local::read_targets({{"targets", list}});
	local::TargetForm evil = form_of(stream::Platform::Twitch, "rtmp://evil.example/app", "live_1_a");

	CHECK(read.size() == 1);
	CHECK(read[0].url == stream::TWITCH_AUTO);
	CHECK(local::check_form(evil, nullptr) == "Targets.BadServer");
}

OVERLAY_TEST(TwitchServerChangeNeedsTheKeyAgain)
{
	local::StoredTarget before = youtube("t1", stream::Canvas::Main);

	before.platform = stream::Platform::Twitch;
	before.url = stream::TWITCH_AUTO;

	local::TargetForm moved = form_of(stream::Platform::Twitch, "rtmp://euc10.contribute.live-video.net/app/", "");

	CHECK(local::check_form(moved, &before) == "Targets.BadTwitchKey");
}

OVERLAY_TEST(NoEditIsAcceptedWhileLive)
{
	CHECK(!local::edits_allowed(true));
	CHECK(local::edits_allowed(false));
}

namespace {

const char *const TWITCH_KEY = "live_123456789_AbCdEf0123";
const char *const TWITCH_INGEST = "rtmp://euc10.contribute.live-video.net/app/";

/* saved — цель, как её пишет окно: адрес из `stored_url`, ключ уже запечатан. */
local::StoredTarget saved(const local::TargetForm &form)
{
	local::StoredTarget target;

	target.id = "t1";
	target.platform = form.platform;
	target.name = form.name;
	target.url = local::stored_url(form);
	target.sealed_key = "sealed";

	return target;
}

/* toggled — форма включателя, как её собирает окно: цель без ключа. */
local::TargetForm toggled(const local::StoredTarget &target)
{
	local::TargetForm form;

	form.platform = target.platform;
	form.name = target.name;
	form.url = target.url;
	form.enabled = !target.enabled;

	return form;
}

} // namespace

OVERLAY_TEST(SavedTwitchTargetTurnsOnWithoutItsKey)
{
	local::TargetForm form = form_of(stream::Platform::Twitch, stream::TWITCH_AUTO, TWITCH_KEY);
	local::StoredTarget target = saved(form);

	std::string refusal = local::check_form(toggled(target), &target);

	CHECK(target.url == stream::TWITCH_AUTO);
	CHECK(refusal.empty());
}

OVERLAY_TEST(ChosenTwitchIngestSurvivesASave)
{
	local::TargetForm form = form_of(stream::Platform::Twitch, TWITCH_INGEST, TWITCH_KEY);
	local::StoredTarget target = saved(form);

	nlohmann::json file = {{"targets", local::targets_json({target})}};

	std::vector<local::StoredTarget> read = local::read_targets(file);

	CHECK(read.size() == 1);
	CHECK(!read.empty() && read[0].url == TWITCH_INGEST);
	CHECK(!read.empty() && local::target_of(read[0], TWITCH_KEY).url == TWITCH_INGEST);
}

OVERLAY_TEST(YouTubeTargetStoresNoUrl)
{
	local::TargetForm form = form_of(stream::Platform::YouTube, "rtmp://stray.example/app", KEY);

	CHECK(local::stored_url(form).empty());
}

OVERLAY_TEST(AnOwnRtmpToAnIngestTellsTheServerItsPlatform)
{
	local::StateInput input;
	local::StoredTarget youtube_ingest = custom("t1");
	local::StoredTarget twitch_ingest = custom("t2");

	youtube_ingest.url = "rtmps://a.rtmps.youtube.com/live2";
	twitch_ingest.url = "rtmps://fra05.contribute.live-video.net/app";
	input.rows = {row_of(youtube_ingest, multistream::State::Stopped, 0),
		      row_of(twitch_ingest, multistream::State::Stopped, 0),
		      row_of(custom("t3"), multistream::State::Stopped, 0),
		      row_of(youtube("t4", stream::Canvas::Main), multistream::State::Stopped, 0)};

	std::string data = local::state_data(input);
	json state = json::parse(data);

	CHECK(state["targets"][0]["ingest"] == "youtube");
	CHECK(state["targets"][1]["ingest"] == "twitch");
	CHECK(!state["targets"][2].contains("ingest"));
	CHECK(!state["targets"][3].contains("ingest"));
	CHECK(local::clean_state(data) == data);
}

OVERLAY_TEST(TheStateFilterKeepsOnlyAKnownIngestOfAnOwnRtmp)
{
	json given = json::parse(local::state_data(local::StateInput()));
	json strange = {
		{"id", "t1"},      {"platform", "custom"}, {"label", "live.example"}, {"canvas", "main"},
		{"enabled", true}, {"state", "off"},       {"ingest", "kick"},
	};
	json youtube_row = {
		{"id", "t2"},      {"platform", "youtube"}, {"label", "YouTube"}, {"canvas", "main"},
		{"enabled", true}, {"state", "off"},        {"ingest", "twitch"},
	};

	given["targets"] = json::array({strange, youtube_row});

	json kept = json::parse(local::clean_state(given.dump()));

	CHECK(!kept["targets"][0].contains("ingest"));
	CHECK(!kept["targets"][1].contains("ingest"));
}
