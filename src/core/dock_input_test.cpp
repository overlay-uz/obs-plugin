/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "dock_input.hpp"

#include "testing.hpp"

namespace {

using overlay::Clock;
using overlay::Milliseconds;

const Clock::time_point START = Clock::time_point() + Milliseconds(7000000);
const overlay::dock::NumberRange MINUTES = {0, 180};

} // namespace

OVERLAY_TEST(EmptyNumberMeansServerValue)
{
	overlay::dock::NumberText read = overlay::dock::read_number("  ", MINUTES);

	CHECK(read.fits);
	CHECK(!read.value.has_value());
}

OVERLAY_TEST(NumberInsideRangeFits)
{
	overlay::dock::NumberText read = overlay::dock::read_number(" 180 ", MINUTES);

	CHECK(read.fits);
	CHECK(read.value == 180);
}

OVERLAY_TEST(NumberOutsideRangeDoesNotFit)
{
	CHECK(!overlay::dock::read_number("181", MINUTES).fits);
	CHECK(!overlay::dock::read_number("-1", MINUTES).fits);
	CHECK(!overlay::dock::read_number("1.5", MINUTES).fits);
	CHECK(!overlay::dock::read_number("9999999999999", {0, 10000000}).fits);
}

OVERLAY_TEST(NewViewDoesNotOverwriteAnEdit)
{
	overlay::dock::NumberField field;

	field.serve(5);
	field.edit(12);
	field.serve(7);

	CHECK(field.shown() == 12);
	CHECK(field.edited());
}

OVERLAY_TEST(SentFieldShowsServerAgain)
{
	overlay::dock::NumberField field;

	field.serve(5);
	field.edit(12);
	field.sent();
	field.serve(12);

	CHECK(field.shown() == 12);
	CHECK(!field.edited());
}

OVERLAY_TEST(EditToEmptyHoldsEmpty)
{
	overlay::dock::NumberField field;

	field.serve(5);
	field.edit(std::nullopt);

	CHECK(!field.shown().has_value());
}

OVERLAY_TEST(SliderSendsAfterQuiet)
{
	overlay::dock::SliderSend slider;

	slider.move(40, START);
	slider.move(55, START + Milliseconds(100));

	CHECK(!slider.due(START + Milliseconds(249)).has_value());
	CHECK(slider.next() == START + Milliseconds(250));
	CHECK(slider.due(START + Milliseconds(250)) == 55);
	CHECK(!slider.waiting());
	CHECK(!slider.due(START + Milliseconds(900)).has_value());
}
