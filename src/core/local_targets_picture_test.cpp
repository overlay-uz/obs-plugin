/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "local_targets.hpp"

#include <nlohmann/json.hpp>

#include "testing.hpp"

namespace {

using nlohmann::json;
namespace local = overlay::local;
namespace stream = overlay::stream;
namespace youtube = overlay::youtube;

local::StoredTarget own_youtube(const std::string &id)
{
	local::StoredTarget target;

	target.id = id;
	target.sealed_key = "c2VhbGVk";
	target.hint = "k3F9";
	target.own_picture = true;

	return target;
}

json item_of(const std::string &state, size_t index)
{
	return json::parse(state)["targets"][index];
}

} // namespace

OVERLAY_TEST(OnlyAYouTubeHorizontalTargetKeepsItsOwnPicture)
{
	local::StoredTarget vertical = own_youtube("t2");
	local::StoredTarget twitch = own_youtube("t3");

	vertical.canvas = stream::Canvas::Vertical;
	twitch.platform = stream::Platform::Twitch;
	twitch.url = stream::TWITCH_AUTO;

	json file = {{"targets", local::targets_json({own_youtube("t1"), vertical, twitch})}};
	std::vector<local::StoredTarget> read = local::read_targets(file);

	CHECK(read.size() == 3);
	CHECK(read[0].own_picture);
	CHECK(!read[1].own_picture);
	CHECK(!read[2].own_picture);
}

OVERLAY_TEST(AVerticalTargetFromTheFileDropsItsOwnPicture)
{
	json file = {{"targets", local::targets_json({own_youtube("t1")})}};

	file["targets"][0]["canvas"] = "vertical";
	file["targets"][0]["ownPicture"] = true;

	CHECK(!local::read_targets(file)[0].own_picture);
}

OVERLAY_TEST(AFileWithoutOwnPictureReadsAsTheSharedOne)
{
	json file = {{"targets", local::targets_json({own_youtube("t1")})}};

	file["targets"][0].erase("ownPicture");

	CHECK(!local::read_targets(file)[0].own_picture);
}

OVERLAY_TEST(TheCanvasIsWantedOnlyForAnEnabledOwnPicture)
{
	local::StoredTarget target = own_youtube("t1");

	CHECK(local::own_picture_wanted({target}));

	target.enabled = false;

	CHECK(!local::own_picture_wanted({target}));

	target.enabled = true;
	target.own_picture = false;

	CHECK(!local::own_picture_wanted({target}));
}

OVERLAY_TEST(TheStateSaysTheOwnPictureAndWhyItGaveWay)
{
	local::StateInput input;
	local::Row own;
	local::Row fallback;
	local::Row shared;

	own.target = own_youtube("t1");
	own.live.picture = youtube::Picture::Own;
	fallback.target = own_youtube("t2");
	fallback.live.picture = youtube::Picture::Fallback;
	fallback.live.refusal = youtube::Refusal::Software;
	shared.target = own_youtube("t3");
	input.rows = {own, fallback, shared};
	input.youtube_canvas.ready = true;

	std::string state = local::state_data(input);

	CHECK(item_of(state, 0)["picture"] == "own");
	CHECK(!item_of(state, 0).contains("pictureCode"));
	CHECK(item_of(state, 1)["pictureCode"] == "software");
	CHECK(!item_of(state, 2).contains("picture"));
	CHECK(json::parse(state)["youtubeCanvas"]["state"] == "ready");
}

OVERLAY_TEST(CleanStateKeepsTheOwnPictureOfAYouTubeRowOnly)
{
	local::StateInput input;
	local::Row own;

	own.target = own_youtube("t1");
	own.live.picture = youtube::Picture::Fallback;
	own.live.refusal = youtube::Refusal::Encoder;
	input.rows = {own};
	input.youtube_canvas.ready = true;
	input.youtube_canvas.partial = true;

	json state = json::parse(local::state_data(input));
	json kept = json::parse(local::clean_state(state.dump()));

	CHECK(kept["targets"][0]["picture"] == "fallback");
	CHECK(kept["targets"][0]["pictureCode"] == "encoder");
	CHECK(kept["youtubeCanvas"]["state"] == "partial");

	state["targets"][0]["canvas"] = "vertical";
	state["targets"][0]["pictureCode"] = "C:\\key";
	state["youtubeCanvas"]["state"] = "rtmp://key";
	kept = json::parse(local::clean_state(state.dump()));

	CHECK(!kept["targets"][0].contains("picture"));
	CHECK(!kept.contains("youtubeCanvas"));
}

OVERLAY_TEST(CleanStateDropsAStrangePictureReason)
{
	local::StateInput input;
	local::Row own;

	own.target = own_youtube("t1");
	own.live.picture = youtube::Picture::Fallback;
	own.live.refusal = youtube::Refusal::Canvas;
	input.rows = {own};

	json state = json::parse(local::state_data(input));

	state["targets"][0]["pictureCode"] = "secret";

	json kept = json::parse(local::clean_state(state.dump()));

	CHECK(kept["targets"][0]["picture"] == "fallback");
	CHECK(!kept["targets"][0].contains("pictureCode"));
}

OVERLAY_TEST(CleanStateKeepsTheScalingReason)
{
	local::StateInput input;
	local::Row own;

	own.target = own_youtube("t1");
	own.live.picture = youtube::Picture::Fallback;
	own.live.refusal = youtube::Refusal::Scaling;
	input.rows = {own};

	json kept = json::parse(local::clean_state(local::state_data(input)));

	CHECK(kept["targets"][0]["pictureCode"] == "scaling");
}
