/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "dock_arm.hpp"

namespace overlay::dock {

Press Arming::press(const std::string &pressed, const std::string &about, Clock::time_point now)
{
	if (!armed(pressed, about, now)) {
		id = pressed;
		arg = about;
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

bool Arming::armed(const std::string &asked, const std::string &about, Clock::time_point now) const
{
	return on && id == asked && arg == about && now - at < CONFIRM_TIME;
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
	arg.clear();
}

} // namespace overlay::dock
