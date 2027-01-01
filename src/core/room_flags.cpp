/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "room_flags.hpp"

#include <algorithm>

namespace overlay {

namespace {

bool flag_of(const nlohmann::json &given, const char *name)
{
	auto field = given.is_object() ? given.find(name) : given.end();

	return given.is_object() && field != given.end() && field->is_boolean() && field->get<bool>();
}

/* names_base — есть ли в списке слово `twitch` или `youtube`: тариф без них не бывает. */
bool names_base(const nlohmann::json &list)
{
	return std::any_of(list.begin(), list.end(), [](const nlohmann::json &item) {
		return item == stream::platform_word(stream::Platform::Twitch) ||
		       item == stream::platform_word(stream::Platform::YouTube);
	});
}

/*
 * read_platforms — `platforms` в флаги: список слов; нет поля или null — любые, кривое — любые с пометкой.
 *
 * Заметки:
 * - Список без `twitch` и `youtube` (`["Twitch"]`, `["kick"]`) — кривой: чужое слово не запирает всё.
 */
void read_platforms(const nlohmann::json &given, RoomFlags &flags)
{
	auto field = given.is_object() ? given.find("platforms") : given.end();

	if (!given.is_object() || field == given.end() || field->is_null()) {
		return;
	}

	bool words =
		field->is_array() && !field->empty() &&
		std::all_of(field->begin(), field->end(), [](const nlohmann::json &item) { return item.is_string(); });

	if (!words || !names_base(*field)) {
		flags.platforms_malformed = true;

		return;
	}

	flags.platforms = field->get<std::vector<std::string>>();
}

} // namespace

RoomFlags read_room_flags(const nlohmann::json &given)
{
	RoomFlags flags;

	flags.multistream = flag_of(given, "multistream");
	flags.vertical = flag_of(given, "vertical");
	flags.vertical_preview = flag_of(given, "verticalPreview");
	flags.youtube_canvas = flag_of(given, "youtubeCanvas");
	flags.look_obs = flag_of(given, "lookObs");
	flags.background_rest = flag_of(given, "backgroundRest");
	flags.obs_clips = flag_of(given, "obsClips");
	read_platforms(given, flags);

	return flags;
}

nlohmann::json room_flags_json(const RoomFlags &flags)
{
	return {
		{"multistream", flags.multistream},
		{"vertical", flags.vertical},
		{"verticalPreview", flags.vertical_preview},
		{"youtubeCanvas", flags.youtube_canvas},
		{"lookObs", flags.look_obs},
		{"backgroundRest", flags.background_rest},
		{"obsClips", flags.obs_clips},
		{"platforms", flags.platforms.has_value() ? nlohmann::json(*flags.platforms) : nlohmann::json()},
	};
}

bool starts_allowed(const RoomFlags &flags)
{
	return flags.multistream;
}

bool tier_allows(const RoomFlags &flags, stream::Platform platform)
{
	if (!flags.platforms.has_value()) {
		return true;
	}

	const std::vector<std::string> &allowed = *flags.platforms;

	return std::find(allowed.begin(), allowed.end(), stream::platform_word(platform)) != allowed.end();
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
