/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "clip_state.hpp"

#include <algorithm>
#include <initializer_list>

#include <nlohmann/json.hpp>

#include "clip_requests.hpp"
#include "frame.hpp"

namespace overlay::clip {

namespace {

using nlohmann::json;
using Words = std::initializer_list<const char *>;

const Words BUFFER_WORDS = {"off", "waiting", "running", "failed"};
const Words BUFFER_REASONS = {"output", "encoder", "start", "stopped"};
const Words RAW_WORDS = {"writing", "ready", "failed"};
const Words CLIP_WORDS = {"cutting", "ready", "failed", "gone"};
const Words CLIP_REASONS = {"read", "format", "write", "space", "empty", "stopped"};

json reason_json(const std::string &reason)
{
	return reason.empty() ? json() : json(reason);
}

bool is_word(const json &given, const char *name, const Words &words)
{
	std::string text = json_text(given, name);

	return std::any_of(words.begin(), words.end(), [&text](const char *word) { return text == word; });
}

/* is_reason — слово причины или null; нет поля — нет. */
bool is_reason(const json &given, const Words &words)
{
	auto field = given.find("reason");

	return field != given.end() && (field->is_null() || is_word(given, "reason", words));
}

bool is_count(const json &given, const char *name)
{
	auto field = given.find(name);

	return field != given.end() && field->is_number_integer() &&
	       (field->is_number_unsigned() || field->get<long long>() >= 0);
}

/* clean_raw — сырой только из полей контракта; кривой — null. */
json clean_raw(const json &given)
{
	bool good = given.is_object() && is_id(json_text(given, "id")) && is_word(given, "state", RAW_WORDS) &&
		    is_count(given, "ago") && is_count(given, "ms") && is_count(given, "bytes");

	if (!good) {
		return nullptr;
	}

	return {
		{"id", given["id"]}, {"state", given["state"]}, {"ago", given["ago"]},
		{"ms", given["ms"]}, {"bytes", given["bytes"]},
	};
}

/* clean_clip — клип только из полей контракта; кривой — null. */
json clean_clip(const json &given)
{
	bool good = given.is_object() && is_id(json_text(given, "id")) && is_word(given, "state", CLIP_WORDS) &&
		    is_reason(given, CLIP_REASONS) && is_count(given, "ms") && is_count(given, "bytes");

	if (!good) {
		return nullptr;
	}

	return {
		{"id", given["id"]}, {"state", given["state"]}, {"reason", given["reason"]},
		{"ms", given["ms"]}, {"bytes", given["bytes"]},
	};
}

/* clean_list — список, где каждый прошёл `clean`; хоть один кривой — null. */
json clean_list(const json &given, const char *name, json (*clean)(const json &item))
{
	auto list = given.find(name);
	json kept = json::array();

	if (list == given.end() || !list->is_array()) {
		return nullptr;
	}

	for (const json &item : *list) {
		kept.push_back(clean(item));

		if (kept.back().is_null()) {
			return nullptr;
		}
	}

	return kept;
}

} // namespace

std::string state_data(const State &state)
{
	json raws = json::array();
	json clips = json::array();

	for (const RawItem &raw : state.raws) {
		raws.push_back({
			{"id", raw.id},
			{"state", raw.state},
			{"ago", raw.ago},
			{"ms", raw.ms},
			{"bytes", raw.bytes},
		});
	}

	for (const ClipItem &clip : state.clips) {
		clips.push_back({
			{"id", clip.id},
			{"state", clip.state},
			{"reason", reason_json(clip.reason)},
			{"ms", clip.ms},
			{"bytes", clip.bytes},
		});
	}

	json data = {
		{"buffer", state.buffer},
		{"reason", reason_json(state.reason)},
		{"raws", raws},
		{"clips", clips},
	};

	return data.dump();
}

std::string clean_state(const std::string &data)
{
	json given = parsed_object(data);

	if (!is_word(given, "buffer", BUFFER_WORDS) || !is_reason(given, BUFFER_REASONS)) {
		return "";
	}

	json raws = clean_list(given, "raws", clean_raw);
	json clips = clean_list(given, "clips", clean_clip);

	if (raws.is_null() || clips.is_null()) {
		return "";
	}

	json kept = {
		{"buffer", given["buffer"]},
		{"reason", given["reason"]},
		{"raws", raws},
		{"clips", clips},
	};

	return kept.dump();
}

std::optional<Clock::duration> Pace::ask(Clock::time_point now)
{
	if (waiting) {
		return std::nullopt;
	}

	if (!last.has_value() || now - *last >= STATE_PERIOD) {
		last = now;

		return Clock::duration::zero();
	}

	waiting = true;

	return *last + STATE_PERIOD - now;
}

void Pace::due(Clock::time_point now)
{
	waiting = false;
	last = now;
}

} // namespace overlay::clip
