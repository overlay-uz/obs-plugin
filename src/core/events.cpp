/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "events.hpp"

#include <iterator>

#include <nlohmann/json.hpp>

#include "clip_state.hpp"
#include "cover_state.hpp"
#include "frame.hpp"
#include "limits.hpp"
#include "local_targets.hpp"
#include "stream_target.hpp"
#include "vertical.hpp"

namespace overlay {

namespace {

using nlohmann::json;

const char *const TRANSFORM_EVENT = "SceneItemTransformChanged";
const Clock::duration TRANSFORM_PERIOD = std::chrono::milliseconds(100);
const Clock::duration MOVED_PERIOD = std::chrono::milliseconds(100); // сдвиг от libobs: 10 раз в секунду
const Clock::duration FORGET_AFTER = std::chrono::seconds(2);        // простой элемента — его строка уходит
const size_t ITEMS_LIMIT = 1024;

const char *const FORWARDED[] = {
	"CurrentProgramSceneChanged",
	"SceneNameChanged",
	"CurrentSceneCollectionChanging",
	"CurrentSceneCollectionChanged",
	"CurrentProfileChanged",
	"SceneItemCreated",
	"SceneItemRemoved",
	"SceneItemEnableStateChanged",
	"SceneItemListReindexed",
	TRANSFORM_EVENT,
	MOVED_EVENT,
	"InputCreated",
	"InputRemoved",
	"InputNameChanged",
	"InputSettingsChanged",
	"StreamStateChanged",
	stream::STATE_EVENT,
	vertical::STATE_EVENT,
	cover::STATE_EVENT,
	clip::STATE_EVENT,
};

/* period_of — как часто уходит событие одного элемента. */
Clock::duration period_of(const std::string &type)
{
	return type == MOVED_EVENT ? MOVED_PERIOD : TRANSFORM_PERIOD;
}

/* moved_data — у сдвига остаются только сцена и номер элемента: серверу больше не нужно. */
std::string moved_data(const std::string &data)
{
	json event = json::parse(data, nullptr, false, false);
	json kept = json::object();

	if (!event.is_object()) {
		return "";
	}

	auto scene = event.find("sceneName");
	auto item = event.find("sceneItemId");

	if (scene != event.end() && scene->is_string()) {
		kept["sceneName"] = *scene;
	}

	if (item != event.end() && item->is_number_integer()) {
		kept["sceneItemId"] = *item;
	}

	return kept.dump(-1, ' ', false, json::error_handler_t::replace);
}

/* item_key — чей это элемент: событие, сцена и номер, номер уникален только в сцене. */
std::string item_key(const std::string &type, const json &data)
{
	std::string scene = json_text(data, "sceneUuid");
	auto item = data.find("sceneItemId");

	if (scene.empty()) {
		scene = json_text(data, "sceneName");
	}

	return type + "/" + scene + "/" + (item != data.end() ? item->dump() : "");
}

/* is_own_event — своё событие плагина: его данные плагин собирает сам, и кривые не уходят вовсе. */
bool is_own_event(const std::string &type)
{
	return type == stream::STATE_EVENT || type == vertical::STATE_EVENT || type == cover::STATE_EVENT ||
	       type == clip::STATE_EVENT;
}

/* own_event_data — данные своего события только из его полей; кривые — пусто. */
std::string own_event_data(const std::string &type, const std::string &data)
{
	if (type == vertical::STATE_EVENT) {
		return vertical::clean_state(data);
	}

	if (type == cover::STATE_EVENT) {
		return cover::clean_state(data);
	}

	if (type == clip::STATE_EVENT) {
		return clip::clean_state(data);
	}

	return local::clean_state(data);
}

} // namespace

bool is_forwarded(const std::string &type)
{
	for (const char *forwarded : FORWARDED) {
		if (type == forwarded) {
			return true;
		}
	}

	return false;
}

std::string clean_event_data(const std::string &type, const std::string &data, const AppOrigin &origin)
{
	if (type == MOVED_EVENT) {
		return moved_data(data);
	}

	if (is_own_event(type)) {
		return own_event_data(type, data);
	}

	if (type != "InputCreated" && type != "InputSettingsChanged") {
		return data;
	}

	json event = json::parse(data, nullptr, false, false);

	if (!event.is_object()) {
		return "";
	}

	auto settings = event.find("inputSettings");
	json cut = json::parse(browser_settings_cut(settings != event.end() ? settings->dump() : "{}", origin));
	std::string kind = json_text(event, "inputKind");
	bool browser_or_unknown = kind.empty() || kind == "browser_source";
	json kept = json::object();

	if (browser_or_unknown && !cut["url"].is_null()) {
		kept["url"] = cut["url"];
	}

	event.erase("defaultInputSettings");
	event["inputSettings"] = kept;

	return event.dump(-1, ' ', false, json::error_handler_t::replace);
}

EventFilter::EventFilter(AppOrigin given_origin) : origin(std::move(given_origin)) {}

std::vector<std::string> EventFilter::take(const std::string &type, const std::string &data, Clock::time_point now)
{
	std::vector<std::string> frames;

	if (!is_forwarded(type)) {
		return frames;
	}

	if (type == TRANSFORM_EVENT || type == MOVED_EVENT) {
		return take_held(type, clean_event_data(type, data, origin), now);
	}

	std::string cleaned = clean_event_data(type, data, origin);

	release_all(frames);

	if (is_own_event(type) && cleaned.empty()) {
		return frames;
	}

	frames.push_back(event_frame(type, cleaned));

	return frames;
}

std::vector<std::string> EventFilter::due(Clock::time_point now)
{
	std::vector<std::string> frames;

	for (auto entry = items.begin(); entry != items.end();) {
		Item &item = entry->second;
		bool time_passed = now - item.last_sent >= item.period;

		if (time_passed && !item.waiting.empty()) {
			frames.push_back(std::move(item.waiting));
			item.waiting.clear();
			item.last_sent = now;
		}

		bool idle = item.waiting.empty() && now - item.last_sent >= FORGET_AFTER;

		entry = idle ? items.erase(entry) : std::next(entry);
	}

	return frames;
}

std::vector<std::string> EventFilter::take_held(const std::string &type, const std::string &data, Clock::time_point now)
{
	std::vector<std::string> frames;
	std::string frame = event_frame(type, data);
	json event = json::parse(data, nullptr, false, false);

	if (!event.is_object()) {
		frames.push_back(std::move(frame));

		return frames;
	}

	std::string key = item_key(type, event);
	auto known = items.find(key);

	if (known != items.end() && now - known->second.last_sent < known->second.period) {
		known->second.waiting = std::move(frame);

		return frames;
	}

	if (known == items.end() && items.size() >= ITEMS_LIMIT) {
		release_all(frames);
	}

	Item &item = items[key];

	item.last_sent = now;
	item.period = period_of(type);
	item.waiting.clear();
	frames.push_back(std::move(frame));

	return frames;
}

void EventFilter::release_all(std::vector<std::string> &frames)
{
	for (auto &entry : items) {
		if (!entry.second.waiting.empty()) {
			frames.push_back(std::move(entry.second.waiting));
		}
	}

	items.clear();
}

} // namespace overlay
