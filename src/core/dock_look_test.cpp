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

OVERLAY_TEST(FoldArrowIsFiveSixthsOfTheFontHeight)
{
	CHECK(overlay::dock::fold_arrow_size(18) == 15);
	CHECK(overlay::dock::fold_arrow_size(36) == 30);
}

OVERLAY_TEST(ButtonGridsHaveAtMostTwoColumns)
{
	CHECK(overlay::dock::grid_columns(4) == 2);
	CHECK(overlay::dock::grid_columns(3) == 2);
}

OVERLAY_TEST(OneColumnGridStaysOneColumn)
{
	CHECK(overlay::dock::grid_columns(1) == 1);
	CHECK(overlay::dock::grid_columns(0) == 1);
}

OVERLAY_TEST(SwitchSlidesOnlyWhileTheSystemAnimates)
{
	CHECK(overlay::dock::switch_slide_ms(true) > 0);
	CHECK(overlay::dock::switch_slide_ms(false) == 0);
}

OVERLAY_TEST(ThreeWaitingDonationsShowBeforeTheRestUnfold)
{
	CHECK(overlay::dock::cards_shown(1, false) == 1);
	CHECK(overlay::dock::cards_shown(3, false) == 3);
	CHECK(overlay::dock::cards_shown(20, false) == 3);
}

OVERLAY_TEST(UnfoldedQueueShowsEveryWaitingDonation)
{
	CHECK(overlay::dock::cards_shown(20, true) == 20);
	CHECK(overlay::dock::cards_shown(0, true) == 0);
}

OVERLAY_TEST(FoldArrowNeverShrinksBelowSix)
{
	CHECK(overlay::dock::fold_arrow_size(4) == 6);
}
