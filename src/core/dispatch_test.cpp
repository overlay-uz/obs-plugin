/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "dispatch.hpp"

#include <nlohmann/json.hpp>

#include "frame.hpp"
#include "limits.hpp"
#include "testing.hpp"
#include "whitelist.hpp"

namespace {

using nlohmann::json;

/* Spy — подделка obs-websocket: помнит, что у неё спросили, и отвечает заданным. */
struct Spy {
	int calls = 0;
	std::string type;
	std::string data;
	overlay::Answer answer;

	overlay::Handlers runner()
	{
		overlay::Handlers handlers;

		handlers.run = [this](const std::string &asked, const std::string &given) {
			calls++;
			type = asked;
			data = given;

			return answer;
		};

		return handlers;
	}
};

overlay::Answer ready_answer(const std::string &data)
{
	overlay::Answer answer;

	answer.ready = true;
	answer.code = overlay::SUCCESS_CODE;
	answer.data = data;

	return answer;
}

} // namespace

OVERLAY_TEST(WhitelistHoldsTheRequestsOfStepThree)
{
	const char *allowed[] = {
		"GetVersion",   "GetStats",         "GetVideoSettings",      "GetStreamStatus",
		"GetSceneList", "GetSceneItemList", "GetGroupSceneItemList", "GetSceneItemTransform",
		"GetInputList", "GetInputSettings", "SetSceneItemEnabled",   "PressInputPropertiesButton",
	};

	for (const char *type : allowed) {
		CHECK(overlay::is_allowed(type));
	}
}

OVERLAY_TEST(WhitelistRefusesEverythingElse)
{
	const char *refused[] = {
		"GetStreamServiceSettings",
		"SetStreamServiceSettings",
		"GetSourceScreenshot",
		"SaveSourceScreenshot",
		"SetInputSettings",
		"StartStream",
		"StopStream",
		"StartRecord",
		"CallVendorRequest",
		"CreateInput",
		"RemoveInput",
		"CreateScene",
		"RemoveSceneItem",
		"SetCurrentProgramScene",
		"OverlaySetup",
		"GetInputVolume",
	};

	for (const char *type : refused) {
		CHECK(!overlay::is_allowed(type));
	}

	CHECK(!overlay::is_allowed("getversion"));
	CHECK(!overlay::is_allowed("GetVersion "));
	CHECK(!overlay::is_allowed(""));
}

OVERLAY_TEST(StreamServiceSettingsIsRefusedWithoutReachingObs)
{
	Spy spy;
	spy.answer = ready_answer("{\"streamServiceSettings\":{\"key\":\"secret\"}}");

	overlay::Handled handled =
		overlay::handle_frame("{\"id\":\"7\",\"type\":\"GetStreamServiceSettings\",\"data\":{}}", spy.runner());

	json reply = json::parse(handled.reply);

	CHECK(spy.calls == 0);
	CHECK(handled.refused);
	CHECK(handled.code == overlay::REFUSED_CODE);
	CHECK(reply["id"] == "7");
	CHECK(reply["status"]["result"] == false);
	CHECK(reply["status"]["code"] == overlay::REFUSED_CODE);
	CHECK(reply["status"]["comment"] == "request is not on the plugin's whitelist");
	CHECK(reply["data"].is_null());
	CHECK(handled.reply.find("secret") == std::string::npos);
}

OVERLAY_TEST(CurrentProgramSceneIsRefusedWithoutReachingObs)
{
	Spy spy;
	spy.answer = ready_answer("{\"sceneName\":\"Main\"}");

	overlay::Handled handled =
		overlay::handle_frame("{\"id\":\"9\",\"type\":\"GetCurrentProgramScene\",\"data\":{}}", spy.runner());

	json reply = json::parse(handled.reply);

	CHECK(!overlay::is_allowed("GetCurrentProgramScene"));
	CHECK(spy.calls == 0);
	CHECK(handled.refused);
	CHECK(reply["status"]["code"] == overlay::REFUSED_CODE);
}

