/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "local_targets.hpp"

#include <algorithm>
#include <cctype>

#include "frame.hpp"

namespace overlay::local {

namespace {

using nlohmann::json;

const size_t HINT_LENGTH = 4;
const size_t HINTED_KEY = 12; // ключ короче — без подсказки

/* Coded — код `OBS_OUTPUT_*` и его слово на проводе. */
struct Coded {
	int code;
	const char *word;
};

const Coded CODES[] = {
	{-1, "OBS_OUTPUT_BAD_PATH"}, {-2, "OBS_OUTPUT_CONNECT_FAILED"}, {-3, "OBS_OUTPUT_INVALID_STREAM"},
	{-4, "OBS_OUTPUT_ERROR"},    {-5, "OBS_OUTPUT_DISCONNECTED"},   {-6, "OBS_OUTPUT_UNSUPPORTED"},
	{-7, "OBS_OUTPUT_NO_SPACE"}, {-8, "OBS_OUTPUT_ENCODE_ERROR"},   {-9, "OBS_OUTPUT_HDR_DISABLED"},
};

stream::Platform platform_of(const std::string &word)
{
	if (word == "custom") {
		return stream::Platform::Custom;
	}

	return word == "twitch" ? stream::Platform::Twitch : stream::Platform::YouTube;
}

bool is_name(const std::string &name)
{
	bool printable = std::all_of(name.begin(), name.end(),
				     [](unsigned char symbol) { return symbol >= 0x20 && symbol != 0x7f; });

	return name.size() <= NAME_LIMIT && printable;
}

StoredTarget read_target(const json &item)
{
	StoredTarget target;

	target.id = json_text(item, "id");
	target.platform = platform_of(json_text(item, "platform"));
	target.name = json_text(item, "name");
	target.url = json_text(item, "url");

	if (target.platform == stream::Platform::Twitch && target.url.empty()) {
		target.url = stream::TWITCH_AUTO;
	}
	target.canvas = json_text(item, "canvas") == "vertical" ? stream::Canvas::Vertical : stream::Canvas::Main;
	target.enabled = !item.contains("enabled") || !item["enabled"].is_boolean() || item["enabled"].get<bool>();
	target.sealed_key = json_text(item, "key");
	target.hint = json_text(item, "hint");
	target.own_picture = item.contains("ownPicture") && item["ownPicture"].is_boolean() &&
			     item["ownPicture"].get<bool>() && fits_picture(target.platform, target.canvas);

	return target;
}

/* is_whole — цель из файла годится: id, адрес своей площадки, печать ключа и подпись. */
bool is_whole(const StoredTarget &target)
{
	bool url_fits = target.platform == stream::Platform::YouTube || stream::is_custom_url(target.url) ||
			(target.platform == stream::Platform::Twitch && stream::is_twitch_server(target.url));
	bool twitch_main = target.platform != stream::Platform::Twitch || target.canvas == stream::Canvas::Main;

	return stream::is_id(target.id) && url_fits && twitch_main && !target.sealed_key.empty() &&
	       is_name(target.name) && target.hint.size() <= HINT_LENGTH;
}

} // namespace

bool fits_picture(stream::Platform platform, stream::Canvas canvas)
{
	return platform == stream::Platform::YouTube && canvas == stream::Canvas::Main;
}

bool wants_picture(const StoredTarget &target)
{
	return target.own_picture && fits_picture(target.platform, target.canvas);
}

bool own_picture_wanted(const std::vector<StoredTarget> &targets)
{
	return std::any_of(targets.begin(), targets.end(),
			   [](const StoredTarget &target) { return target.enabled && wants_picture(target); });
}

bool canvas_wanted(const std::vector<StoredTarget> &targets, bool dual_format)
{
	bool vertical = std::any_of(targets.begin(), targets.end(), [](const StoredTarget &target) {
		return target.enabled && target.canvas == stream::Canvas::Vertical;
	});

	return vertical || dual_format;
}

std::string check_form(const TargetForm &form, const StoredTarget *before)
{
	bool same_place = before != nullptr && before->platform == form.platform &&
			  (form.platform == stream::Platform::YouTube || before->url == form.url);

	if (!is_name(form.name)) {
		return "Targets.BadName";
	}

	if (form.platform == stream::Platform::Custom && !stream::is_custom_url(form.url)) {
		return "Targets.BadUrl";
	}

	bool keep_key = same_place && form.key.empty();

	if (form.platform == stream::Platform::Twitch && !stream::is_twitch_server(form.url)) {
		return "Targets.BadServer";
	}

	if (form.platform == stream::Platform::Twitch && form.canvas == stream::Canvas::Vertical) {
		return "Targets.TwitchVertical";
	}

	if (form.platform == stream::Platform::Twitch && !keep_key && !stream::is_twitch_key(form.key)) {
		return "Targets.BadTwitchKey";
	}

	return keep_key || stream::is_key(form.key) ? "" : "Targets.BadKey";
}

std::string stored_url(const TargetForm &form)
{
	return form.platform == stream::Platform::YouTube ? "" : form.url;
}

std::string hint_of(const std::string &key)
{
	return key.size() < HINTED_KEY ? "" : stream::key_hint(key);
}

std::string new_id(const std::vector<StoredTarget> &targets)
{
	for (size_t number = 1;; number++) {
		std::string id = "t" + std::to_string(number);
		bool taken = std::any_of(targets.begin(), targets.end(),
					 [&id](const StoredTarget &target) { return target.id == id; });

		if (!taken) {
			return id;
		}
	}
}

std::vector<StoredTarget> read_targets(const json &file)
{
	std::vector<StoredTarget> targets;
	auto list = file.is_object() ? file.find("targets") : file.end();

	if (!file.is_object() || list == file.end() || !list->is_array()) {
		return targets;
	}

	for (const json &item : *list) {
		StoredTarget target = item.is_object() ? read_target(item) : StoredTarget();
		bool repeated = std::any_of(targets.begin(), targets.end(),
					    [&target](const StoredTarget &known) { return known.id == target.id; });

		if (item.is_object() && is_whole(target) && !repeated && targets.size() < stream::TARGETS_LIMIT) {
			targets.push_back(target);
		}
	}

	return targets;
}

json targets_json(const std::vector<StoredTarget> &targets)
{
	json list = json::array();

	for (const StoredTarget &target : targets) {
		json item = {
			{"id", target.id},           {"platform", stream::platform_word(target.platform)},
			{"name", target.name},       {"canvas", stream::canvas_word(target.canvas)},
			{"enabled", target.enabled}, {"key", target.sealed_key},
			{"hint", target.hint},       {"ownPicture", wants_picture(target)},
		};

		if (target.platform != stream::Platform::YouTube) {
			item["url"] = target.url;
		}

		list.push_back(item);
	}

	return list;
}

stream::Target target_of(const StoredTarget &stored, const std::string &key)
{
	stream::Target target;

	target.id = stored.id;
	target.platform = stored.platform;
	target.url = stored.platform == stream::Platform::YouTube ? stream::YOUTUBE_URL : stored.url;
	target.key = key;
	target.canvas = stored.canvas;
	target.own_picture = wants_picture(stored);

	return target;
}

bool youtube_vertical_alone(const std::vector<StoredTarget> &targets)
{
	bool vertical = false;
	bool horizontal = false;

	for (const StoredTarget &target : targets) {
		bool youtube = target.enabled && target.platform == stream::Platform::YouTube;

		vertical = vertical || (youtube && target.canvas == stream::Canvas::Vertical);
		horizontal = horizontal || (youtube && target.canvas == stream::Canvas::Main);
	}

	return vertical && !horizontal;
}

std::vector<std::string> on_air_ids(const std::vector<StoredTarget> &targets)
{
	std::vector<std::string> ids;

	for (const StoredTarget &target : targets) {
		if (target.enabled) {
			ids.push_back(target.id);
		}
	}

	return ids;
}

bool edits_allowed(bool on_air)
{
	return !on_air;
}

bool held(const Live &live)
{
	return live.main_stream || live.unlinked || live.locked;
}

bool waits_for_pro(const Live &live)
{
	return live.locked && !live.running;
}

const char *wire_state(const StoredTarget &target, const Live &live)
{
	if (!target.enabled || live.main_stream || (held(live) && !live.running)) {
		return "off";
	}

	if (!live.running) {
		return live.code != 0 ? "failed" : "waiting";
	}

	switch (live.state) {
	case multistream::State::Starting:
		return "starting";
	case multistream::State::Live:
		return "live";
	case multistream::State::Reconnecting:
		return "reconnecting";
	case multistream::State::Failed:
		return "failed";
	case multistream::State::Stopped:
		break;
	}

	return "waiting";
}

const char *wire_hold(const StoredTarget &target, const Live &live)
{
	if (!target.enabled || std::string(wire_state(target, live)) != "off") {
		return "";
	}

	if (live.main_stream) {
		return "main";
	}

	return live.unlinked ? "unlinked" : live.locked ? "tier" : "";
}

const char *code_word(int code)
{
	for (const Coded &coded : CODES) {
		if (coded.code == code) {
			return coded.word;
		}
	}

	return "";
}

namespace {

/* put_picture — своя картинка цели на провод: только заказанная, причина — только у уступившей. */
void put_picture(const Live &live, json &item)
{
	std::string refusal = youtube::refusal_word(live.refusal);

	if (live.picture == youtube::Picture::None) {
		return;
	}

	item["picture"] = youtube::picture_word(live.picture);

	if (live.picture == youtube::Picture::Fallback && !refusal.empty()) {
		item["pictureCode"] = refusal;
	}
}

} // namespace

std::string state_data(const StateInput &input)
{
	json targets = json::array();
	std::vector<StoredTarget> stored;

	for (const Row &row : input.rows) {
		json item = {
			{"id", row.target.id},
			{"platform", stream::platform_word(row.target.platform)},
			{"label", stream::shown_name(target_of(row.target, ""))},
			{"canvas", stream::canvas_word(row.target.canvas)},
			{"enabled", row.target.enabled},
			{"state", wire_state(row.target, row.live)},
		};
		std::string code = code_word(row.live.code);
		std::string hold = wire_hold(row.target, row.live);
		stream::Platform counted = stream::counted_platform(row.target.platform, row.target.url);

		if (row.target.platform == stream::Platform::Custom && counted != stream::Platform::Custom) {
			item["ingest"] = stream::platform_word(counted);
		}

		if (row.live.kbps >= 0) {
			item["kbps"] = row.live.kbps;
		}

		if (!code.empty()) {
			item["code"] = code;
		}

		if (!hold.empty()) {
			item["hold"] = hold;
		}

		put_picture(row.live, item);
		targets.push_back(item);
		stored.push_back(row.target);
	}

	json data = {
		{"air", input.air},
		{"targets", targets},
		{"dualFormat", {{"on", input.dual_format}}},
		{"youtubeVerticalAlone", youtube_vertical_alone(stored)},
		{"main", main_word(input.main)},
		{"verticalWanted", input.vertical_wanted},
		{"youtubeCanvas", {{"state", youtube::canvas_word(input.youtube_canvas)}}},
	};

	return data.dump();
}

} // namespace overlay::local
