/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "look_parts.hpp"

#include <chrono>
#include <string>

#include "limits.hpp"
#include "sha256.hpp"
#include "testing.hpp"

namespace {

using nlohmann::json;
using overlay::look::CameraWord;
using overlay::look::FlagClear;
using overlay::look::TransitionWord;

const char *const HASH = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";

overlay::AppOrigin origin()
{
	overlay::AppOrigin given;

	given.host = "app.overlay.uz";
	given.secure = true;

	return given;
}

std::string stinger_url(const std::string &hash)
{
	return "https://app.overlay.uz/looks/stingers/" + hash + ".webm";
}

json good_transition()
{
	return {
		{"url", stinger_url(HASH)},
		{"sha256", HASH},
		{"ms", 1750},
		{"cutMs", 750},
	};
}

json good_camera()
{
	return {
		{"sourceUuid", "cam-1"},
		{"effect", "grade"},
		{"params", {{"strength", 0.6}}},
	};
}

json look_data(const json &transition, const json &camera)
{
	return {
		{"transition", transition},
		{"camera", camera},
	};
}

/* refusal_of — слова отказа разбора для `transition` и `camera`. */
std::string refusal_of(const json &transition, const json &camera)
{
	return overlay::look::parse(look_data(transition, camera).dump(), origin()).refusal;
}

/* with — `good_transition` с одним полем другим. */
json with(const char *name, const json &value)
{
	json changed = good_transition();

	changed[name] = value;

	return changed;
}

json camera_with(const char *name, const json &value)
{
	json changed = good_camera();

	changed[name] = value;

	return changed;
}

overlay::look::CollectionOwn owning_camera()
{
	overlay::look::CollectionOwn own;

	own.camera_source = "cam-1";

	return own;
}

} // namespace

OVERLAY_TEST(AGoodLookIsReadWhole)
{
	overlay::look::Parsed parsed =
		overlay::look::parse(look_data(good_transition(), good_camera()).dump(), origin());

	CHECK(parsed.refusal.empty());
	CHECK(parsed.ask.transition.has_value());
	CHECK(parsed.ask.transition->sha256 == HASH);
	CHECK(parsed.ask.transition->ms == 1750);
	CHECK(parsed.ask.transition->cut_ms == 750);
	CHECK(parsed.ask.camera.has_value());
	CHECK(parsed.ask.camera->source_uuid == "cam-1");
	CHECK(parsed.ask.camera->effect == "grade");
	CHECK(parsed.ask.camera->strength == 0.6);
}

OVERLAY_TEST(NullsAskToRemoveBothParts)
{
	overlay::look::Parsed parsed = overlay::look::parse(R"({"transition":null,"camera":null})", origin());

	CHECK(parsed.refusal.empty());
	CHECK(!parsed.ask.transition.has_value());
	CHECK(!parsed.ask.camera.has_value());
}

OVERLAY_TEST(AMissingFieldIsRefusedNotTakenForNull)
{
	CHECK(!overlay::look::parse(R"({"transition":null})", origin()).refusal.empty());
	CHECK(!overlay::look::parse(R"({"camera":null})", origin()).refusal.empty());
	CHECK(!overlay::look::parse("[]", origin()).refusal.empty());
}

OVERLAY_TEST(AForeignHostIsRefused)
{
	std::string foreign = "https://evil.example/looks/stingers/" + std::string(HASH) + ".webm";
	std::string tricked = "https://app.overlay.uz@evil.example/looks/stingers/" + std::string(HASH) + ".webm";
	std::string plain = "http://app.overlay.uz/looks/stingers/" + std::string(HASH) + ".webm";

	CHECK(!refusal_of(with("url", foreign), nullptr).empty());
	CHECK(!refusal_of(with("url", tricked), nullptr).empty());
	CHECK(!refusal_of(with("url", plain), nullptr).empty());
}

OVERLAY_TEST(AForeignPathIsRefused)
{
	std::string other_folder = "https://app.overlay.uz/widgets/" + std::string(HASH) + ".webm";
	std::string with_query = stinger_url(HASH) + "?x=1";
	std::string with_anchor = stinger_url(HASH) + "#a";
	std::string climbing = "https://app.overlay.uz/looks/stingers/../" + std::string(HASH) + ".webm";

	CHECK(!refusal_of(with("url", other_folder), nullptr).empty());
	CHECK(!refusal_of(with("url", with_query), nullptr).empty());
	CHECK(!refusal_of(with("url", with_anchor), nullptr).empty());
	CHECK(!refusal_of(with("url", climbing), nullptr).empty());
}

OVERLAY_TEST(AFileNameOtherThanTheHashIsRefused)
{
	std::string other = "1123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";

	CHECK(!refusal_of(with("url", stinger_url(other)), nullptr).empty());
}

