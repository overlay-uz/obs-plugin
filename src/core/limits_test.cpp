/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "limits.hpp"

#include <nlohmann/json.hpp>

#include "testing.hpp"

namespace {

using nlohmann::json;

/* looked_up — что ищет `src/obs/facts.cpp`: uuid, а имя — только без uuid. */
std::string looked_up(const overlay::SceneRef &ref)
{
	return ref.uuid.empty() ? ref.name : ref.uuid;
}

/*
 * FakeObs — подделка OBS: один вход и одна разрешённая сцена, найденные так же, как их ищет плагин.
 *
 * Заметки:
 * - Пустой `input_key` — вход отвечает на любое имя: так проще тестам, которым неважно, как он назван.
 */
struct FakeObs {
	overlay::InputFacts input;
	std::string input_key;
	std::string program_scene = "Game";
	std::string asked_input;

	overlay::ObsFacts facts()
	{
		overlay::ObsFacts given;

		given.input = [this](const overlay::SceneRef &ref) {
			asked_input = looked_up(ref);

			return input_key.empty() || asked_input == input_key ? input : overlay::InputFacts();
		};
		given.within_program = [this](const overlay::SceneRef &ref) {
			return looked_up(ref) == program_scene;
		};

		return given;
	}
};

overlay::AppOrigin production()
{
	return overlay::app_origin("wss://app.overlay.uz/ws");
}

overlay::Request request_of(const char *type, const json &data)
{
	overlay::Request request;

	request.type = type;
	request.data = data.dump();

	return request;
}

json toggle_data(const char *scene)
{
	return {{"sceneName", scene}, {"sceneItemId", 1}, {"sceneItemEnabled", true}};
}

overlay::InputFacts browser_at(const char *url)
{
	overlay::InputFacts input;

	input.found = true;
	input.kind = "browser_source";
	input.url = url;

	return input;
}

json cut_settings(const json &answer)
{
	FakeObs obs;
	overlay::Limits limits(obs.facts(), production());
	overlay::Cut cut = limits.after("GetInputSettings", answer.dump());

	return json::parse(cut.data);
}

} // namespace

OVERLAY_TEST(ToggleInTheProgramSceneIsAllowed)
{
	FakeObs obs;
	overlay::Limits limits(obs.facts(), production());

	CHECK(limits.before(request_of("SetSceneItemEnabled", toggle_data("Game")), overlay::Clock::now()).empty());
}

OVERLAY_TEST(ToggleOutsideTheProgramSceneIsRefused)
{
	FakeObs obs;
	overlay::Limits limits(obs.facts(), production());

	CHECK(!limits.before(request_of("SetSceneItemEnabled", toggle_data("Other")), overlay::Clock::now()).empty());
}

OVERLAY_TEST(ToggleWithoutAnySceneIsRefused)
{
	FakeObs obs;
	overlay::Limits limits(obs.facts(), production());
	json data = {{"sceneItemId", 1}, {"sceneItemEnabled", true}};

	CHECK(!limits.before(request_of("SetSceneItemEnabled", data), overlay::Clock::now()).empty());
}

OVERLAY_TEST(ToggleNamingTheSceneTwiceIsRefused)
{
	FakeObs obs;
	overlay::Limits limits(obs.facts(), production());
	json data = {{"sceneName", "Offline"}, {"sceneUuid", "Game"}, {"sceneItemId", 1}, {"sceneItemEnabled", false}};

	CHECK(!limits.before(request_of("SetSceneItemEnabled", data), overlay::Clock::now()).empty());
}

OVERLAY_TEST(ToggleWithANullNameGoesByItsUuid)
{
	FakeObs obs;
	overlay::Limits limits(obs.facts(), production());
	json data = {{"sceneName", nullptr}, {"sceneUuid", "Game"}, {"sceneItemId", 1}, {"sceneItemEnabled", false}};

	CHECK(limits.before(request_of("SetSceneItemEnabled", data), overlay::Clock::now()).empty());
}

OVERLAY_TEST(ToggleThirtyOneInAMinuteIsRefusedAndTheWindowFrees)
{
	FakeObs obs;
	overlay::Limits limits(obs.facts(), production());
	overlay::Request request = request_of("SetSceneItemEnabled", toggle_data("Game"));
	overlay::Clock::time_point start = overlay::Clock::now();

	for (int i = 0; i < 30; i++) {
		CHECK(limits.before(request, start).empty());
	}

	CHECK(!limits.before(request, start + std::chrono::seconds(59)).empty());
	CHECK(limits.before(request, start + std::chrono::seconds(60)).empty());
}

OVERLAY_TEST(CameraShotNinthInASecondIsRefusedAndTheWindowFrees)
{
	FakeObs obs;
	overlay::Limits limits(obs.facts(), production());
	overlay::Request request = request_of("OverlayCameraShot", {{"sourceUuid", "cam"}});
	overlay::Clock::time_point start = overlay::Clock::now();

	for (int i = 0; i < 8; i++) {
		CHECK(limits.before(request, start).empty());
	}

	CHECK(limits.before(request, start + std::chrono::milliseconds(999)) ==
	      "more than 8 OverlayCameraShot a second");
	CHECK(limits.before(request, start + std::chrono::seconds(1)).empty());
}

