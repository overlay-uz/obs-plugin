/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "room_flags.hpp"

#include "testing.hpp"

namespace {

using nlohmann::json;

} // namespace

OVERLAY_TEST(RoomFlagsAreClosedUntilTheServerOpensThem)
{
	overlay::RoomFlags flags = overlay::read_room_flags(json::object());

	CHECK(!flags.multistream);
	CHECK(!flags.vertical);
	CHECK(!flags.vertical_preview);
	CHECK(!overlay::starts_allowed(flags));
}

OVERLAY_TEST(RoomFlagsReadOnlyTrueBooleans)
{
	json given = {
		{"multistream", true},
		{"vertical", "yes"},
		{"extra", true},
	};

	overlay::RoomFlags flags = overlay::read_room_flags(given);

	CHECK(flags.multistream);
	CHECK(!flags.vertical);
	CHECK(!overlay::read_room_flags(json::array()).multistream);
}

OVERLAY_TEST(OpenMultistreamLetsTargetsStart)
{
	overlay::RoomFlags flags;

	flags.multistream = true;

	CHECK(overlay::starts_allowed(flags));
}

OVERLAY_TEST(RoomFlagsReadBackFromTheirJson)
{
	overlay::RoomFlags flags;

	flags.vertical = true;
	flags.vertical_preview = true;

	overlay::RoomFlags read = overlay::read_room_flags(overlay::room_flags_json(flags));

	CHECK(read.vertical);
	CHECK(read.vertical_preview);
	CHECK(!read.multistream);
}

OVERLAY_TEST(DualFormatShowsWithVerticalOrToUndoOurOwn)
{
	overlay::RoomFlags closed;
	overlay::RoomFlags open;

	open.vertical = true;

	CHECK(overlay::dual_shown(open, false));
	CHECK(overlay::dual_shown(closed, true));
	CHECK(!overlay::dual_shown(closed, false));
}

OVERLAY_TEST(ToolsItemIsAddedOnceForAnOpenRoom)
{
	overlay::RoomFlags closed;
	overlay::RoomFlags open;

	open.multistream = true;

	CHECK(!overlay::adds_tools_item(closed, false));
	CHECK(overlay::adds_tools_item(open, false));
	CHECK(!overlay::adds_tools_item(open, true));
}

OVERLAY_TEST(PreviewDockStandsOnlyForAnOpenPreviewFlag)
{
	overlay::RoomFlags vertical_only;
	overlay::RoomFlags preview = overlay::read_room_flags({{"verticalPreview", true}});

	vertical_only.vertical = true;

	CHECK(overlay::preview_docked(preview));
	CHECK(!overlay::preview_docked(vertical_only));
	CHECK(!overlay::preview_docked(overlay::read_room_flags({{"verticalPreview", 1}})));
}

OVERLAY_TEST(TheOwnYoutubePictureOpensOnlyWithMultistream)
{
	overlay::RoomFlags flags = overlay::read_room_flags({{"youtubeCanvas", true}});

	CHECK(flags.youtube_canvas);
	CHECK(!overlay::own_picture_open(flags));

	flags.multistream = true;

	CHECK(overlay::own_picture_open(flags));
	CHECK(overlay::room_flags_json(flags)["youtubeCanvas"] == true);
	CHECK(!overlay::read_room_flags(nlohmann::json::object()).youtube_canvas);
}
