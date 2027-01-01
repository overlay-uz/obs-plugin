/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "events.hpp"

#include <nlohmann/json.hpp>

#include "testing.hpp"

namespace {

using nlohmann::json;

overlay::AppOrigin production()
{
	return overlay::app_origin("wss://app.overlay.uz/ws");
}

std::string transform(int item, int x)
{
	json data = {
		{"sceneUuid", "scene-1"},
		{"sceneItemId", item},
		{"sceneItemTransform", {{"positionX", x}}},
	};

	return data.dump();
}

int position_of(const std::string &frame)
{
	return json::parse(frame)["data"]["sceneItemTransform"]["positionX"].get<int>();
}

json cleaned(const char *type, const json &data)
{
	return json::parse(overlay::clean_event_data(type, data.dump(), production()));
}

} // namespace

OVERLAY_TEST(EveryEventOfThePlanIsForwarded)
{
	const char *forwarded[] = {
		"CurrentProgramSceneChanged",
		"SceneNameChanged",
		"CurrentSceneCollectionChanging",
		"CurrentSceneCollectionChanged",
		"CurrentProfileChanged",
		"SceneItemCreated",
		"SceneItemRemoved",
		"SceneItemEnableStateChanged",
		"SceneItemListReindexed",
		"SceneItemTransformChanged",
		"InputCreated",
		"InputRemoved",
		"InputNameChanged",
		"InputSettingsChanged",
		"StreamStateChanged",
		"OverlaySceneItemMoved",
		"OverlayMultistreamState",
		"OverlayVerticalState",
		"OverlayCovered",
	};

	for (const char *type : forwarded) {
		CHECK(overlay::is_forwarded(type));
	}
}

OVERLAY_TEST(OtherEventsStayInObs)
{
	const char *kept[] = {"StudioModeStateChanged",
			      "InputMuteStateChanged",
			      "ExitStarted",
			      "InputVolumeMeters",
			      "VendorEvent",
			      "CustomEvent",
			      "RecordStateChanged",
			      "SourceFilterCreated",
			      "MediaInputPlaybackStarted",
			      "inputcreated",
			      ""};

	overlay::EventFilter filter(production());

	for (const char *type : kept) {
		CHECK(!overlay::is_forwarded(type));
		CHECK(filter.take(type, "{}", overlay::Clock::now()).empty());
	}
}

OVERLAY_TEST(CreatedForeignInputLosesItsSettings)
{
	json shown = cleaned("InputCreated", {
						     {"inputName", "Виджет"},
						     {"inputKind", "browser_source"},
						     {"inputSettings", {{"url", "https://widget.example/token"}}},
						     {"defaultInputSettings", {{"css", "x"}}},
					     });

	CHECK(shown["inputName"] == "Виджет");
	CHECK(shown["inputSettings"].empty());
	CHECK(!shown.contains("defaultInputSettings"));
	CHECK(shown.dump().find("token") == std::string::npos);
}

OVERLAY_TEST(CreatedOurBrowserSourceKeepsOnlyItsUrl)
{
	json shown = cleaned("InputCreated",
			     {
				     {"inputKind", "browser_source"},
				     {"inputSettings", {{"url", "https://app.overlay.uz/?key=k"}, {"css", "x"}}},
				     {"defaultInputSettings", {{"css", "y"}}},
			     });

	CHECK(shown["inputSettings"]["url"] == "https://app.overlay.uz/?key=k");
	CHECK(shown["inputSettings"].size() == 1);
	CHECK(!shown.contains("defaultInputSettings"));
}

OVERLAY_TEST(CreatedOtherKindOnOurHostLosesItsSettings)
{
	json shown = cleaned("InputCreated", {
						     {"inputKind", "vlc_source"},
						     {"inputSettings", {{"url", "https://app.overlay.uz/x"}}},
					     });

	CHECK(shown["inputSettings"].empty());
}