OVERLAY_TEST(CameraShotsCountApartFromToggles)
{
	FakeObs obs;
	overlay::Limits limits(obs.facts(), production());
	overlay::Request shot = request_of("OverlayCameraShot", {{"sourceUuid", "cam"}});
	overlay::Request toggle = request_of("SetSceneItemEnabled", toggle_data("Game"));
	overlay::Clock::time_point start = overlay::Clock::now();

	for (int i = 0; i < 8; i++) {
		limits.before(shot, start);
	}

	CHECK(limits.before(toggle, start).empty());
}

OVERLAY_TEST(RefusedToggleSpendsNothingFromTheMinute)
{
	FakeObs obs;
	overlay::Limits limits(obs.facts(), production());
	overlay::Clock::time_point start = overlay::Clock::now();
	overlay::Request foreign = request_of("SetSceneItemEnabled", toggle_data("Other"));
	overlay::Request ours = request_of("SetSceneItemEnabled", toggle_data("Game"));

	for (int i = 0; i < 100; i++) {
		limits.before(foreign, start);
	}

	CHECK(limits.before(ours, start).empty());
}

OVERLAY_TEST(RefreshOfOurBrowserSourceIsAllowed)
{
	FakeObs obs;
	obs.input = browser_at("https://app.overlay.uz/?key=k");

	overlay::Limits limits(obs.facts(), production());
	json data = {{"inputName", "Фон"}, {"propertyName", "refreshnocache"}};

	CHECK(limits.before(request_of("PressInputPropertiesButton", data), overlay::Clock::now()).empty());
	CHECK(obs.asked_input == "Фон");
}

OVERLAY_TEST(RefreshNamingTheInputTwiceIsRefused)
{
	FakeObs obs;
	obs.input = browser_at("https://app.overlay.uz/?key=k");
	obs.input_key = "our-uuid";

	overlay::Limits limits(obs.facts(), production());
	json data = {{"inputName", "Alerts"}, {"inputUuid", "our-uuid"}, {"propertyName", "refreshnocache"}};

	CHECK(!limits.before(request_of("PressInputPropertiesButton", data), overlay::Clock::now()).empty());
}

OVERLAY_TEST(EveryRequestNamingItsSourceTwiceIsRefused)
{
	FakeObs obs;
	overlay::Limits limits(obs.facts(), production());
	json scene_items = {{"sceneName", "Game"}, {"sceneUuid", "Game"}};
	json settings = {{"inputName", "Фон"}, {"inputUuid", "u-1"}};
	json shot = {{"sourceName", "Камера"}, {"sourceUuid", "cam"}};

	CHECK(!limits.before(request_of("GetSceneItemList", scene_items), overlay::Clock::now()).empty());
	CHECK(!limits.before(request_of("GetInputSettings", settings), overlay::Clock::now()).empty());
	CHECK(!limits.before(request_of("OverlayCameraShot", shot), overlay::Clock::now()).empty());
}

OVERLAY_TEST(RefreshOfAnotherButtonIsRefused)
{
	FakeObs obs;
	obs.input = browser_at("https://app.overlay.uz/");

	overlay::Limits limits(obs.facts(), production());
	json data = {{"inputName", "Фон"}, {"propertyName", "activate"}};

	CHECK(!limits.before(request_of("PressInputPropertiesButton", data), overlay::Clock::now()).empty());
}

OVERLAY_TEST(RefreshOfAForeignOrMissingInputIsRefused)
{
	json data = {{"inputName", "Виджет"}, {"propertyName", "refreshnocache"}};
	overlay::Request request = request_of("PressInputPropertiesButton", data);

	FakeObs foreign;
	foreign.input = browser_at("https://streamelements.example/overlay/token");
	overlay::Limits foreign_limits(foreign.facts(), production());

	CHECK(!foreign_limits.before(request, overlay::Clock::now()).empty());

	FakeObs wrong_kind;
	wrong_kind.input = browser_at("https://app.overlay.uz/");
	wrong_kind.input.kind = "image_source";
	overlay::Limits kind_limits(wrong_kind.facts(), production());

	CHECK(!kind_limits.before(request, overlay::Clock::now()).empty());

	FakeObs missing;
	overlay::Limits missing_limits(missing.facts(), production());

	CHECK(!missing_limits.before(request, overlay::Clock::now()).empty());
}

OVERLAY_TEST(OtherWhitelistedRequestsPassWithoutAQuestion)
{
	FakeObs obs;
	overlay::Limits limits(obs.facts(), production());

	CHECK(limits.before(request_of("GetSceneList", json::object()), overlay::Clock::now()).empty());
}

