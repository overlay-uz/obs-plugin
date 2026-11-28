/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "limits.hpp"

#include <nlohmann/json.hpp>

namespace overlay {

namespace {

using nlohmann::json;

const char *const BROWSER_KIND = "browser_source";
const char *const REFRESH_BUTTON = "refreshnocache";
const size_t TOGGLES_PER_MINUTE = 30;
const Clock::duration TOGGLE_WINDOW = std::chrono::minutes(1);
const size_t SHOTS_PER_SECOND = 8; // сервер спрашивает 4 раза в секунду (`SignalPoll`)
const Clock::duration SHOT_WINDOW = std::chrono::seconds(1);

/* PerMinute — свой запрос и сколько его можно за минуту. */
struct PerMinute {
	const char *type;
	size_t limit;
};

const PerMinute PER_MINUTE[] = {
	{"OverlaySetupScene", 6},         // каждое нажатие «Поставить в OBS» — два источника
	{"OverlayMultistreamConfirm", 3}, // каждое — окно в OBS стримера
	{"OverlayMultistreamStart", 30},  // сервер шлёт его на старт эфира и после hello
	{"OverlayMultistreamStop", 30},   // цель выключили в панели
	{"OverlayMultistreamForget", 10}, // цель удалена или сменила ключ
	{"OverlayVerticalSetup", 6},      // каждое нажатие «Поставить вертикаль»
	{"OverlayVerticalDualFormat", 6}, // каждое нажатие «Двойной формат»
};

/* Window — окно счёта: отметки, предел и длина окна. */
struct Window {
	std::deque<Clock::time_point> &marks;
	size_t limit;
	Clock::duration span;
};

/* take_mark — отметить действие, если в окне есть место; ложь — места нет, отметки нет. */
bool take_mark(const Window &window, Clock::time_point now)
{
	while (!window.marks.empty() && now - window.marks.front() >= window.span) {
		window.marks.pop_front();
	}

	if (window.marks.size() >= window.limit) {
		return false;
	}

	window.marks.push_back(now);

	return true;
}

json parsed_object(const std::string &text)
{
	json value = json::parse(text, nullptr, false, false);

	return value.is_object() ? value : json::object();
}

/*
 * names_twice — запрос называет сцену, вход или источник и именем, и uuid.
 *
 * Заметки:
 * - obs-websocket берёт имя, если оно есть (`Request::ValidateSource`), а `facts.cpp` ищет по uuid:
 *   с двумя полями лимит проверил бы один источник, а obs-websocket тронул бы другой.
 */
bool names_twice(const std::string &text)
{
	json data = parsed_object(text);
	const char *const pairs[][2] = {
		{"sceneName", "sceneUuid"},
		{"inputName", "inputUuid"},
		{"sourceName", "sourceUuid"},
	};

	for (const auto &pair : pairs) {
		bool has_name = data.contains(pair[0]) && !data[pair[0]].is_null();
		bool has_uuid = data.contains(pair[1]) && !data[pair[1]].is_null();

		if (has_name && has_uuid) {
			return true;
		}
	}

	return false;
}

SceneRef ref_of(const json &data, const char *name_key, const char *uuid_key)
{
	SceneRef ref;

	ref.name = json_text(data, name_key);
	ref.uuid = json_text(data, uuid_key);

	return ref;
}

} // namespace

std::string browser_settings_cut(const std::string &settings, const AppOrigin &origin)
{
	json given = parsed_object(settings);
	json cut = {{"url", nullptr}};
	auto local_field = given.find("is_local_file");
	bool local_file = local_field != given.end() && local_field->is_boolean() && local_field->get<bool>();
	std::string url = json_text(given, "url");

	if (local_file || !is_ours(url, origin)) {
		return cut.dump();
	}

	cut["url"] = url;

	for (const char *flag : {"shutdown", "restart_when_active"}) {
		auto field = given.find(flag);

		if (field != given.end() && field->is_boolean()) {
			cut[flag] = *field;
		}
	}

	return cut.dump();
}

Limits::Limits(ObsFacts given_facts, AppOrigin given_origin)
	: facts(std::move(given_facts)),
	  origin(std::move(given_origin))
{
}

std::string Limits::before(const Request &request, Clock::time_point now)
{
	if (names_twice(request.data)) {
		return "name the scene, input or source by its name or by its uuid, not both";
	}

	if (request.type == "SetSceneItemEnabled") {
		return check_toggle(request.data, now);
	}

	if (request.type == "PressInputPropertiesButton") {
		return check_press(request.data);
	}

	if (request.type == "OverlayCameraShot" && !take_mark({shots, SHOTS_PER_SECOND, SHOT_WINDOW}, now)) {
		return "more than 8 OverlayCameraShot a second";
	}

	return check_per_minute(request.type, now);
}

Cut Limits::after(const std::string &type, const std::string &data) const
{
	Cut cut;

	if (type != "GetInputSettings") {
		cut.data = data;

		return cut;
	}

	json answer = parsed_object(data);

	if (json_text(answer, "inputKind") != BROWSER_KIND) {
		cut.refusal = "only a browser source answers GetInputSettings";

		return cut;
	}

	auto settings = answer.find("inputSettings");
	std::string given = settings != answer.end() ? settings->dump() : "{}";
	json shown = {
		{"inputKind", BROWSER_KIND},
		{"inputSettings", json::parse(browser_settings_cut(given, origin))},
	};

	cut.data = shown.dump();

	return cut;
}

/*
 * check_toggle — `SetSceneItemEnabled`: только сцена программы или вложенная в неё, 30 в минуту.
 *
 * Заметки:
 * - Отказ не тратит счёт: счётчик стережёт действия, а не вопросы.
 */
std::string Limits::check_toggle(const std::string &data, Clock::time_point now)
{
	json request = parsed_object(data);
	SceneRef scene = ref_of(request, "sceneName", "sceneUuid");
	bool named = !scene.name.empty() || !scene.uuid.empty();

	if (!named || !facts.within_program(scene)) {
		return "the scene is not the program scene or nested in it";
	}

	if (!take_mark({toggles, TOGGLES_PER_MINUTE, TOGGLE_WINDOW}, now)) {
		return "more than 30 SetSceneItemEnabled a minute";
	}

	return "";
}

/* check_per_minute — свой запрос с пределом в минуту: сверх — слова отказа. */
std::string Limits::check_per_minute(const std::string &type, Clock::time_point now)
{
	for (const PerMinute &row : PER_MINUTE) {
		if (type == row.type && !take_mark({per_minute[type], row.limit, TOGGLE_WINDOW}, now)) {
			return "more than " + std::to_string(row.limit) + " " + type + " a minute";
		}
	}

	return "";
}

std::string Limits::check_press(const std::string &data) const
{
	json request = parsed_object(data);

	if (json_text(request, "propertyName") != REFRESH_BUTTON) {
		return "only the refresh button can be pressed";
	}

	InputFacts input = facts.input(ref_of(request, "inputName", "inputUuid"));

	if (!input.found || input.kind != BROWSER_KIND || !is_ours(input.url, origin)) {
		return "only a browser source of our pages can be refreshed";
	}

	return "";
}

} // namespace overlay
