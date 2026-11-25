/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "dock_look.hpp"

namespace overlay::dock {

Look button_look(const ButtonState &state)
{
	if (!state.enabled) {
		return Look::Plain;
	}

	if (state.armed || state.tone == Tone::Danger) {
		return Look::Danger;
	}

	return state.active ? Look::Primary : Look::Plain;
}

} // namespace overlay::dock
