/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "dock_look.hpp"

#include "testing.hpp"

namespace {

using overlay::dock::Look;

overlay::dock::ButtonState state_of(overlay::dock::Tone tone, bool enabled)
{
	overlay::dock::ButtonState state;

	state.tone = tone;
	state.enabled = enabled;

	return state;
}

} // namespace

OVERLAY_TEST(DangerButtonIsDanger)
{
	CHECK(overlay::dock::button_look(state_of(overlay::dock::Tone::Danger, true)) == Look::Danger);
}

OVERLAY_TEST(LockedDangerButtonLooksPlain)
{
	CHECK(overlay::dock::button_look(state_of(overlay::dock::Tone::Danger, false)) == Look::Plain);
}

OVERLAY_TEST(LockedActiveButtonLooksPlain)
{
	overlay::dock::ButtonState state = state_of(overlay::dock::Tone::Plain, false);

	state.active = true;

	CHECK(overlay::dock::button_look(state) == Look::Plain);

	state.enabled = true;

	CHECK(overlay::dock::button_look(state) == Look::Primary);
}

OVERLAY_TEST(ArmedButtonIsDanger)
{
	overlay::dock::ButtonState state = state_of(overlay::dock::Tone::Plain, true);

	state.armed = true;
	state.active = true;

	CHECK(overlay::dock::button_look(state) == Look::Danger);
}

OVERLAY_TEST(PlainButtonIsPlain)
{
	CHECK(overlay::dock::button_look(state_of(overlay::dock::Tone::Plain, true)) == Look::Plain);
}

OVERLAY_TEST(FoldArrowIsTwoThirdsOfTheFontHeight)
{
	CHECK(overlay::dock::fold_arrow_size(18) == 12);
	CHECK(overlay::dock::fold_arrow_size(36) == 24);
}

OVERLAY_TEST(FoldArrowNeverShrinksBelowSix)
{
	CHECK(overlay::dock::fold_arrow_size(4) == 6);
}
