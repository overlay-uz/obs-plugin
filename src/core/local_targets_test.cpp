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

OVERLAY_TEST(CleanStateDropsEveryFieldButItsOwn)
{
	std::string given = R"({"targets":[{"id":"t1","platform":"custom","label":"live.example","canvas":"main",)"
			    R"("enabled":true,"state":"live","key":"SECRETKEY","url":"rtmp://live.example/app"}],)"
			    R"("dualFormat":{"on":false,"key":"x"},"youtubeVerticalAlone":false,"url":"rtmp://x"})";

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
				R"("youtubeVerticalAlone":false})";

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

OVERLAY_TEST(EditOnAirRestartsOnlyAChangedTarget)
{
	local::StoredTarget before = youtube("t1", stream::Canvas::Main);
	local::StoredTarget renamed = before;
	local::StoredTarget rekeyed = before;
	local::StoredTarget disabled = before;

	renamed.name = "Другое";
	rekeyed.sealed_key = "bmV3";
	disabled.enabled = false;

	local::Change rename = local::change_of(&before, &renamed, true);
	local::Change rekey = local::change_of(&before, &rekeyed, true);
	local::Change disable = local::change_of(&before, &disabled, true);
	local::Change added = local::change_of(nullptr, &before, true);
	local::Change removed = local::change_of(&before, nullptr, true);

	CHECK(!rename.stop && !rename.start);
	CHECK(rekey.stop && rekey.start);
	CHECK(disable.stop && !disable.start);
	CHECK(!added.stop && added.start);
	CHECK(removed.stop && !removed.start);
}

OVERLAY_TEST(EditOffAirTouchesNoOutput)
{
	local::StoredTarget before = youtube("t1", stream::Canvas::Main);
	local::StoredTarget after = before;

	after.canvas = stream::Canvas::Vertical;

	local::Change change = local::change_of(&before, &after, false);

	CHECK(!change.stop && !change.start);
}

OVERLAY_TEST(CleanStateRefusesAForeignIdAndADotlessLabel)
{
	std::string foreign_id = R"({"targets":[{"id":"abcd1234","platform":"custom","label":"live.example",)"
				 R"("canvas":"main","enabled":true,"state":"live"}],"dualFormat":{"on":false},)"
				 R"("youtubeVerticalAlone":false})";
	std::string dotless = R"({"targets":[{"id":"t1","platform":"custom","label":"secretkey1234",)"
			      R"("canvas":"main","enabled":true,"state":"live"}],"dualFormat":{"on":false},)"
			      R"("youtubeVerticalAlone":false})";

	CHECK(local::clean_state(foreign_id).empty());
	CHECK(local::clean_state(dotless).empty());
}