OVERLAY_TEST(ChangedSettingsKeepOnlyOurUrl)
{
	json ours = cleaned("InputSettingsChanged",
			    {
				    {"inputName", "Фон"},
				    {"inputSettings", {{"url", "https://app.overlay.uz/"}, {"fps", 30}}},
			    });
	json foreign = cleaned("InputSettingsChanged", {
							       {"inputName", "Камера"},
							       {"inputSettings", {{"device", "secret"}}},
						       });

	CHECK(ours["inputSettings"]["url"] == "https://app.overlay.uz/");
	CHECK(ours["inputSettings"].size() == 1);
	CHECK(foreign["inputSettings"].empty());
}

OVERLAY_TEST(OtherEventsKeepTheirDataAsIs)
{
	std::string data = "{\"sceneName\":\"Game\"}";

	CHECK(overlay::clean_event_data("CurrentProgramSceneChanged", data, production()) == data);
}

OVERLAY_TEST(FirstTransformGoesAtOnceAndTheFloodIsHeld)
{
	overlay::EventFilter filter(production());
	overlay::Clock::time_point start = overlay::Clock::now();

	std::vector<std::string> first = filter.take("SceneItemTransformChanged", transform(1, 10), start);
	std::vector<std::string> second =
		filter.take("SceneItemTransformChanged", transform(1, 20), start + std::chrono::milliseconds(10));

	CHECK(first.size() == 1);
	CHECK(position_of(first[0]) == 10);
	CHECK(second.empty());
}

OVERLAY_TEST(HeldTransformGoesOutLatestWhenItsTimeComes)
{
	overlay::EventFilter filter(production());
	overlay::Clock::time_point start = overlay::Clock::now();

	filter.take("SceneItemTransformChanged", transform(1, 10), start);
	filter.take("SceneItemTransformChanged", transform(1, 20), start + std::chrono::milliseconds(10));
	filter.take("SceneItemTransformChanged", transform(1, 30), start + std::chrono::milliseconds(20));

	CHECK(filter.due(start + std::chrono::milliseconds(99)).empty());

	std::vector<std::string> frames = filter.due(start + std::chrono::milliseconds(100));

	CHECK(frames.size() == 1);
	CHECK(position_of(frames[0]) == 30);
	CHECK(filter.due(start + std::chrono::milliseconds(500)).empty());
}

OVERLAY_TEST(TransformsOfTwoItemsDoNotHoldEachOther)
{
	overlay::EventFilter filter(production());
	overlay::Clock::time_point start = overlay::Clock::now();

	CHECK(filter.take("SceneItemTransformChanged", transform(1, 10), start).size() == 1);
	CHECK(filter.take("SceneItemTransformChanged", transform(2, 10), start).size() == 1);
}

OVERLAY_TEST(AnotherEventReleasesHeldTransformsFirst)
{
	overlay::EventFilter filter(production());
	overlay::Clock::time_point start = overlay::Clock::now();

	filter.take("SceneItemTransformChanged", transform(1, 10), start);
	filter.take("SceneItemTransformChanged", transform(1, 20), start);

	std::vector<std::string> frames = filter.take("SceneItemRemoved", "{\"sceneItemId\":1}", start);

	CHECK(frames.size() == 2);
	CHECK(position_of(frames[0]) == 20);
	CHECK(json::parse(frames[1])["type"] == "SceneItemRemoved");
}

OVERLAY_TEST(TenTransformsASecondGetThroughADrag)
{
	overlay::EventFilter filter(production());
	overlay::Clock::time_point start = overlay::Clock::now();
	size_t sent = 0;

	for (int ms = 0; ms < 1000; ms += 5) {
		overlay::Clock::time_point now = start + std::chrono::milliseconds(ms);

		sent += filter.take("SceneItemTransformChanged", transform(1, ms), now).size();
		sent += filter.due(now).size();
	}

	CHECK(sent >= 9);
	CHECK(sent <= 11);
}

