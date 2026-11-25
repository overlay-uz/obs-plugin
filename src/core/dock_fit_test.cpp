/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "dock_fit.hpp"

#include "testing.hpp"

namespace {

overlay::dock::FitInput fit(int width, int declared, int widest)
{
	overlay::dock::FitInput input;

	input.width = width;
	input.declared = declared;
	input.widest = widest;
	input.gap = 6;

	return input;
}

overlay::dock::FlowInput flow(std::vector<int> widths, int width)
{
	overlay::dock::FlowInput input;

	input.widths = std::move(widths);
	input.width = width;
	input.gap = 6;

	return input;
}

} // namespace

OVERLAY_TEST(WideColumnKeepsTheDeclaredColumns)
{
	CHECK(overlay::dock::fit_columns(fit(600, 4, 120)) == 4);
	CHECK(overlay::dock::fit_columns(fit(600, 2, 120)) == 2);
}

OVERLAY_TEST(NarrowColumnDropsColumnsThatDoNotFit)
{
	CHECK(overlay::dock::fit_columns(fit(300, 4, 80)) == 3);
	CHECK(overlay::dock::fit_columns(fit(280, 2, 150)) == 1);
}

OVERLAY_TEST(ExactFitCountsTheGapsBetweenColumns)
{
	CHECK(overlay::dock::fit_columns(fit(258, 4, 60)) == 4);
	CHECK(overlay::dock::fit_columns(fit(257, 4, 60)) == 3);
}

OVERLAY_TEST(ButtonWiderThanTheColumnStillGetsOneColumn)
{
	CHECK(overlay::dock::fit_columns(fit(200, 4, 400)) == 1);
}

OVERLAY_TEST(UnknownWidthKeepsTheDeclaredColumns)
{
	CHECK(overlay::dock::fit_columns(fit(0, 2, 0)) == 2);
	CHECK(overlay::dock::fit_columns(fit(300, 0, 50)) == 1);
}

OVERLAY_TEST(FourButtonsInThreeColumnsLieTwoAndTwo)
{
	overlay::dock::FitInput input = fit(300, 4, 80);

	input.count = 4;

	CHECK(overlay::dock::fit_columns(input) == 2);
}

OVERLAY_TEST(BalancingNeverAddsARow)
{
	overlay::dock::FitInput input = fit(600, 4, 80);

	input.count = 6;

	CHECK(overlay::dock::fit_columns(input) == 3);

	input.count = 8;

	CHECK(overlay::dock::fit_columns(input) == 4);
}

OVERLAY_TEST(RowsCoverEveryButton)
{
	CHECK(overlay::dock::rows_for(4, 3) == 2);
	CHECK(overlay::dock::rows_for(4, 4) == 1);
	CHECK(overlay::dock::rows_for(0, 2) == 0);
	CHECK(overlay::dock::rows_for(3, 0) == 3);
}

OVERLAY_TEST(LinksThatFitStayOnOneLine)
{
	std::vector<int> lines = overlay::dock::flow_lines(flow({80, 50, 40}, 200));

	CHECK(lines == std::vector<int>({0, 0, 0}));
}

OVERLAY_TEST(LinkThatDoesNotFitStartsTheNextLine)
{
	std::vector<int> lines = overlay::dock::flow_lines(flow({100, 60, 50, 70, 90}, 230));

	CHECK(lines == std::vector<int>({0, 0, 0, 1, 1}));
}

OVERLAY_TEST(WidePartTakesALineOfItsOwn)
{
	std::vector<int> lines = overlay::dock::flow_lines(flow({50, 300, 50}, 200));

	CHECK(lines == std::vector<int>({0, 1, 2}));
}

OVERLAY_TEST(FlowCountsTheGapBetweenParts)
{
	CHECK(overlay::dock::flow_lines(flow({100, 100}, 205)) == std::vector<int>({0, 1}));
	CHECK(overlay::dock::flow_lines(flow({100, 100}, 206)) == std::vector<int>({0, 0}));
}
