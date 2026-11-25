/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "dock_actions.hpp"

#include <algorithm>

#include <nlohmann/json.hpp>

#include "frame.hpp"

namespace overlay::dock {

namespace {

using nlohmann::json;

const size_t ONCE_LIMIT = 128;

json action_data(const Pressed &pressed, const View &view, const std::string &once)
{
	json data = {
		{"once", once},
		{"life", json::parse(view.life, nullptr, false, false)},
		{"rev", view.rev},
		{"element", pressed.element},
	};

	if (!pressed.arg.empty()) {
		data["arg"] = pressed.arg;
	}

	if (pressed.on.has_value()) {
		data["on"] = *pressed.on;
	}

	if (pressed.value.has_value()) {
		data["value"] = *pressed.value;
	}

	if (!pressed.values.empty()) {
		data["values"] = json::object();

		for (const NamedValue &named : pressed.values) {
			data["values"][named.id] = named.value.has_value() ? json(*named.value) : json(nullptr);
		}
	}

	return data;
}

} // namespace

std::optional<Ack> parse_ack(const std::string &data)
{
	if (json_depth(data) > DEPTH_LIMIT) {
		return std::nullopt;
	}

	json parsed = json::parse(data, nullptr, false, false);

	if (!parsed.is_object() || !parsed.contains("ok") || !parsed["ok"].is_boolean()) {
		return std::nullopt;
	}

	Ack answer;

	answer.once = json_text(parsed, "once");
	answer.ok = parsed["ok"].get<bool>();
	answer.error = plain_text(json_text(parsed, "error"));

	if (answer.once.empty() || answer.once.size() > ONCE_LIMIT) {
		return std::nullopt;
	}

	return answer;
}

std::optional<Cue> parse_cue(const std::string &data)
{
	if (json_depth(data) > DEPTH_LIMIT) {
		return std::nullopt;
	}

	json parsed = json::parse(data, nullptr, false, false);
	Cue cue;

	cue.name = parsed.is_object() ? json_text(parsed, "cue") : "";

	if (cue.name != "dock-hub" && cue.name != "dock-health") {
		return std::nullopt;
	}

	if (!parsed.contains("volume")) {
		return cue;
	}

	const json &volume = parsed["volume"];

	if (!volume.is_number() || volume.get<double>() < 0 || volume.get<double>() > 1) {
		return std::nullopt;
	}

	cue.volume = volume.get<float>();

	return cue;
}

Actions::Actions(std::function<std::string()> given) : make_once(std::move(given)) {}

std::string Actions::send(const Pressed &pressed, const View &view, Clock::time_point now)
{
	Entry entry;

	entry.once = make_once();
	entry.life = view.life;
	entry.rev = view.rev;
	entry.element = pressed.element;
	entry.data = action_data(pressed, view, entry.once).dump(-1, ' ', false, json::error_handler_t::replace);
	entry.sent = now;
	entry.epoch = epoch;

	entries.push_back(entry);

	return entry.data;
}

std::optional<Answered> Actions::ack(const Ack &answer, Clock::time_point now)
{
	auto found = std::find_if(entries.begin(), entries.end(),
				  [&answer](const Entry &entry) { return entry.once == answer.once && !entry.acked; });

	if (found == entries.end()) {
		return std::nullopt;
	}

	Answered answered;

	answered.element = found->element;
	answered.ok = answer.ok;
	answered.error = answer.error;

	if (!answer.ok) {
		entries.erase(found);

		return answered;
	}

	found->acked = true;
	found->acked_at = now;
	found->settled = life == found->life && rev > found->rev;
	prune(now);

	return answered;
}

void Actions::linked()
{
	epoch++;
}

Actions::ViewOutcome Actions::viewed(const View &view)
{
	ViewOutcome outcome;

	life = view.life;
	rev = view.rev;

	for (Entry &entry : entries) {
		bool same_life = entry.life == view.life;

		if (!entry.acked && !same_life) {
			outcome.failed.push_back({entry.element, "", true});

			continue;
		}

		if (!entry.acked && entry.epoch < epoch) {
			entry.epoch = epoch;
			outcome.resend.push_back(entry.data);
		}

		entry.settled = entry.settled || (entry.acked && (!same_life || view.rev > entry.rev));
	}

	entries.erase(std::remove_if(entries.begin(), entries.end(),
				     [&view](const Entry &entry) { return !entry.acked && entry.life != view.life; }),
		      entries.end());

	return outcome;
}

std::vector<Failure> Actions::expire(Clock::time_point now)
{
	std::vector<Failure> failed;

	for (const Entry &entry : entries) {
		if (!entry.acked && now - entry.sent >= ACK_DEADLINE) {
			failed.push_back({entry.element, "", false});
		}
	}

	entries.erase(
		std::remove_if(entries.begin(), entries.end(),
			       [now](const Entry &entry) { return !entry.acked && now - entry.sent >= ACK_DEADLINE; }),
		entries.end());
	prune(now);

	return failed;
}

bool Actions::locked(const std::string &element, Clock::time_point now) const
{
	return std::any_of(entries.begin(), entries.end(), [&element, now](const Entry &entry) {
		bool settling = entry.acked && !entry.settled && now - entry.acked_at < SETTLE_TIME;

		return entry.element == element && (!entry.acked || settling);
	});
}

std::optional<Clock::time_point> Actions::next() const
{
	std::optional<Clock::time_point> soonest;

	for (const Entry &entry : entries) {
		if (entry.acked && entry.settled) {
			continue;
		}

		Clock::time_point moment = entry.acked ? entry.acked_at + SETTLE_TIME : entry.sent + ACK_DEADLINE;

		soonest = soonest.has_value() ? std::min(*soonest, moment) : moment;
	}

	return soonest;
}

void Actions::clear()
{
	entries.clear();
}

size_t Actions::waiting() const
{
	return static_cast<size_t>(
		std::count_if(entries.begin(), entries.end(), [](const Entry &entry) { return !entry.acked; }));
}

void Actions::prune(Clock::time_point now)
{
	entries.erase(std::remove_if(entries.begin(), entries.end(),
				     [now](const Entry &entry) {
					     return entry.acked &&
						    (entry.settled || now - entry.acked_at >= SETTLE_TIME);
				     }),
		      entries.end());
}

} // namespace overlay::dock
