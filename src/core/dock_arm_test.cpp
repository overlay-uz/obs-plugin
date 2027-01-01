/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "dock_arm.hpp"

#include "testing.hpp"

namespace {

using overlay::Clock;
using overlay::Milliseconds;
using overlay::dock::Press;

const Clock::time_point START = Clock::time_point() + Milliseconds(1000000);

} // namespace

OVERLAY_TEST(FirstPressArms)
{
	overlay::dock::Arming arming;

	CHECK(arming.press("live.actions.skip", "", START) == Press::Arm);
	CHECK(arming.armed("live.actions.skip", "", START + Milliseconds(10)));
}

OVERLAY_TEST(SecondPressWithinThreeSecondsFires)
{
	overlay::dock::Arming arming;

	arming.press("live.actions.skip", "", START);

	CHECK(arming.press("live.actions.skip", "", START + Milliseconds(2999)) == Press::Fire);
	CHECK(!arming.armed("live.actions.skip", "", START + Milliseconds(3000)));
}

OVERLAY_TEST(DoubleClickIsIgnored)
{
	overlay::dock::Arming arming;

	arming.press("live.actions.skip", "", START);

	CHECK(arming.press("live.actions.skip", "", START + Milliseconds(299)) == Press::Ignore);
	CHECK(arming.press("live.actions.skip", "", START + Milliseconds(300)) == Press::Fire);
}

OVERLAY_TEST(PressAfterThreeSecondsArmsAgain)
{
	overlay::dock::Arming arming;

	arming.press("live.actions.skip", "", START);

	CHECK(arming.press("live.actions.skip", "", START + Milliseconds(3000)) == Press::Arm);
}

OVERLAY_TEST(OtherButtonTakesTheArming)
{
	overlay::dock::Arming arming;

	arming.press("live.actions.skip", "", START);

	CHECK(arming.press("live.screens.brb", "", START + Milliseconds(500)) == Press::Arm);
	CHECK(arming.armed("live.screens.brb", "", START + Milliseconds(600)));
	CHECK(arming.press("live.actions.skip", "", START + Milliseconds(700)) == Press::Arm);
}

OVERLAY_TEST(ArmingEndsThreeSecondsAfterArm)
{
	overlay::dock::Arming arming;

	CHECK(!arming.ends().has_value());

	arming.press("live.actions.skip", "", START);

	CHECK(arming.ends() == START + Milliseconds(3000));

	arming.clear();

	CHECK(!arming.armed("live.actions.skip", "", START));
}

OVERLAY_TEST(AnArmHoldsTheArgumentOfItsButton)
{
	overlay::dock::Arming arming;

	arming.press("live.actions.skip", "71", START);

	CHECK(!arming.armed("live.actions.skip", "72", START + Milliseconds(400)));
	CHECK(arming.press("live.actions.skip", "72", START + Milliseconds(500)) == Press::Arm);
	CHECK(arming.press("live.actions.skip", "72", START + Milliseconds(900)) == Press::Fire);
}
