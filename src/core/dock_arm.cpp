/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "dock_arm.hpp"

namespace overlay::dock {

Press Arming::press(const std::string &pressed, Clock::time_point now)
{
	if (!armed(pressed, now)) {
		id = pressed;
		at = now;
		on = true;

		return Press::Arm;
	}

	if (now - at < CONFIRM_GUARD) {
		return Press::Ignore;
	}

	clear();

	return Press::Fire;
}

bool Arming::armed(const std::string &asked, Clock::time_point now) const
{
	return on && id == asked && now - at < CONFIRM_TIME;
}

std::optional<Clock::time_point> Arming::ends() const
{
	if (!on) {
		return std::nullopt;
	}

	return at + CONFIRM_TIME;
}

void Arming::clear()
{
	on = false;
	id.clear();
}

} // namespace overlay::dock
