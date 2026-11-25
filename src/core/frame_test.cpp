/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "frame.hpp"

#include <nlohmann/json.hpp>

#include "testing.hpp"

namespace {

using nlohmann::json;

} // namespace

OVERLAY_TEST(EventFrameCarriesTypeAndData)
{
	std::string frame = overlay::event_frame("CurrentProgramSceneChanged", "{\"sceneName\":\"Игра\"}");

	json parsed = json::parse(frame);

	CHECK(parsed.size() == 2);
	CHECK(parsed["type"] == "CurrentProgramSceneChanged");
	CHECK(parsed["data"]["sceneName"] == "Игра");
}

OVERLAY_TEST(EventWithoutDataHasNullData)
{
	json empty = json::parse(overlay::event_frame("ExitStarted", ""));
	json null = json::parse(overlay::event_frame("ExitStarted", "null"));
	json broken = json::parse(overlay::event_frame("ExitStarted", "{oops"));

	CHECK(empty["data"].is_null());
	CHECK(null["data"].is_null());
	CHECK(broken["data"].is_null());
}

OVERLAY_TEST(ResponseFrameCarriesIdStatusAndData)
{
	overlay::Status status;
	status.result = true;
	status.code = overlay::SUCCESS_CODE;

	json parsed = json::parse(overlay::response_frame("9", status, "{\"obsVersion\":\"32.2.2\"}"));

	CHECK(parsed.size() == 3);
	CHECK(parsed["id"] == "9");
	CHECK(parsed["status"]["result"] == true);
	CHECK(parsed["status"]["code"] == overlay::SUCCESS_CODE);
	CHECK(parsed["status"]["comment"] == "");
	CHECK(parsed["data"]["obsVersion"] == "32.2.2");
}

OVERLAY_TEST(RequestFrameParsesIdTypeAndData)
{
	overlay::Parsed parsed = overlay::parse_request(
		"{\"id\":\"1\",\"type\":\"GetInputList\",\"data\":{\"inputKind\":\"wasapi_input_capture\"}}");

	CHECK(parsed.error.empty());
	CHECK(parsed.request.id == "1");
	CHECK(parsed.request.type == "GetInputList");
	CHECK(json::parse(parsed.request.data)["inputKind"] == "wasapi_input_capture");
}

OVERLAY_TEST(RequestWithNullDataHasEmptyData)
{
	overlay::Parsed parsed = overlay::parse_request("{\"id\":\"1\",\"type\":\"GetStats\",\"data\":null}");

	CHECK(parsed.error.empty());
	CHECK(parsed.request.data.empty());
}

OVERLAY_TEST(RequestWithNumericIdIsBad)
{
	overlay::Parsed parsed = overlay::parse_request("{\"id\":1,\"type\":\"GetStats\"}");

	CHECK(!parsed.error.empty());
	CHECK(parsed.request.id.empty());
}

OVERLAY_TEST(RequestThatIsNotAnObjectIsBad)
{
	CHECK(!overlay::parse_request("[]").error.empty());
	CHECK(!overlay::parse_request("").error.empty());
	CHECK(!overlay::parse_request("{\"id\":\"1\"").error.empty());
}

OVERLAY_TEST(JsonDepthCountsNesting)
{
	CHECK(overlay::json_depth("{}") == 1);
	CHECK(overlay::json_depth(R"({"a":[{"b":[]}]})") == 4);
	CHECK(overlay::json_depth("7") == 0);
}

OVERLAY_TEST(JsonDepthSkipsBracketsInsideStrings)
{
	CHECK(overlay::json_depth(R"({"a":"[[[{{{"})") == 1);
	CHECK(overlay::json_depth(R"({"a":"x\"[[[","b":[]})") == 2);
	CHECK(overlay::json_depth(R"({"a":"x\\","b":[[]]})") == 3);
}

OVERLAY_TEST(DeeplyNestedRequestIsRefusedBeforeItIsWalked)
{
	std::string deep = R"({"id":"1","type":"GetStats","data":{"x":)" + std::string(30000, '[') +
			   std::string(30000, ']') + "}}";

	overlay::Parsed parsed = overlay::parse_request(deep);

	CHECK(parsed.error == "frame nests too deep");
	CHECK(parsed.request.data.empty());
}
