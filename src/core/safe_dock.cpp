/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "safe_dock.hpp"

namespace overlay::safe {

DockShow plan_show(const DockPlace &found)
{
	if (!found.hidden) {
		return DockShow::Raise;
	}

	return found.floating ? DockShow::OnTheRight : DockShow::InPlace;
}

bool is_ours(const ShownDock &shown, const DockPlace &now)
{
	if (shown.how == DockShow::Raise || shown.away || now.floating) {
		return false;
	}

	return now.area == (shown.how == DockShow::OnTheRight ? RIGHT_AREA : shown.found.area);
}

bool shows_again(const ShownDock &shown, const DockPlace &now, long long since_loaded_ms)
{
	return now.hidden && !shown.away && since_loaded_ms < SETTLE_MS;
}

} // namespace overlay::safe
