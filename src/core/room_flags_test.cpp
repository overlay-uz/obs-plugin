/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "room_flags.hpp"

#include "testing.hpp"

namespace {

using nlohmann::json;
using overlay::stream::Platform;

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

OVERLAY_TEST(TheLookPartsFlagIsClosedUnlessTrue)
{
	overlay::RoomFlags open = overlay::read_room_flags({{"lookObs", true}});

	CHECK(open.look_obs);
	CHECK(overlay::room_flags_json(open)["lookObs"] == true);
	CHECK(!overlay::read_room_flags(nlohmann::json::object()).look_obs);
	CHECK(!overlay::read_room_flags({{"lookObs", "true"}}).look_obs);
}

OVERLAY_TEST(TheBackgroundRestFlagIsClosedUnlessTrue)
{
	overlay::RoomFlags open = overlay::read_room_flags({{"backgroundRest", true}});

	CHECK(open.background_rest);
	CHECK(overlay::room_flags_json(open)["backgroundRest"] == true);
	CHECK(!overlay::read_room_flags(nlohmann::json::object()).background_rest);
	CHECK(!overlay::read_room_flags({{"backgroundRest", "true"}}).background_rest);
}

OVERLAY_TEST(TheObsClipsFlagIsClosedUnlessTrue)
{
	overlay::RoomFlags open = overlay::read_room_flags({{"obsClips", true}});

	CHECK(open.obs_clips);
	CHECK(overlay::room_flags_json(open)["obsClips"] == true);
	CHECK(!overlay::read_room_flags(nlohmann::json::object()).obs_clips);
	CHECK(!overlay::read_room_flags({{"obsClips", "true"}}).obs_clips);
}

OVERLAY_TEST(MissingOrNullPlatformsAllowEveryPlatform)
{
	overlay::RoomFlags missing = overlay::read_room_flags({{"multistream", true}});
	overlay::RoomFlags null = overlay::read_room_flags({{"multistream", true}, {"platforms", nullptr}});

	CHECK(!missing.platforms.has_value());
	CHECK(!null.platforms.has_value());
	CHECK(!missing.platforms_malformed);
	CHECK(!null.platforms_malformed);
	CHECK(overlay::tier_allows(missing, Platform::Custom));
	CHECK(overlay::tier_allows(null, Platform::Custom));
}

OVERLAY_TEST(TheTiersListLocksOnlyPlatformsOutsideIt)
{
	overlay::RoomFlags free = overlay::read_room_flags({{"platforms", json::array({"twitch", "youtube"})}});

	CHECK(overlay::tier_allows(free, Platform::Twitch));
	CHECK(overlay::tier_allows(free, Platform::YouTube));
	CHECK(!overlay::tier_allows(free, Platform::Custom));
}

OVERLAY_TEST(AnEmptyOrMalformedListLocksNothing)
{
	std::vector<json> broken = {
		json::array(),         "twitch", 7, json::object(), json::array({"twitch", 1}), json::array({"Twitch"}),
		json::array({"kick"}),
	};

	for (const json &platforms : broken) {
		overlay::RoomFlags flags = overlay::read_room_flags({{"platforms", platforms}});

		CHECK(flags.platforms_malformed);
		CHECK(overlay::tier_allows(flags, Platform::Twitch));
		CHECK(overlay::tier_allows(flags, Platform::YouTube));
		CHECK(overlay::tier_allows(flags, Platform::Custom));
	}
}

OVERLAY_TEST(ThePlatformsListReadsBackFromItsJson)
{
	overlay::RoomFlags free = overlay::read_room_flags({{"platforms", json::array({"twitch", "youtube"})}});
	overlay::RoomFlags any;

	overlay::RoomFlags free_read = overlay::read_room_flags(overlay::room_flags_json(free));
	overlay::RoomFlags any_read = overlay::read_room_flags(overlay::room_flags_json(any));

	CHECK(!overlay::tier_allows(free_read, Platform::Custom));
	CHECK(overlay::tier_allows(free_read, Platform::Twitch));
	CHECK(!any_read.platforms.has_value());
	CHECK(!any_read.platforms_malformed);
}
