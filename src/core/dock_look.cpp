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

	return std::max(smallest, (font_height * 5 + 3) / 6);
}

int grid_columns(int declared)
{
	const int widest = 2;

	return std::clamp(declared, 1, widest);
}

int switch_slide_ms(bool system_animates)
{
	const int slide_ms = 120;

	return system_animates ? slide_ms : 0;
}

int cards_shown(int waiting, bool expanded)
{
	int all = std::max(0, waiting);

	return expanded ? all : std::min(all, CARDS_AT_ONCE);
}

} // namespace overlay::dock
