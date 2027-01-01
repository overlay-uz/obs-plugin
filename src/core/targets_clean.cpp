/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "local_targets.hpp"

#include <algorithm>
#include <iterator>

#include "frame.hpp"

/*
 * Отчёт `OverlayMultistreamState` на пути к серверу: вторая преграда после `state_data`, остаются только свои поля
 * нужного вида.
 */
namespace overlay::local {

namespace {

using nlohmann::json;

const size_t LABEL_LIMIT = 253;
const int KBPS_LIMIT = 1000000;
const int LAST_CODE = -9; // OBS_OUTPUT_HDR_DISABLED: ниже у OBS кодов нет
const char *const WIRE_STATES[] = {"off", "waiting", "starting", "live", "reconnecting", "failed"};

/* is_label — подпись на проводе: «YouTube» или хост `[a-z0-9.-]`, и ничего больше. */
bool is_label(const std::string &label)
{
	if (label == "YouTube" || label == "Twitch") {
		return true;
	}

	if (label.find('.') == std::string::npos) {
		return false;
	}

	bool host = std::all_of(label.begin(), label.end(), [](char symbol) {
		return (symbol >= 'a' && symbol <= 'z') || (symbol >= '0' && symbol <= '9') || symbol == '.' ||
		       symbol == '-';
	});

	return !label.empty() && label.size() <= LABEL_LIMIT && host;
}

/* is_target_id — id цели из окна: `t` и цифры. */
bool is_target_id(const std::string &id)
{
	bool digits = id.size() > 1 &&
		      std::all_of(id.begin() + 1, id.end(), [](char symbol) { return symbol >= '0' && symbol <= '9'; });

	return id.size() <= stream::ID_LIMIT && !id.empty() && id[0] == 't' && digits;
}

/* is_code_word — слово кода, какое плагин называет сам: `code_word` одного из кодов `OBS_OUTPUT_*`. */
bool is_code_word(const std::string &word)
{
	bool known = false;

	for (int coded = LAST_CODE; coded < 0; coded++) {
		known = known || word == code_word(coded);
	}

	return known;
}

bool is_wire_state(const std::string &word)
{
	return std::find(std::begin(WIRE_STATES), std::end(WIRE_STATES), word) != std::end(WIRE_STATES);
}

/* keep_picture — своя картинка строки: `own` или `fallback` у YouTube 16:9, причина — знакомым словом. */
void keep_picture(const json &given, json &kept)
{
	std::string picture = json_text(given, "picture");
	std::string code = json_text(given, "pictureCode");
	bool fits = json_text(given, "platform") == "youtube" && json_text(given, "canvas") == "main";
	bool known = code == "software" || code == "scaling" || code == "sessions" || code == "encoder" ||
		     code == "canvas";

	if (!fits || (picture != "own" && picture != "fallback")) {
		return;
	}

	kept["picture"] = picture;

	if (picture == "fallback" && known) {
		kept["pictureCode"] = code;
	}
}

/* clean_row — строка цели только из своих полей; кривая — null. */
json clean_row(const json &given)
{
	std::string platform = json_text(given, "platform");
	std::string canvas = json_text(given, "canvas");
	auto enabled = given.find("enabled");
	bool known = is_target_id(json_text(given, "id")) &&
		     (platform == "youtube" || platform == "twitch" || platform == "custom") &&
		     is_label(json_text(given, "label")) && (canvas == "main" || canvas == "vertical") &&
		     enabled != given.end() && enabled->is_boolean() && is_wire_state(json_text(given, "state"));

	if (!known) {
		return nullptr;
	}

	json kept = {
		{"id", given["id"]},         {"platform", given["platform"]}, {"label", given["label"]},
		{"canvas", given["canvas"]}, {"enabled", given["enabled"]},   {"state", given["state"]},
	};
	auto kbps = given.find("kbps");

	if (kbps != given.end() && kbps->is_number_integer() && kbps->get<long long>() >= 0 &&
	    kbps->get<long long>() <= KBPS_LIMIT) {
		kept["kbps"] = *kbps;
	}

	if (is_code_word(json_text(given, "code"))) {
		kept["code"] = given["code"];
	}

	keep_picture(given, kept);

	std::string ingest = json_text(given, "ingest");

	if (json_text(given, "platform") == "custom" && (ingest == "youtube" || ingest == "twitch")) {
		kept["ingest"] = ingest;
	}

	std::string hold = json_text(given, "hold");

	if (hold == "main" || hold == "unlinked" || hold == "tier") {
		kept["hold"] = hold;
	}

	return kept;
}

} // namespace

std::string clean_state(const std::string &data)
{
	json given = json::parse(data, nullptr, false, false);
	auto list = given.is_object() ? given.find("targets") : given.end();
	auto alone = given.is_object() ? given.find("youtubeVerticalAlone") : given.end();
	auto dual = given.is_object() ? given.find("dualFormat") : given.end();
	bool shaped = given.is_object() && list != given.end() && list->is_array() &&
		      list->size() <= stream::TARGETS_LIMIT && alone != given.end() && alone->is_boolean() &&
		      dual != given.end() && dual->is_object();
	auto dual_on = shaped ? dual->find("on") : given.end();
	std::string main = shaped ? json_text(given, "main") : "";
	bool main_known = main == "twitch" || main == "youtube" || main == "custom";
	auto wanted = shaped ? given.find("verticalWanted") : given.end();
	bool wanted_known = shaped && wanted != given.end() && wanted->is_boolean();

	if (!shaped || dual_on == dual->end() || !dual_on->is_boolean() || !main_known || !wanted_known) {
		return "";
	}

	json targets = json::array();

	for (const json &item : *list) {
		json kept = item.is_object() ? clean_row(item) : json();

		if (kept.is_null()) {
			return "";
		}

		targets.push_back(kept);
	}

	json kept = {
		{"targets", targets}, {"dualFormat", {{"on", *dual_on}}}, {"youtubeVerticalAlone", *alone},
		{"main", main},       {"verticalWanted", *wanted},
	};
	std::string canvas = json_text(given.value("youtubeCanvas", json::object()), "state");

	if (canvas == "none" || canvas == "ready" || canvas == "partial") {
		kept["youtubeCanvas"] = {{"state", canvas}};
	}

	if (given.contains("air") && given["air"].is_boolean()) {
		kept["air"] = given["air"];
	}

	return kept.dump();
}

} // namespace overlay::local
