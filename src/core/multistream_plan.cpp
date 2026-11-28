/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "multistream_plan.hpp"

#include <algorithm>
#include <iterator>

#include <nlohmann/json.hpp>

#include "frame.hpp"
#include "stream_target.hpp"

namespace overlay::multistream {

namespace {

using nlohmann::json;

const char *const STATE_WORDS[] = {"starting", "live", "reconnecting", "stopped", "failed"};
const int KBPS_LIMIT = 1000000; // кбит/с, выше — не число выхода

json parsed_object(const std::string &data)
{
	json given = json::parse(data, nullptr, false, false);

	return given.is_object() ? given : json();
}

bool is_state_word(const std::string &word)
{
	return std::find(std::begin(STATE_WORDS), std::end(STATE_WORDS), word) != std::end(STATE_WORDS);
}

/* clean_entry — строка состояния только из своих полей; кривая — null. */
json clean_entry(const json &given)
{
	if (!given.is_object() || !stream::is_id(json_text(given, "id")) || !is_state_word(json_text(given, "state"))) {
		return nullptr;
	}

	json kept = {
		{"id", given["id"]},
		{"state", given["state"]},
	};
	auto code = given.find("code");
	auto kbps = given.find("kbps");

	if (code != given.end() && code->is_number_integer()) {
		kept["code"] = *code;
	}

	if (kbps != given.end() && kbps->is_number_integer() && kbps->get<long long>() >= 0 &&
	    kbps->get<long long>() <= KBPS_LIMIT) {
		kept["kbps"] = *kbps;
	}

	return kept;
}

} // namespace

const char *result_word(Result result)
{
	switch (result) {
	case Result::Started:
		return "started";
	case Result::Already:
		return "already";
	case Result::Unconfirmed:
		return "unconfirmed";
	case Result::Codec:
		return "codec";
	case Result::Canvas:
		return "canvas";
	case Result::Failed:
		break;
	}

	return "failed";
}

Result start_step(const StepFacts &facts)
{
	if (facts.running) {
		return Result::Already;
	}

	if (!facts.confirmed) {
		return Result::Unconfirmed;
	}

	if (!facts.canvas_ready) {
		return Result::Canvas;
	}

	if (!facts.codec_fits) {
		return Result::Codec;
	}

	return Result::Started;
}

Pick pick_encoder(const PickFacts &facts)
{
	Pick pick;

	for (size_t i = 0; i < facts.tracks.size(); i++) {
		if (facts.tracks[i] != nullptr && facts.tracks[i] == facts.canvas_video) {
			pick.kind = PickKind::Track;
			pick.index = i;

			return pick;
		}
	}

	if (facts.vertical) {
		pick.kind = facts.canvas_video != nullptr ? PickKind::Own : PickKind::None;

		return pick;
	}

	bool has_first = !facts.tracks.empty() && facts.tracks[0] != nullptr;

	pick.kind = has_first ? PickKind::Track : PickKind::None;

	return pick;
}

int own_bitrate(int main_kbps)
{
	return main_kbps > 0 ? std::min(main_kbps, OWN_BITRATE_CAP) : OWN_BITRATE_CAP;
}

State next_state(Signal signal, int code)
{
	switch (signal) {
	case Signal::Start:
	case Signal::ReconnectSuccess:
		return State::Live;
	case Signal::Reconnect:
		return State::Reconnecting;
	case Signal::Stop:
		break;
	}

	return code == 0 ? State::Stopped : State::Failed;
}

const char *state_word(State state)
{
	return STATE_WORDS[static_cast<int>(state)];
}

bool air_open_after(AirEvent event)
{
	return event == AirEvent::Started;
}

bool stops_targets(AirEvent event)
{
	return event == AirEvent::Stopping || event == AirEvent::Stopped;
}

bool is_going(State state)
{
	return state != State::Stopped && state != State::Failed;
}

int KbpsMeter::sample(uint64_t bytes, Clock::time_point now)
{
	if (!started) {
		started = true;
		last_bytes = bytes;
		last_at = now;

		return -1;
	}

	Clock::duration passed = now - last_at;

	if (passed < KBPS_PERIOD) {
		return -1;
	}

	uint64_t sent = bytes >= last_bytes ? bytes - last_bytes : 0;
	uint64_t milliseconds =
		static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(passed).count());
	uint64_t kbps = std::min(sent * 8 / milliseconds, static_cast<uint64_t>(KBPS_LIMIT));

	last_bytes = bytes;
	last_at = now;

	return static_cast<int>(kbps);
}

std::string state_data(const std::vector<Entry> &entries)
{
	json targets = json::array();

	for (const Entry &entry : entries) {
		json row = {
			{"id", entry.id},
			{"state", state_word(entry.state)},
		};

		if (entry.has_code) {
			row["code"] = entry.code;
		}

		if (entry.kbps >= 0) {
			row["kbps"] = entry.kbps;
		}

		targets.push_back(row);
	}

	return json({{"targets", targets}}).dump();
}

std::string confirmed_data(const std::string &id, bool confirmed)
{
	json data = {
		{"id", id},
		{"confirmed", confirmed},
	};

	return data.dump();
}

std::string start_answer(const std::vector<Answered> &answers)
{
	json targets = json::array();

	for (const Answered &answer : answers) {
		json row = {
			{"id", answer.id},
			{"result", result_word(answer.result)},
		};

		targets.push_back(row);
	}

	return json({{"targets", targets}}).dump();
}

std::string stop_answer(const std::vector<std::string> &ids)
{
	return json({{"stopped", ids}}).dump();
}

std::string clean_state(const std::string &data)
{
	json given = parsed_object(data);
	auto list = given.is_object() ? given.find("targets") : given.end();

	if (!given.is_object() || list == given.end() || !list->is_array()) {
		return "";
	}

	json targets = json::array();

	for (const json &item : *list) {
		json kept = clean_entry(item);

		if (!kept.is_null()) {
			targets.push_back(kept);
		}
	}

	return json({{"targets", targets}}).dump();
}

std::string clean_confirmed(const std::string &data)
{
	json given = parsed_object(data);
	auto confirmed = given.is_object() ? given.find("confirmed") : given.end();

	if (!given.is_object() || !stream::is_id(json_text(given, "id")) || confirmed == given.end() ||
	    !confirmed->is_boolean()) {
		return "";
	}

	return confirmed_data(json_text(given, "id"), confirmed->get<bool>());
}

std::string also_line(const std::vector<std::string> &names)
{
	std::vector<std::string> shown;
	std::string line;

	for (const std::string &name : names) {
		if (name.empty() || std::find(shown.begin(), shown.end(), name) != shown.end()) {
			continue;
		}

		line += shown.empty() ? name : ", " + name;
		shown.push_back(name);
	}

	return line;
}

} // namespace overlay::multistream
