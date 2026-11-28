/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "dock_look.hpp"

#include <algorithm>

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

int fold_arrow_size(int font_height)
{
	const int smallest = 6;

	return std::max(smallest, (font_height * 2 + 1) / 3);
}

} // namespace overlay::dock