OVERLAY_TEST(ABadHashIsRefused)
{
	std::string upper = "0123456789ABCDEF0123456789ABCDEF0123456789ABCDEF0123456789ABCDEF";
	std::string short_hash = "0123456789abcdef";
	json upper_given = good_transition();

	upper_given["sha256"] = upper;
	upper_given["url"] = stinger_url(upper);

	CHECK(!refusal_of(upper_given, nullptr).empty());
	CHECK(!refusal_of(with("sha256", short_hash), nullptr).empty());
	CHECK(!refusal_of(with("sha256", 5), nullptr).empty());
}

OVERLAY_TEST(MsOutOfRangeIsRefused)
{
	CHECK(!refusal_of(with("ms", 2001), nullptr).empty());
	CHECK(!refusal_of(with("ms", 0), nullptr).empty());
	CHECK(!refusal_of(with("ms", 1750.5), nullptr).empty());
	CHECK(!refusal_of(with("ms", "1750"), nullptr).empty());
	CHECK(refusal_of(with("ms", 2000), nullptr).empty());
}

OVERLAY_TEST(CutMsOutsideItsWindowIsRefused)
{
	CHECK(!refusal_of(with("cutMs", 99), nullptr).empty());
	CHECK(!refusal_of(with("cutMs", 1751), nullptr).empty());
	CHECK(refusal_of(with("cutMs", 100), nullptr).empty());
	CHECK(refusal_of(with("cutMs", 1750), nullptr).empty());
}

OVERLAY_TEST(AnUnknownEffectIsRefused)
{
	CHECK(!refusal_of(nullptr, camera_with("effect", "blur")).empty());
	CHECK(!refusal_of(nullptr, camera_with("effect", "Grade")).empty());
}

OVERLAY_TEST(AnUnknownParamIsRefused)
{
	json extra = {
		{"strength", 0.5},
		{"speed", 1},
	};

	CHECK(!refusal_of(nullptr, camera_with("params", extra)).empty());
	CHECK(!refusal_of(nullptr, camera_with("params", json::object())).empty());
	CHECK(!refusal_of(nullptr, camera_with("params", nullptr)).empty());
}

OVERLAY_TEST(AStrengthOutOfRangeIsRefused)
{
	CHECK(!refusal_of(nullptr, camera_with("params", {{"strength", 1.01}})).empty());
	CHECK(!refusal_of(nullptr, camera_with("params", {{"strength", -0.1}})).empty());
	CHECK(!refusal_of(nullptr, camera_with("params", {{"strength", true}})).empty());
	CHECK(refusal_of(nullptr, camera_with("params", {{"strength", 0}})).empty());
	CHECK(refusal_of(nullptr, camera_with("params", {{"strength", 1}})).empty());
}

OVERLAY_TEST(AnEmptySourceIsRefused)
{
	CHECK(!refusal_of(nullptr, camera_with("sourceUuid", "")).empty());
	CHECK(!refusal_of(nullptr, camera_with("sourceUuid", std::string(65, 'a'))).empty());
}

OVERLAY_TEST(EveryEffectOfTheHelloIsAccepted)
{
	for (const std::string &name : overlay::look::effect_names()) {
		CHECK(refusal_of(nullptr, camera_with("effect", name)).empty());
	}

	CHECK(overlay::look::effect_names().size() == 4);
}

OVERLAY_TEST(AFileWithAnotherHashIsRefused)
{
	std::string bytes = "stinger";

	CHECK(overlay::look::file_refusal(bytes, overlay::sha256_hex(bytes)).empty());
	CHECK(!overlay::look::file_refusal(bytes, overlay::sha256_hex("other")).empty());
}

OVERLAY_TEST(AFileOverEightMebibytesIsRefused)
{
	std::string limit(overlay::look::FILE_LIMIT, 'a');
	std::string over(overlay::look::FILE_LIMIT + 1, 'a');

	CHECK(overlay::look::file_refusal(limit, overlay::sha256_hex(limit)).empty());
	CHECK(!overlay::look::file_refusal(over, overlay::sha256_hex(over)).empty());
}

OVERLAY_TEST(AClosedFlagRefusesEveryLook)
{
	int applied = 0;
	overlay::look::LookHandlers handlers;

	handlers.open = [] {
		return false;
	};
	handlers.apply = [&applied](const overlay::look::Ask &) {
		applied++;

		return overlay::Answer();
	};

	overlay::Answer answer =
		overlay::look::handle_request({R"({"transition":null,"camera":null})", origin()}, handlers);

	CHECK(answer.code == overlay::LIMIT_CODE);
	CHECK(answer.comment == overlay::look::FLAG_OFF);
	CHECK(applied == 0);
}

OVERLAY_TEST(AnOpenFlagAppliesACheckedLook)
{
	int applied = 0;
	overlay::look::LookHandlers handlers;

	handlers.open = [] {
		return true;
	};
	handlers.apply = [&applied](const overlay::look::Ask &) {
		applied++;

		overlay::Answer answer;

		answer.ready = true;
		answer.code = overlay::SUCCESS_CODE;

		return answer;
	};

	overlay::Answer good =
		overlay::look::handle_request({look_data(good_transition(), nullptr).dump(), origin()}, handlers);
	overlay::Answer bad =
		overlay::look::handle_request({look_data(with("ms", 5000), nullptr).dump(), origin()}, handlers);

	CHECK(good.code == overlay::SUCCESS_CODE);
	CHECK(bad.code == overlay::LIMIT_CODE);
	CHECK(applied == 1);
}