OVERLAY_TEST(InputSettingsOfOurBrowserSourceKeepOnlyTheUrlAndItsLoadFlags)
{
	json shown = cut_settings({
		{"inputKind", "browser_source"},
		{"inputSettings",
		 {{"url", "https://app.overlay.uz/?key=k"},
		  {"shutdown", true},
		  {"restart_when_active", false},
		  {"css", "secret-css"},
		  {"width", 1920}}},
	});

	CHECK(shown["inputKind"] == "browser_source");
	CHECK(shown["inputSettings"]["url"] == "https://app.overlay.uz/?key=k");
	CHECK(shown["inputSettings"]["shutdown"] == true);
	CHECK(shown["inputSettings"]["restart_when_active"] == false);
	CHECK(shown["inputSettings"].size() == 3);
}

OVERLAY_TEST(InputSettingsOfAForeignBrowserSourceHideTheUrl)
{
	json shown = cut_settings({
		{"inputKind", "browser_source"},
		{"inputSettings", {{"url", "https://streamelements.example/overlay/token"}, {"shutdown", true}}},
	});

	CHECK(shown["inputSettings"]["url"].is_null());
	CHECK(shown["inputSettings"].size() == 1);
	CHECK(shown.dump().find("token") == std::string::npos);
}

OVERLAY_TEST(InputSettingsOfALocalFileHideTheStaleUrl)
{
	json shown = cut_settings({
		{"inputKind", "browser_source"},
		{"inputSettings", {{"url", "https://app.overlay.uz/?key=k"}, {"is_local_file", true}}},
	});

	CHECK(shown["inputSettings"]["url"].is_null());
}

OVERLAY_TEST(InputSettingsOfAnotherKindAreRefusedWithoutData)
{
	FakeObs obs;
	overlay::Limits limits(obs.facts(), production());
	json answer = {
		{"inputKind", "wasapi_input_capture"},
		{"inputSettings", {{"device_id", "secret"}}},
	};

	overlay::Cut cut = limits.after("GetInputSettings", answer.dump());

	CHECK(!cut.refusal.empty());
	CHECK(cut.data.empty());
}

OVERLAY_TEST(OtherAnswersPassUncut)
{
	FakeObs obs;
	overlay::Limits limits(obs.facts(), production());

	CHECK(limits.after("GetStats", "{\"cpuUsage\":1}").data == "{\"cpuUsage\":1}");
}

OVERLAY_TEST(SetupSceneSeventhInAMinuteIsRefused)
{
	FakeObs obs;
	overlay::Limits limits(obs.facts(), production());
	overlay::Request request = request_of("OverlaySetupScene", {{"sceneName", "Game"}});
	overlay::Clock::time_point start = overlay::Clock::now();

	for (int i = 0; i < 6; i++) {
		CHECK(limits.before(request, start).empty());
	}

	CHECK(limits.before(request, start + std::chrono::seconds(59)) == "more than 6 OverlaySetupScene a minute");
	CHECK(limits.before(request, start + std::chrono::seconds(60)).empty());
}

OVERLAY_TEST(MultistreamConfirmFourthInAMinuteIsRefused)
{
	FakeObs obs;
	overlay::Limits limits(obs.facts(), production());
	overlay::Request request = request_of("OverlayMultistreamConfirm", {{"id", "yt"}});
	overlay::Clock::time_point start = overlay::Clock::now();

	for (int i = 0; i < 3; i++) {
		CHECK(limits.before(request, start).empty());
	}

	CHECK(limits.before(request, start + std::chrono::seconds(59)) ==
	      "more than 3 OverlayMultistreamConfirm a minute");
	CHECK(limits.before(request, start + std::chrono::seconds(60)).empty());
}

OVERLAY_TEST(MultistreamStartAndStopCountApartUpToThirtyAMinute)
{
	FakeObs obs;
	overlay::Limits limits(obs.facts(), production());
	overlay::Request start_request = request_of("OverlayMultistreamStart", json::object());
	overlay::Request stop_request = request_of("OverlayMultistreamStop", json::object());
	overlay::Clock::time_point start = overlay::Clock::now();

	for (int i = 0; i < 30; i++) {
		CHECK(limits.before(start_request, start).empty());
	}

	CHECK(!limits.before(start_request, start).empty());
	CHECK(limits.before(stop_request, start).empty());
}

OVERLAY_TEST(VerticalSetupAndDualFormatSeventhInAMinuteIsRefused)
{
	FakeObs obs;
	overlay::Limits limits(obs.facts(), production());
	overlay::Clock::time_point start = overlay::Clock::now();

	for (const char *type : {"OverlayVerticalSetup", "OverlayVerticalDualFormat"}) {
		overlay::Request request = request_of(type, {{"on", true}});

		for (int i = 0; i < 6; i++) {
			CHECK(limits.before(request, start).empty());
		}

		CHECK(!limits.before(request, start).empty());
	}
}

OVERLAY_TEST(MultistreamForgetEleventhInAMinuteIsRefused)
{
	FakeObs obs;
	overlay::Limits limits(obs.facts(), production());
	overlay::Request request = request_of("OverlayMultistreamForget", json::object());
	overlay::Clock::time_point start = overlay::Clock::now();

	for (int i = 0; i < 10; i++) {
		CHECK(limits.before(request, start).empty());
	}

	CHECK(!limits.before(request, start).empty());
}
