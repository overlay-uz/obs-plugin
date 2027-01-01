/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "youtube_canvas.hpp"

#include <string>

#include "testing.hpp"

namespace {

using overlay::youtube::Kind;
using overlay::youtube::Node;
using overlay::youtube::Refusal;

const char *const SCENE_URL = "https://app.overlay.uz/scene/?key=abc";
const char *const BACKGROUND_URL = "https://app.overlay.uz/widgets/background/?key=abc";

overlay::AppOrigin origin()
{
	return overlay::app_origin("wss://app.overlay.uz/ws");
}

Node browser(const std::string &uuid, const std::string &url)
{
	Node node;

	node.kind = Kind::Browser;
	node.uuid = uuid;
	node.url = url;

	return node;
}

Node other(const std::string &uuid)
{
	Node node;

	node.uuid = uuid;

	return node;
}

Node holder(Kind kind, const std::string &uuid, std::vector<Node> children)
{
	Node node;

	node.kind = kind;
	node.uuid = uuid;
	node.children = std::move(children);

	return node;
}

} // namespace

OVERLAY_TEST(TheTwinUrlSetsOutToYoutubeAndKeepsTheKey)
{
	CHECK(overlay::youtube::twin_url(SCENE_URL) == "https://app.overlay.uz/scene/?key=abc&out=youtube");
	CHECK(overlay::youtube::twin_url("https://app.overlay.uz/widgets/chat/?out=main&key=k#x") ==
	      "https://app.overlay.uz/widgets/chat/?key=k&out=youtube#x");
	CHECK(overlay::youtube::twin_url("https://app.overlay.uz/scene/") ==
	      "https://app.overlay.uz/scene/?out=youtube");
}

OVERLAY_TEST(TheTwinUrlLeavesNoSecondOut)
{
	std::string url = overlay::youtube::twin_url("https://app.overlay.uz/scene/?out=vertical&out&key=k");

	CHECK(url == "https://app.overlay.uz/scene/?key=k&out=youtube");
}

OVERLAY_TEST(OnlyOurSceneAndWidgetPagesGetATwin)
{
	CHECK(overlay::youtube::twins_page(SCENE_URL, origin()));
	CHECK(overlay::youtube::twins_page("https://app.overlay.uz/widgets/chat/?key=k", origin()));
	CHECK(!overlay::youtube::twins_page(BACKGROUND_URL, origin()));
	CHECK(!overlay::youtube::twins_page("https://evil.example/scene/?key=k", origin()));
	CHECK(!overlay::youtube::twins_page("https://app.overlay.uz/dashboard/", origin()));
}

OVERLAY_TEST(AProgramWithoutOurPagesNeedsNoTwin)
{
	Node program = holder(Kind::Scene, "game", {other("capture"), browser("bg", BACKGROUND_URL)});
	overlay::youtube::TwinPlan plan = overlay::youtube::plan_twin(program, origin());

	CHECK(plan.browsers.empty());
	CHECK(plan.scenes.empty());
	CHECK(!plan.partial);
}

OVERLAY_TEST(EveryScenePathToOurOverlayIsCopied)
{
	Node nested = holder(Kind::Scene, "overlays", {browser("ov", SCENE_URL)});
	Node program =
		holder(Kind::Scene, "game", {other("capture"), nested, holder(Kind::Scene, "cam", {other("c")})});
	overlay::youtube::TwinPlan plan = overlay::youtube::plan_twin(program, origin());

	CHECK(plan.browsers == std::vector<std::string>{"ov"});
	CHECK((plan.scenes == std::vector<std::string>{"overlays", "game"}));
	CHECK(!plan.partial);
}

OVERLAY_TEST(OurOverlayInAGroupStaysSharedAndMarksThePlanPartial)
{
	Node program = holder(Kind::Scene, "game", {holder(Kind::Group, "group", {browser("ov", SCENE_URL)})});
	overlay::youtube::TwinPlan plan = overlay::youtube::plan_twin(program, origin());

	CHECK(plan.browsers.empty());
	CHECK(plan.scenes.empty());
	CHECK(plan.partial);
}

OVERLAY_TEST(TwinsBeyondTheLimitStayShared)
{
	std::vector<Node> items;

	for (size_t i = 0; i <= overlay::youtube::TWINS_LIMIT; i++) {
		items.push_back(browser("b" + std::to_string(i), SCENE_URL));
	}

	overlay::youtube::TwinPlan plan = overlay::youtube::plan_twin(holder(Kind::Scene, "game", items), origin());

	CHECK(plan.browsers.size() == overlay::youtube::TWINS_LIMIT);
	CHECK(plan.partial);
}

OVERLAY_TEST(ADeepTreeIsPartialOnlyWhenOurPageHidesBelowTheLimit)
{
	Node deep = browser("ov", SCENE_URL);
	Node plain = other("x");

	for (int i = 0; i <= overlay::youtube::DEPTH_LIMIT + 1; i++) {
		deep = holder(Kind::Scene, "d" + std::to_string(i), {deep});
		plain = holder(Kind::Scene, "p" + std::to_string(i), {plain});
	}

	CHECK(overlay::youtube::plan_twin(deep, origin()).partial);
	CHECK(!overlay::youtube::plan_twin(plain, origin()).partial);
}

OVERLAY_TEST(TheSameOverlayInTwoScenesHasOneTwin)
{
	Node first = holder(Kind::Scene, "a", {browser("ov", SCENE_URL)});
	Node second = holder(Kind::Scene, "b", {browser("ov", SCENE_URL)});
	overlay::youtube::TwinPlan plan =
		overlay::youtube::plan_twin(holder(Kind::Scene, "game", {first, second}), origin());

	CHECK(plan.browsers.size() == 1);
	CHECK(plan.scenes.size() == 3);
}