OVERLAY_TEST(AllowedRequestRunsWithItsDataAndReturnsTheAnswer)
{
	Spy spy;
	spy.answer = ready_answer("{\"inputs\":[]}");

	overlay::Handled handled = overlay::handle_frame(
		"{\"id\":\"a1\",\"type\":\"GetInputList\",\"data\":{\"inputKind\":\"wasapi\"}}", spy.runner());

	json reply = json::parse(handled.reply);

	CHECK(spy.calls == 1);
	CHECK(spy.type == "GetInputList");
	CHECK(json::parse(spy.data) == json({{"inputKind", "wasapi"}}));
	CHECK(!handled.refused);
	CHECK(reply["id"] == "a1");
	CHECK(reply["status"]["result"] == true);
	CHECK(reply["status"]["code"] == overlay::SUCCESS_CODE);
	CHECK(reply["data"]["inputs"] == json::array());
}

OVERLAY_TEST(RequestWithoutDataRunsWithEmptyData)
{
	Spy spy;
	spy.answer = ready_answer("{}");

	overlay::handle_frame("{\"id\":\"1\",\"type\":\"GetVersion\"}", spy.runner());

	CHECK(spy.calls == 1);
	CHECK(spy.data.empty());
}

OVERLAY_TEST(ObsRefusalKeepsItsCodeAndComment)
{
	Spy spy;
	spy.answer.ready = true;
	spy.answer.code = 600;
	spy.answer.comment = "No source was found";

	overlay::Handled handled = overlay::handle_frame(
		"{\"id\":\"2\",\"type\":\"GetSceneItemList\",\"data\":{\"sceneName\":\"Nope\"}}", spy.runner());

	json reply = json::parse(handled.reply);

	CHECK(reply["status"]["result"] == false);
	CHECK(reply["status"]["code"] == 600);
	CHECK(reply["status"]["comment"] == "No source was found");
	CHECK(reply["data"].is_null());
}

OVERLAY_TEST(MissingObsWebsocketAnswersNotReady)
{
	Spy spy;

	overlay::Handled handled = overlay::handle_frame("{\"id\":\"3\",\"type\":\"GetStats\"}", spy.runner());

	json reply = json::parse(handled.reply);

	CHECK(spy.calls == 1);
	CHECK(reply["status"]["code"] == overlay::NOT_READY_CODE);
	CHECK(reply["status"]["result"] == false);
}

OVERLAY_TEST(BadFrameWithIdIsRefused)
{
	Spy spy;

	overlay::Handled handled =
		overlay::handle_frame("{\"id\":\"4\",\"type\":\"GetStats\",\"data\":[1]}", spy.runner());

	json reply = json::parse(handled.reply);

	CHECK(spy.calls == 0);
	CHECK(reply["id"] == "4");
	CHECK(reply["status"]["code"] == overlay::BAD_FRAME_CODE);
}

OVERLAY_TEST(BadFrameWithoutIdIsDropped)
{
	Spy spy;

	overlay::Handled broken = overlay::handle_frame("not json", spy.runner());
	overlay::Handled nameless = overlay::handle_frame("{\"type\":\"GetStats\"}", spy.runner());

	CHECK(spy.calls == 0);
	CHECK(broken.reply.empty());
	CHECK(nameless.reply.empty());
}

OVERLAY_TEST(PrintableClipsAndHidesControlCharacters)
{
	CHECK(overlay::printable("Get\nStats\x1b[31m", 100) == "Get?Stats?[31m");
	CHECK(overlay::printable("GetStreamServiceSettings", 9) == "GetStream");
}

OVERLAY_TEST(UnknownRequestAnswersNineHundredForAnOlderPlugin)
{
	Spy spy;

	overlay::Handled handled = overlay::handle_frame("{\"id\":\"9\",\"type\":\"OverlayFuture\"}", spy.runner());

	CHECK(spy.calls == 0);
	CHECK(json::parse(handled.reply)["status"]["code"] == overlay::REFUSED_CODE);
}

OVERLAY_TEST(OwnRequestRunsItsOwnHandlerAndNeverObs)
{
	Spy spy;
	overlay::Handlers handlers = spy.runner();
	std::string asked;

	handlers.own = [&asked](const std::string &type, const std::string &) {
		asked = type;

		return ready_answer("{\"done\":true}");
	};

	overlay::Handled handled =
		overlay::handle_frame("{\"id\":\"5\",\"type\":\"OverlayMic\",\"data\":{}}", handlers);
	json reply = json::parse(handled.reply);

	CHECK(spy.calls == 0);
	CHECK(asked == "OverlayMic");
	CHECK(reply["status"]["code"] == overlay::SUCCESS_CODE);
	CHECK(reply["data"]["done"] == true);
}

