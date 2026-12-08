/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "dock_ids.hpp"

#include <algorithm>

namespace overlay::dock {

namespace {

const char *const OBS_PREFIX = "overlay-uz";

bool has_dock(const std::vector<DockInfo> &docks, const std::string &id)
{
	return std::any_of(docks.begin(), docks.end(), [&id](const DockInfo &dock) { return dock.id == id; });
}

bool has_id(const std::vector<std::string> &ids, const std::string &id)
{
	return std::find(ids.begin(), ids.end(), id) != ids.end();
}

} // namespace

const std::vector<DockInfo> &builtin_docks()
{
	static const std::vector<DockInfo> docks = {
		{"live", "", true},
		{"health", "", true},
	};

	return docks;
}

bool is_retired(const std::string &id)
{
	static const std::vector<std::string> retired = {"donations", "scene", "totals", "firewall", "sound"};

	return has_id(retired, id);
}

std::string obs_dock_id(const std::string &id)
{
	return id == LIVE_DOCK ? OBS_PREFIX : std::string(OBS_PREFIX) + "-" + id;
}

std::vector<DockInfo> known_docks(const std::vector<DockInfo> &remembered)
{
	std::vector<DockInfo> docks = builtin_docks();

	for (const DockInfo &dock : remembered) {
		if (docks.size() >= DOCKS_LIMIT) {
			break;
		}

		if (is_element_id(dock.id) && !is_retired(dock.id) && !has_dock(docks, dock.id)) {
			docks.push_back(dock);
		}
	}

	return docks;
}

std::vector<DockInfo> remember_docks(const std::vector<DockInfo> &remembered, const View &view)
{
	std::vector<DockInfo> kept = remembered;

	for (const Dock &dock : view.docks) {
		if (is_retired(dock.id)) {
			continue;
		}

		auto found = std::find_if(kept.begin(), kept.end(),
					  [&dock](const DockInfo &info) { return info.id == dock.id; });

		if (found != kept.end()) {
			found->title = dock.title;

			continue;
		}

		bool room = builtin_docks().size() + kept.size() < DOCKS_LIMIT;

		if (room && !has_dock(builtin_docks(), dock.id)) {
			kept.push_back({dock.id, dock.title, dock.show});
		}
	}

	return kept;
}

Placement plan_placement(const PlacementInput &input)
{
	Placement placement;

	placement.placed = input.placed;

	for (const DockInfo &dock : input.docks) {
		if (has_id(input.placed, dock.id)) {
			continue;
		}

		placement.placed.push_back(dock.id);

		if (dock.show && !input.restored(dock.id)) {
			placement.show.push_back(dock.id);
		}
	}

	return placement;
}

std::vector<std::string> forget_placement(const std::vector<std::string> &placed, const std::string &id)
{
	std::vector<std::string> kept;

	for (const std::string &each : placed) {
		if (each != id) {
			kept.push_back(each);
		}
	}

	return kept;
}

} // namespace overlay::dock