OVERLAY_TEST(TheSignatureChangesWithThePlan)
{
	overlay::youtube::TwinPlan plan;
	std::string before = overlay::youtube::plan_signature(plan);

	plan.browsers.push_back("ov");

	CHECK(overlay::youtube::plan_signature(plan) != before);
}

OVERLAY_TEST(OnlyAGraphicsCardEncodesTheOwnPicture)
{
	CHECK(overlay::youtube::is_hardware("obs_nvenc_h264_tex"));
	CHECK(overlay::youtube::is_hardware("jim_nvenc"));
	CHECK(overlay::youtube::is_hardware("obs_qsv11_v2"));
	CHECK(overlay::youtube::is_hardware("h264_texture_amf"));
	CHECK(!overlay::youtube::is_hardware("obs_x264"));
	CHECK(!overlay::youtube::is_hardware("ffmpeg_svt_av1"));
	CHECK(!overlay::youtube::is_hardware(""));
}

OVERLAY_TEST(TheProfileWordsOfASimpleOutputNameTheGraphicsCard)
{
	CHECK(overlay::youtube::is_hardware_setting("nvenc"));
	CHECK(overlay::youtube::is_hardware_setting("amd_hevc"));
	CHECK(overlay::youtube::is_hardware_setting("qsv_av1"));
	CHECK(overlay::youtube::is_hardware_setting("apple_h264"));
	CHECK(overlay::youtube::is_hardware_setting("obs_nvenc_h264_tex"));
	CHECK(!overlay::youtube::is_hardware_setting("x264"));
	CHECK(!overlay::youtube::is_hardware_setting("x264_lowcpu"));
}

OVERLAY_TEST(TheOwnPictureGivesWayForASoftwareEncoder)
{
	overlay::youtube::PictureFacts facts;

	facts.hardware = false;

	CHECK(overlay::youtube::picture_refusal(facts) == Refusal::Software);
}

OVERLAY_TEST(TheOwnPictureGivesWayToARescaledMainStream)
{
	overlay::youtube::PictureFacts facts;

	facts.scaled = true;

	CHECK(overlay::youtube::picture_refusal(facts) == Refusal::Scaling);
	CHECK(std::string(overlay::youtube::refusal_word(Refusal::Scaling)) == "scaling");

	facts.hardware = false;

	CHECK(overlay::youtube::picture_refusal(facts) == Refusal::Software);
}

OVERLAY_TEST(TheOwnPictureGivesWayWhenNvencSessionsRunOut)
{
	overlay::youtube::PictureFacts facts;

	facts.nvenc = true;
	facts.nvenc_active = overlay::youtube::NVENC_SESSIONS_LIMIT;

	CHECK(overlay::youtube::picture_refusal(facts) == Refusal::Sessions);

	facts.nvenc_active = overlay::youtube::NVENC_SESSIONS_LIMIT - 1;

	CHECK(overlay::youtube::picture_refusal(facts) == Refusal::None);
}

OVERLAY_TEST(TheOwnPictureGivesWayWithoutTheCanvas)
{
	overlay::youtube::PictureFacts facts;

	facts.video_ready = false;

	CHECK(overlay::youtube::picture_refusal(facts) == Refusal::Canvas);
	CHECK(std::string(overlay::youtube::refusal_word(Refusal::Canvas)) == "canvas");
	CHECK(std::string(overlay::youtube::refusal_word(Refusal::None)).empty());
}

OVERLAY_TEST(AnyVideoDifferenceMeansAnotherCanvas)
{
	overlay::youtube::VideoFacts main;

	main.base_width = 1920;
	main.base_height = 1080;
	main.fps_num = 60;
	main.fps_den = 1;

	overlay::youtube::VideoFacts canvas = main;

	CHECK(overlay::youtube::same_video(canvas, main));

	canvas.fps_num = 30;

	CHECK(!overlay::youtube::same_video(canvas, main));

	canvas = main;
	canvas.colorspace = 3;

	CHECK(!overlay::youtube::same_video(canvas, main));
}

OVERLAY_TEST(TheCanvasWordSaysNoneReadyOrPartial)
{
	overlay::youtube::CanvasFacts facts;

	CHECK(std::string(overlay::youtube::canvas_word(facts)) == "none");

	facts.ready = true;

	CHECK(std::string(overlay::youtube::canvas_word(facts)) == "ready");

	facts.partial = true;

	CHECK(std::string(overlay::youtube::canvas_word(facts)) == "partial");
}

OVERLAY_TEST(AStingerPathChangeRecopiesAfterTheRunningTransition)
{
	std::string copied = "ours-1|{\"path\":\"C:/a.webm\"}";
	std::string edited = "ours-1|{\"path\":\"C:/b.webm\"}";

	CHECK(overlay::youtube::copy_step(edited, copied, true) == overlay::youtube::CopyStep::Wait);
	CHECK(overlay::youtube::copy_step(edited, copied, false) == overlay::youtube::CopyStep::Swap);
	CHECK(overlay::youtube::copy_step(edited, edited, false) == overlay::youtube::CopyStep::Keep);
}

OVERLAY_TEST(ClearingTheLookRecopiesThePreviousTransition)
{
	std::string copied = "ours-1|{\"path\":\"C:/a.webm\"}";
	std::string previous = "fade-1|{}";

	CHECK(overlay::youtube::copy_step(previous, copied, false) == overlay::youtube::CopyStep::Swap);
}
