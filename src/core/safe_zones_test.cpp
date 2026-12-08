/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "safe_zones.hpp"

#include "testing.hpp"

namespace {

using overlay::zones::Pick;
using overlay::zones::Platform;
using overlay::zones::Shape;
using overlay::zones::ShapesInput;

const overlay::preview::Size PICTURE = {540, 960};

bool same(const overlay::preview::Rect &got, const overlay::preview::Rect &want)
{
	return got.x == want.x && got.y == want.y && got.width == want.width && got.height == want.height;
}

ShapesInput input_of(Pick pick)
{
	ShapesInput input;

	input.pick = pick;
	input.picture = PICTURE;
	input.line = 2;

	return input;
}

} // namespace

OVERLAY_TEST(ZonesOfTikTokComeFromItsTemplatePixels)
{
	const overlay::zones::Zone &bottom = overlay::zones::zones_of(Platform::TikTok)[1];

	CHECK(overlay::zones::zones_of(Platform::TikTok).size() == 5);
	CHECK(bottom.part == overlay::zones::Part::Bottom);
	CHECK(bottom.share.left == 120.0 / 1080);
	CHECK(bottom.share.top == 1440.0 / 1920);
	CHECK(bottom.share.height == 480.0 / 1920);
}

OVERLAY_TEST(ReelsButtonsStartLowerThanTikToks)
{
	const overlay::zones::Zone &reels = overlay::zones::zones_of(Platform::Reels)[2];
	const overlay::zones::Zone &tiktok = overlay::zones::zones_of(Platform::TikTok)[2];

	CHECK(overlay::zones::zones_of(Platform::Reels).size() == 5);
	CHECK(reels.part == overlay::zones::Part::Actions);
	CHECK(reels.share.top == 1132.0 / 1920);
	CHECK(reels.share.top > tiktok.share.top);
}

OVERLAY_TEST(OnePlatformIsFilledAndFramed)
{
	std::vector<Shape> got = overlay::zones::shapes(input_of(Pick::Shorts));

	CHECK(got.size() == 5 * 5);
	CHECK(same(got[0].rect, {30, 0, 450, 120}));
	CHECK(got[0].color == 0x3338BDF8u);
	CHECK(same(got[1].rect, {30, 0, 450, 2}));
	CHECK(same(got[2].rect, {30, 118, 450, 2}));
	CHECK(same(got[3].rect, {30, 2, 2, 116}));
	CHECK(same(got[4].rect, {478, 2, 2, 116}));
	CHECK(got[1].color == 0xCC38BDF8u);
}

OVERLAY_TEST(AllPlatformsAreFramedInTheirOwnTints)
{
	std::vector<Shape> got = overlay::zones::shapes(input_of(Pick::All));

	CHECK(got.size() == 4 * (5 + 5 + 5));
	CHECK(got.front().color == 0xCCFCD34Du);
	CHECK(got.back().color == 0xCCE879F9u);
}

OVERLAY_TEST(ZoneEdgesAreRoundedSoNeighboursMeet)
{
	ShapesInput input = input_of(Pick::Reels);

	input.picture = {301, 535};

	std::vector<Shape> got = overlay::zones::shapes(input);
	const overlay::preview::Rect &top = got[0].rect;
	const overlay::preview::Rect &bottom = got[5].rect;
	const overlay::preview::Rect &buttons = got[10].rect;
	const overlay::preview::Rect &side = got[15].rect;

	CHECK(same(top, {33, 0, 235, 70}));
	CHECK(same(side, {268, 0, 33, 535}));
	CHECK(bottom.x + bottom.width == buttons.x);
	CHECK(buttons.x + buttons.width == side.x);
}

OVERLAY_TEST(TikTokButtonsStandBesideItsBottomZoneToTheFrameEdge)
{
	ShapesInput input = input_of(Pick::TikTok);

	input.picture = {175, 310};

	std::vector<Shape> got = overlay::zones::shapes(input);
	const overlay::preview::Rect &bottom = got[5].rect;
	const overlay::preview::Rect &buttons = got[10].rect;

	CHECK(same(bottom, {19, 233, 108, 77}));
	CHECK(buttons.x == bottom.x + bottom.width);
	CHECK(buttons.y + buttons.height == 310);
}

OVERLAY_TEST(AZoneNarrowerThanTwoLinesIsOneBar)
{
	ShapesInput input = input_of(Pick::Shorts);

	input.picture = {60, 960};

	std::vector<Shape> got = overlay::zones::shapes(input);

	CHECK(same(got[10].rect, {49, 360, 4, 600}));
	CHECK(got.size() == 5 + 5 + 2 + 5 + 2);
	CHECK(same(got[11].rect, got[10].rect));
}

OVERLAY_TEST(NothingIsDrawnWhenOffOrWithoutAPicture)
{
	ShapesInput empty = input_of(Pick::All);

	empty.picture = {0, 960};

	CHECK(overlay::zones::shapes(input_of(Pick::Off)).empty());
	CHECK(overlay::zones::shapes(empty).empty());
}

OVERLAY_TEST(ThePickIsReadBackFromItsWord)
{
	for (Pick pick : {Pick::Off, Pick::All, Pick::TikTok, Pick::Shorts, Pick::Reels}) {
		CHECK(overlay::zones::read_pick(overlay::zones::pick_word(pick)) == pick);
	}

	CHECK(overlay::zones::read_pick("TikTok") == Pick::Off);
	CHECK(overlay::zones::pick_word(Pick::Off).empty());
}

OVERLAY_TEST(TheLineFollowsTheScreenRatio)
{
	CHECK(overlay::zones::line_of(1.0) == 1);
	CHECK(overlay::zones::line_of(1.5) == 2);
	CHECK(overlay::zones::line_of(2.0) == 2);
	CHECK(overlay::zones::line_of(0.5) == 1);
	CHECK(overlay::zones::line_of(-3.0) == 1);
}