namespace {

std::string moved(int item)
{
	json data = {
		{"sceneName", "Game"},
		{"sceneItemId", item},
		{"sceneItemTransform", {{"positionX", 1}}},
		{"sourceSettings", {{"device", "secret"}}},
	};

	return data.dump();
}

} // namespace

OVERLAY_TEST(AMoveCarriesOnlyItsSceneAndItem)
{
	overlay::EventFilter filter(production());

	std::vector<std::string> frames = filter.take("OverlaySceneItemMoved", moved(1), overlay::Clock::now());

	CHECK(frames.size() == 1);
	CHECK(json::parse(frames[0])["type"] == "OverlaySceneItemMoved");
	CHECK(json::parse(frames[0])["data"] == json({{"sceneName", "Game"}, {"sceneItemId", 1}}));
}

OVERLAY_TEST(ADragOfMovesGoesTenTimesASecondAndItsEndIsKept)
{
	overlay::EventFilter filter(production());
	overlay::Clock::time_point start = overlay::Clock::now();

	CHECK(filter.take("OverlaySceneItemMoved", moved(1), start).size() == 1);
	CHECK(filter.take("OverlaySceneItemMoved", moved(1), start + std::chrono::milliseconds(50)).empty());
	CHECK(filter.take("OverlaySceneItemMoved", moved(1), start + std::chrono::milliseconds(80)).empty());
	CHECK(filter.due(start + std::chrono::milliseconds(99)).empty());
	CHECK(filter.due(start + std::chrono::milliseconds(100)).size() == 1);
	CHECK(filter.take("OverlaySceneItemMoved", moved(1), start + std::chrono::milliseconds(200)).size() == 1);
	CHECK(filter.due(start + std::chrono::milliseconds(900)).empty());
}

OVERLAY_TEST(AMoveAndATransformOfOneItemDoNotHoldEachOther)
{
	overlay::EventFilter filter(production());
	overlay::Clock::time_point start = overlay::Clock::now();

	CHECK(filter.take("OverlaySceneItemMoved", moved(1), start).size() == 1);
	CHECK(filter.take("SceneItemTransformChanged", moved(1), start).size() == 1);
}

OVERLAY_TEST(MultistreamStateLeavesWithItsFieldsOnly)
{
	overlay::EventFilter filter(production());
	std::string data =
		R"({"targets":[{"id":"t1","platform":"custom","label":"live.example","canvas":"main",)"
		R"("enabled":true,"state":"failed","code":"OBS_OUTPUT_CONNECT_FAILED","key":"SECRET",)"
		R"("url":"rtmp://live.example/app"}],"dualFormat":{"on":false},"youtubeVerticalAlone":false,"main":"twitch","verticalWanted":false})";

	std::vector<std::string> frames = filter.take("OverlayMultistreamState", data, overlay::Clock::now());

	CHECK(frames.size() == 1);
	CHECK(frames[0].find("SECRET") == std::string::npos);
	CHECK(frames[0].find("rtmp") == std::string::npos);
	CHECK(frames[0].find("OBS_OUTPUT_CONNECT_FAILED") != std::string::npos);
}

OVERLAY_TEST(CrookedOwnEventStaysInObs)
{
	overlay::EventFilter filter(production());

	CHECK(filter.take("OverlayMultistreamConfirmed", R"({"id":"yt","confirmed":true})", overlay::Clock::now())
		      .empty());
	CHECK(filter.take("OverlayMultistreamState", "[]", overlay::Clock::now()).empty());
}

OVERLAY_TEST(VerticalStateLeavesWithItsFourFieldsOnly)
{
	overlay::EventFilter filter(production());
	std::string data = R"({"canvas":"ready","on":true,"dualFormat":"off","scene":true,"url":"https://x/?key=k"})";

	std::vector<std::string> frames = filter.take("OverlayVerticalState", data, overlay::Clock::now());

	CHECK(frames.size() == 1);
	CHECK(frames[0].find("key") == std::string::npos);
	CHECK(filter.take("OverlayVerticalState", "{}", overlay::Clock::now()).empty());
}
