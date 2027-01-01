/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "safe_dock.hpp"

#include "testing.hpp"

namespace {

using overlay::safe::DockPlace;
using overlay::safe::DockShow;
using overlay::safe::RIGHT_AREA;
using overlay::safe::SETTLE_MS;
using overlay::safe::ShownDock;

const int LEFT_AREA = 1;

DockPlace docked(int area)
{
	return {false, false, area};
}

/* new_dock — как OBS заводит док, которого раскладка ещё не знает. */
DockPlace new_dock()
{
	return {true, true, RIGHT_AREA};
}

/* closed_dock — док области окна, который стример закрыл. */
DockPlace closed_dock(int area)
{
	return {true, false, area};
}

} // namespace

OVERLAY_TEST(ANewSafeDockIsShownOnTheRight)
{
	CHECK(overlay::safe::plan_show(new_dock()) == DockShow::OnTheRight);
}

OVERLAY_TEST(AClosedSafeDockIsShownInItsPlace)
{
	CHECK(overlay::safe::plan_show(closed_dock(LEFT_AREA)) == DockShow::InPlace);
}

OVERLAY_TEST(ASafeDockOBSShowsStaysWhereItIs)
{
	DockPlace window = {false, true, RIGHT_AREA};

	CHECK(overlay::safe::plan_show(docked(LEFT_AREA)) == DockShow::Raise);
	CHECK(overlay::safe::plan_show(window) == DockShow::Raise);
}

OVERLAY_TEST(TheDockTheSafeStartPutOnTheRightIsOurs)
{
	DockPlace window_of_the_left = {true, true, LEFT_AREA};
	ShownDock fresh = {DockShow::OnTheRight, new_dock()};
	ShownDock window = {DockShow::OnTheRight, window_of_the_left};

	CHECK(overlay::safe::is_ours(fresh, docked(RIGHT_AREA)));
	CHECK(overlay::safe::is_ours(fresh, closed_dock(RIGHT_AREA)));
	CHECK(overlay::safe::is_ours(window, docked(RIGHT_AREA)));
}

OVERLAY_TEST(TheDockTheSafeStartOpenedInItsPlaceIsOurs)
{
	ShownDock shown = {DockShow::InPlace, closed_dock(LEFT_AREA)};

	CHECK(overlay::safe::is_ours(shown, docked(LEFT_AREA)));
}

OVERLAY_TEST(ADockTheStreamerMovedIsNotOurs)
{
	ShownDock on_the_right = {DockShow::OnTheRight, new_dock()};
	ShownDock in_place = {DockShow::InPlace, closed_dock(LEFT_AREA)};
	DockPlace window = {false, true, RIGHT_AREA};

	CHECK(!overlay::safe::is_ours(on_the_right, docked(LEFT_AREA)));
	CHECK(!overlay::safe::is_ours(on_the_right, window));
	CHECK(!overlay::safe::is_ours(in_place, docked(RIGHT_AREA)));
}

OVERLAY_TEST(ADockTheSafeStartOnlyRaisedIsNotOurs)
{
	ShownDock shown = {DockShow::Raise, docked(RIGHT_AREA)};

	CHECK(!overlay::safe::is_ours(shown, docked(RIGHT_AREA)));
}

OVERLAY_TEST(ADockHiddenInTheFirstMinuteIsShownAgain)
{
	ShownDock in_place = {DockShow::InPlace, closed_dock(LEFT_AREA)};
	ShownDock on_the_right = {DockShow::OnTheRight, new_dock()};

	CHECK(overlay::safe::shows_again(in_place, closed_dock(LEFT_AREA), 0));
	CHECK(overlay::safe::shows_again(on_the_right, new_dock(), SETTLE_MS - 1));
}

OVERLAY_TEST(ADockHiddenAfterTheFirstMinuteStaysHidden)
{
	ShownDock shown = {DockShow::InPlace, closed_dock(LEFT_AREA)};

	CHECK(!overlay::safe::shows_again(shown, closed_dock(LEFT_AREA), SETTLE_MS));
}

OVERLAY_TEST(ADockOnScreenIsNotShownAgain)
{
	ShownDock shown = {DockShow::InPlace, closed_dock(LEFT_AREA)};
	DockPlace window = {false, true, RIGHT_AREA};

	CHECK(!overlay::safe::shows_again(shown, docked(LEFT_AREA), 0));
	CHECK(!overlay::safe::shows_again(shown, window, 0));
}

OVERLAY_TEST(ADockPutAwayForTheSaveIsLeftToItsReturn)
{
	ShownDock away = {DockShow::InPlace, closed_dock(LEFT_AREA), true};

	CHECK(!overlay::safe::shows_again(away, closed_dock(LEFT_AREA), 0));
	CHECK(!overlay::safe::is_ours(away, closed_dock(LEFT_AREA)));
}
