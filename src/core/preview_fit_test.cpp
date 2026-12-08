/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "preview_fit.hpp"

#include "testing.hpp"

namespace {

using overlay::preview::LogicalSize;
using overlay::preview::Rect;
using overlay::preview::Size;

const Size VERTICAL = {1080, 1920};

bool same(const Rect &got, const Rect &want)
{
	return got.x == want.x && got.y == want.y && got.width == want.width && got.height == want.height;
}

} // namespace

OVERLAY_TEST(PreviewInAWideDockKeepsItsHeightWithBarsOnTheSides)
{
	Rect got = overlay::preview::fit(VERTICAL, {400, 320});

	CHECK(same(got, {110, 0, 180, 320}));
}

OVERLAY_TEST(PreviewInATallDockKeepsItsWidthWithBarsAboveAndBelow)
{
	Rect got = overlay::preview::fit(VERTICAL, {270, 600});

	CHECK(same(got, {0, 60, 270, 480}));
}

OVERLAY_TEST(PreviewFillsADockOfItsOwnShape)
{
	Rect got = overlay::preview::fit(VERTICAL, {540, 960});

	CHECK(same(got, {0, 0, 540, 960}));
}

OVERLAY_TEST(PreviewRoundsAnUnevenSideToTheNearestPixel)
{
	Rect got = overlay::preview::fit(VERTICAL, {500, 101});

	CHECK(same(got, {221, 0, 57, 101}));
}

OVERLAY_TEST(PreviewDrawsNothingForAnEmptyCanvasOrDock)
{
	CHECK(same(overlay::preview::fit({0, 1920}, {270, 480}), {}));
	CHECK(same(overlay::preview::fit(VERTICAL, {270, 0}), {}));
}

OVERLAY_TEST(PreviewPixelSizeFollowsTheScreenRatio)
{
	LogicalSize logical;

	logical.width = 301;
	logical.height = 535;
	logical.ratio = 1.5;

	Size got = overlay::preview::pixel_size(logical);

	CHECK(got.width == 452);
	CHECK(got.height == 803);
}

OVERLAY_TEST(PreviewPixelSizeTakesABrokenRatioAsOne)
{
	LogicalSize logical;

	logical.width = 300;
	logical.height = -4;
	logical.ratio = 0.0;

	Size got = overlay::preview::pixel_size(logical);

	CHECK(got.width == 300);
	CHECK(got.height == 0);
}