OVERLAY_TEST(OwnRequestRefusedByItsLimitIsMarkedRefused)
{
	Spy spy;
	overlay::Handlers handlers = spy.runner();

	handlers.own = [](const std::string &, const std::string &) {
		overlay::Answer answer;

		answer.ready = true;
		answer.code = overlay::LIMIT_CODE;
		answer.comment = "no";

		return answer;
	};

	overlay::Handled handled = overlay::handle_frame("{\"id\":\"5\",\"type\":\"OverlayMic\"}", handlers);

	CHECK(handled.refused);
	CHECK(json::parse(handled.reply)["status"]["result"] == false);
}

OVERLAY_TEST(LimitRefusesBeforeObsIsAsked)
{
	Spy spy;
	overlay::ObsFacts facts;

	facts.within_program = [](const overlay::SceneRef &) {
		return false;
	};

	overlay::Limits limits(facts, overlay::app_origin("wss://app.overlay.uz/ws"));
	overlay::Handlers handlers = spy.runner();

	handlers.limits = &limits;

	overlay::Handled handled = overlay::handle_frame(
		"{\"id\":\"6\",\"type\":\"SetSceneItemEnabled\",\"data\":{\"sceneName\":\"Other\"}}", handlers);

	CHECK(spy.calls == 0);
	CHECK(handled.refused);
	CHECK(json::parse(handled.reply)["status"]["code"] == overlay::LIMIT_CODE);
}

OVERLAY_TEST(LimitCutsTheAnswerOnItsWayOut)
{
	Spy spy;
	overlay::ObsFacts facts;

	spy.answer = ready_answer(
		"{\"inputKind\":\"browser_source\",\"inputSettings\":{\"url\":\"https://x.example/t0ken\"}}");

	overlay::Limits limits(facts, overlay::app_origin("wss://app.overlay.uz/ws"));
	overlay::Handlers handlers = spy.runner();

	handlers.limits = &limits;

	overlay::Handled handled = overlay::handle_frame(
		"{\"id\":\"6\",\"type\":\"GetInputSettings\",\"data\":{\"inputName\":\"W\"}}", handlers);
	json reply = json::parse(handled.reply);

	CHECK(spy.calls == 1);
	CHECK(reply["data"]["inputSettings"]["url"].is_null());
	CHECK(handled.reply.find("t0ken") == std::string::npos);
}

OVERLAY_TEST(LimitRefusalOnTheWayOutCarriesNoData)
{
	Spy spy;
	overlay::ObsFacts facts;

	spy.answer =
		ready_answer("{\"inputKind\":\"wasapi_input_capture\",\"inputSettings\":{\"device_id\":\"secret\"}}");

	overlay::Limits limits(facts, overlay::app_origin("wss://app.overlay.uz/ws"));
	overlay::Handlers handlers = spy.runner();

	handlers.limits = &limits;

	overlay::Handled handled = overlay::handle_frame("{\"id\":\"6\",\"type\":\"GetInputSettings\"}", handlers);

	CHECK(json::parse(handled.reply)["status"]["code"] == overlay::LIMIT_CODE);
	CHECK(handled.reply.find("secret") == std::string::npos);
}

OVERLAY_TEST(LimitRefusesAnOwnRequestBeforeThePluginRunsIt)
{
	Spy spy;
	int shots = 0;
	overlay::ObsFacts facts;
	overlay::Limits limits(facts, overlay::app_origin("wss://app.overlay.uz/ws"));
	overlay::Handlers handlers = spy.runner();

	handlers.limits = &limits;
	handlers.own = [&shots](const std::string &, const std::string &) {
		shots++;

		return ready_answer("{}");
	};

	overlay::Handled last;

	for (int i = 0; i < 9; i++) {
		last = overlay::handle_frame(
			"{\"id\":\"7\",\"type\":\"OverlayCameraShot\",\"data\":{\"sourceUuid\":\"cam\"}}", handlers);
	}

	CHECK(shots == 8);
	CHECK(last.refused);
	CHECK(json::parse(last.reply)["status"]["code"] == overlay::LIMIT_CODE);
}

OVERLAY_TEST(FullQueueAnswersNotReady)
{
	json reply = json::parse(overlay::busy_frame("{\"id\":\"8\",\"type\":\"GetStats\"}"));

	CHECK(reply["id"] == "8");
	CHECK(reply["status"]["code"] == overlay::NOT_READY_CODE);
	CHECK(overlay::busy_frame("{\"type\":\"GetStats\"}").empty());
	CHECK(overlay::busy_frame("not json").empty());
}
