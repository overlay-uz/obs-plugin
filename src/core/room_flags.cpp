/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "room_flags.hpp"

namespace overlay {

namespace {

bool flag_of(const nlohmann::json &given, const char *name)
{
	auto field = given.is_object() ? given.find(name) : given.end();

	return given.is_object() && field != given.end() && field->is_boolean() && field->get<bool>();
}

} // namespace

RoomFlags read_room_flags(const nlohmann::json &given)
{
	RoomFlags flags;

	flags.multistream = flag_of(given, "multistream");
	flags.vertical = flag_of(given, "vertical");
	flags.vertical_preview = flag_of(given, "verticalPreview");
	flags.youtube_canvas = flag_of(given, "youtubeCanvas");

	return flags;
}

nlohmann::json room_flags_json(const RoomFlags &flags)
{
	return {
		{"multistream", flags.multistream},
		{"vertical", flags.vertical},
		{"verticalPreview", flags.vertical_preview},
		{"youtubeCanvas", flags.youtube_canvas},
	};
}

bool starts_allowed(const RoomFlags &flags)
{
	return flags.multistream;
}

bool adds_tools_item(const RoomFlags &flags, bool added)
{
	return flags.multistream && !added;
}

bool dual_shown(const RoomFlags &flags, bool own_and_enabled)
{
	return flags.vertical || own_and_enabled;
}

bool preview_docked(const RoomFlags &flags)
{
	return flags.vertical_preview;
}

bool own_picture_open(const RoomFlags &flags)
{
	return flags.multistream && flags.youtube_canvas;
}

} // namespace overlay
