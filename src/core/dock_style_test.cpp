/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "dock_style.hpp"

#include <string>

#include "testing.hpp"

namespace {

namespace dock = overlay::dock;

dock::StyleInput yami()
{
	dock::StyleInput input;

	input.base = {39, 42, 51};
	input.window = {29, 31, 38};
	input.text = {255, 255, 255};
	input.button = {60, 64, 77};

	return input;
}

dock::StyleInput light()
{
	dock::StyleInput input;

	input.base = {229, 229, 229};
	input.window = {211, 211, 211};
	input.text = {10, 10, 10};
	input.button = {243, 243, 243};

	return input;
}

bool has(const std::string &text, const std::string &part)
{
	return text.find(part) != std::string::npos;
}

} // namespace

OVERLAY_TEST(YamiIsDarkAndLightIsLight)
{
	CHECK(!dock::is_light(yami().base));
	CHECK(dock::is_light(light().base));
}

OVERLAY_TEST(MixTakesItsPercentOfTheFirstColour)
{
	dock::Rgb half = dock::mix({200, 100, 0}, {0, 0, 0}, 50);

	CHECK(half.red == 100);
	CHECK(half.green == 50);
	CHECK(half.blue == 0);
}

OVERLAY_TEST(HexIsUpperCaseWithAHash)
{
	CHECK(dock::hex({37, 99, 235}) == "#2563EB");
}

OVERLAY_TEST(GoldIsDarkerOnALightTheme)
{
	dock::Rgb on_light = dock::gold(true);
	dock::Rgb on_dark = dock::gold(false);

	CHECK(on_light.red + on_light.green + on_light.blue < on_dark.red + on_dark.green + on_dark.blue);
}

OVERLAY_TEST(StyleOnLightTakesTheDarkerGold)
{
	std::string style = dock::ours_style(light());

	CHECK(has(style, dock::hex(dock::gold(true))));
	CHECK(!has(style, dock::hex(dock::gold(false))));
}

OVERLAY_TEST(StyleTakesTheThemesOwnButtonAndText)
{
	std::string style = dock::ours_style(yami());

	CHECK(has(style, "background-color: #3C404D"));
	CHECK(has(style, "color: #FFFFFF"));
}

OVERLAY_TEST(StyleLeavesNoPlaceholder)
{
	CHECK(!has(dock::ours_style(yami()), "@"));
	CHECK(!has(dock::ours_style(light()), "@"));
}

OVERLAY_TEST(SectionTitleIsSmallerThanTheText)
{
	dock::StyleInput input = yami();

	input.points = 10;

	CHECK(has(dock::ours_style(input), "font-size: 8.5pt"));
}

OVERLAY_TEST(OffSwitchTrackFollowsTheTheme)
{
	dock::Rgb dark_track = dock::switch_track(yami(), false);
	dock::Rgb light_track = dock::switch_track(light(), false);

	CHECK(dock::is_light(light_track) != dock::is_light(dark_track));
	CHECK(dock::hex(dock::switch_track(yami(), true)) == "#2563EB");
}

OVERLAY_TEST(StyleLeavesTheDockBackgroundToTheTheme)
{
	CHECK(!has(dock::ours_style(yami()), "#dock-panel"));
	CHECK(has(dock::ours_style(yami()), "QWidget#dock-content"));
}
