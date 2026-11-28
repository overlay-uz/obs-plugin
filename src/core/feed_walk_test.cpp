/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "feed_walk.hpp"

#include "testing.hpp"

namespace {

namespace vertical = overlay::vertical;

vertical::FactItem item_of(const std::string &uuid, bool visible = true)
{
	vertical::FactItem item;

	item.source_uuid = uuid;
	item.visible = visible;

	return item;
}

vertical::FactItem holder_of(const std::string &uuid, const vertical::FactItem &child, bool visible = true)
{
	vertical::FactItem holder = item_of(uuid, visible);

	holder.children.push_back(child);

	return holder;
}

vertical::ProgramTree program_of(const vertical::FactItem &item)
{
	vertical::ProgramTree program;

	program.scene_uuid = "program";
	program.items.push_back(item);

	return program;
}

/* nest — камера под `levels` вложенными сценами. */
vertical::ProgramTree nest(size_t levels)
{
	vertical::FactItem current = item_of("cam");

	for (size_t i = 0; i < levels; i++) {
		current = holder_of("scene-" + std::to_string(i), current);
	}

	return program_of(current);
}

} // namespace

OVERLAY_TEST(VisibleItemOnTheProgramSceneIsShown)
{
	vertical::Exposure exposure = vertical::exposure_of(program_of(item_of("cam")), "cam");

	CHECK(exposure.shown);
}

OVERLAY_TEST(HiddenItemIsNotShown)
{
	CHECK(!vertical::exposure_of(program_of(item_of("cam", false)), "cam").shown);
}

OVERLAY_TEST(ItemUnderAHiddenGroupIsNotShown)
{
	vertical::ProgramTree program = program_of(holder_of("group", item_of("cam"), false));

	CHECK(!vertical::exposure_of(program, "cam").shown);
}

OVERLAY_TEST(ItemInAHiddenNestedSceneIsNotShown)
{
	vertical::FactItem nested = holder_of("cam-scene", item_of("cam"), false);
	vertical::ProgramTree program = program_of(holder_of("group", nested));

	CHECK(!vertical::exposure_of(program, "cam").shown);
}

OVERLAY_TEST(ItemInAVisibleNestedSceneIsShown)
{
	vertical::ProgramTree program = program_of(holder_of("cam-scene", item_of("cam")));

	CHECK(vertical::exposure_of(program, "cam").shown);
}

OVERLAY_TEST(NestDeeperThanTheCapIsNotShown)
{
	CHECK(vertical::exposure_of(nest(vertical::WALK_DEPTH - 1), "cam").shown);
	CHECK(!vertical::exposure_of(nest(vertical::WALK_DEPTH), "cam").shown);
}

OVERLAY_TEST(SceneCycleEndsTheWalk)
{
	vertical::FactItem loop = holder_of("program", holder_of("program", item_of("cam")));
	vertical::ProgramTree program = program_of(loop);

	CHECK(!vertical::exposure_of(program, "cam").shown);
}

OVERLAY_TEST(ShownCropIsTheLargerOfEachSide)
{
	vertical::Crop on_air;
	vertical::Crop requested;

	on_air.left = 100;
	on_air.bottom = 40;
	requested.left = 20;
	requested.top = 30;

	vertical::Crop crop = vertical::shown_crop(on_air, requested);

	CHECK(crop.left == 100);
	CHECK(crop.top == 30);
	CHECK(crop.right == 0);
	CHECK(crop.bottom == 40);
}

OVERLAY_TEST(ExposureTakesTheMainItemsCrop)
{
	vertical::FactItem cam = item_of("cam");

	cam.crop.right = 300;

	CHECK(vertical::exposure_of(program_of(cam), "cam").crop.right == 300);
}

OVERLAY_TEST(ItemShownTwiceTakesTheLargerCropOfBoth)
{
	vertical::FactItem left = item_of("cam");
	vertical::FactItem right = item_of("cam");
	vertical::ProgramTree program = program_of(left);

	left.crop.left = 50;
	right.crop.right = 70;
	program.items = {left, right};

	vertical::Exposure exposure = vertical::exposure_of(program, "cam");

	CHECK(exposure.crop.left == 50);
	CHECK(exposure.crop.right == 70);
}

OVERLAY_TEST(HiddenCopyDoesNotWidenTheCrop)
{
	vertical::FactItem shown = item_of("cam");
	vertical::FactItem hidden = item_of("cam", false);
	vertical::ProgramTree program = program_of(shown);

	shown.crop.left = 50;
	program.items = {hidden, shown};

	CHECK(vertical::exposure_of(program, "cam").crop.left == 50);
}

OVERLAY_TEST(FeedUnderACroppedGroupIsNotShown)
{
	vertical::FactItem group = holder_of("group", item_of("screen"));

	group.crop.right = 400;
	group.cuts = true;

	vertical::Exposure exposure = vertical::exposure_of(program_of(group), "screen");

	CHECK(!exposure.shown);
	CHECK(exposure.parent_cut);
}

OVERLAY_TEST(FeedUnderANestedSceneCroppedToBoundsIsNotShown)
{
	vertical::FactItem nested = holder_of("screen-scene", item_of("screen"));

	nested.cuts = true;

	vertical::Exposure exposure = vertical::exposure_of(program_of(holder_of("group", nested)), "screen");

	CHECK(!exposure.shown);
	CHECK(exposure.parent_cut);
}

OVERLAY_TEST(FeedShownElsewhereUncutIsShown)
{
	vertical::FactItem group = holder_of("group", item_of("cam"));
	vertical::ProgramTree program = program_of(group);

	program.items[0].cuts = true;
	program.items.push_back(item_of("cam"));

	CHECK(vertical::exposure_of(program, "cam").shown);
}
