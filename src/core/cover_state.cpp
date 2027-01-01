/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "cover_state.hpp"

#include <algorithm>

#include <nlohmann/json.hpp>

namespace overlay::cover {

using nlohmann::json;

std::string state_data(const Names &inputs)
{
	json data = {{"inputs", inputs}};

	return data.dump(-1, ' ', false, json::error_handler_t::replace);
}

std::string clean_state(const std::string &data)
{
	json state = json::parse(data, nullptr, false, false);
	bool listed = state.is_object() && state.contains("inputs") && state["inputs"].is_array();
	Names inputs;

	if (!listed) {
		return "";
	}

	for (const json &name : state["inputs"]) {
		if (!name.is_string()) {
			return "";
		}

		inputs.push_back(name.get<std::string>());
	}

	return state_data(inputs);
}

std::optional<Names> Steady::look(const Names &covered, Clock::time_point now)
{
	std::vector<Since> kept;
	Names rested;

	for (const std::string &name : covered) {
		auto known = std::find_if(held.begin(), held.end(),
					  [&name](const Since &since) { return since.name == name; });
		Since since = known != held.end() ? *known : Since{name, now};

		if (now - since.at >= REST_AFTER) {
			rested.push_back(name);
		}

		kept.push_back(std::move(since));
	}

	held = std::move(kept);

	if (rested == told) {
		return std::nullopt;
	}

	told = rested;

	return rested;
}

const Names &Steady::said() const
{
	return told;
}

void Gate::take(Moment moment)
{
	loaded = loaded || moment == Moment::Loaded;
	exiting = exiting || moment == Moment::Exiting;
	clearing = moment == Moment::Cleanup || (clearing && moment != Moment::Collected);
}

bool Gate::open() const
{
	return loaded && !clearing && !exiting;
}

} // namespace overlay::cover