OVERLAY_TEST(MoreThanSixLooksAMinuteAreRefused)
{
	overlay::Limits limits(overlay::ObsFacts(), origin());
	overlay::Request request;
	overlay::Clock::time_point start = overlay::Clock::now();

	request.type = overlay::look::REQUEST;
	request.data = R"({"transition":null,"camera":null})";

	for (int i = 0; i < 6; i++) {
		CHECK(limits.before(request, start + std::chrono::seconds(i)).empty());
	}

	CHECK(limits.before(request, start + std::chrono::seconds(30)) == "more than 6 OverlayLook a minute");
	CHECK(limits.before(request, start + std::chrono::seconds(61)).empty());
}

OVERLAY_TEST(TheAnswerSpeaksTheWireWords)
{
	json both = json::parse(overlay::look::answer_data(TransitionWord::Set, CameraWord::Set));
	json other = json::parse(overlay::look::answer_data(TransitionWord::Manual, CameraWord::Missing));
	json last = json::parse(overlay::look::answer_data(TransitionWord::Busy, CameraWord::Cleared));
	json failed = json::parse(overlay::look::answer_data(TransitionWord::Set, CameraWord::Failed));

	CHECK(both == json::parse(R"({"transition":"set","camera":"set"})"));
	CHECK(other == json::parse(R"({"transition":"manual","camera":"missing"})"));
	CHECK(last == json::parse(R"({"transition":"busy","camera":"cleared"})"));
	CHECK(failed["camera"] == "failed");
	CHECK(json::parse(overlay::look::answer_data(TransitionWord::Cleared, CameraWord::Cleared))["transition"] ==
	      "cleared");
}

OVERLAY_TEST(TheOwnRecordSurvivesTheConfigFileByCollection)
{
	overlay::look::CollectionOwn first;
	overlay::look::CollectionOwn second;
	overlay::look::OwnTransition held;

	held.uuid = "ours-1";
	held.previous_uuid = "fade-1";
	held.previous_name = "Fade";
	held.before.path = "C:/old.webm";
	held.before.point_type = 1;
	held.before.point = 30;
	first.transition = held;
	first.camera_source = "cam-1";
	second.camera_source = "cam-9";

	overlay::look::Own own = overlay::look::with_own(overlay::look::Own(), "Main", first);

	own = overlay::look::with_own(own, "Travel", second);

	overlay::look::Own read = overlay::look::read_own(json::parse(overlay::look::own_json(own).dump()));
	overlay::look::CollectionOwn main = overlay::look::own_in(read, "Main");

	CHECK(main.transition.has_value());
	CHECK(main.transition->uuid == "ours-1");
	CHECK(main.transition->previous_uuid == "fade-1");
	CHECK(main.transition->previous_name == "Fade");
	CHECK(main.transition->before == held.before);
	CHECK(main.camera_source == "cam-1");
	CHECK(overlay::look::own_in(read, "Travel").camera_source == "cam-9");
	CHECK(!overlay::look::own_in(read, "Travel").transition.has_value());
}

OVERLAY_TEST(AnEmptyCollectionRecordLeavesTheFile)
{
	overlay::look::Own own = overlay::look::with_own(overlay::look::Own(), "Main", owning_camera());

	own = overlay::look::with_own(own, "Main", overlay::look::CollectionOwn());

	CHECK(own.collections.empty());
}

OVERLAY_TEST(AnEmptyOrCrookedRecordOwnsNothing)
{
	overlay::look::Own empty = overlay::look::read_own(overlay::look::own_json(overlay::look::Own()));
	overlay::look::Own crooked = overlay::look::read_own(json::array());
	overlay::look::Own older =
		overlay::look::read_own(json::parse(R"({"transition":null,"cameraSource":"cam-1"})"));

	CHECK(empty.collections.empty());
	CHECK(crooked.collections.empty());
	CHECK(older.collections.empty());
}

OVERLAY_TEST(AClosedFlagClearsOnlyOffAir)
{
	CHECK(overlay::look::flag_clear(false, false, owning_camera()) == FlagClear::Now);
	CHECK(overlay::look::flag_clear(false, true, owning_camera()) == FlagClear::AfterStream);
	CHECK(overlay::look::flag_clear(true, false, owning_camera()) == FlagClear::Nothing);
	CHECK(overlay::look::flag_clear(false, false, overlay::look::CollectionOwn()) == FlagClear::Nothing);
}

OVERLAY_TEST(TheHelloPartNamesVersionAndEffects)
{
	json part = overlay::look::hello_part();

	CHECK(part == json::parse(R"({"version":1,"effects":["grade","vhs","night","scan"]})"));
}
