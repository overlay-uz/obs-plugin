/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "stream_target.hpp"

namespace overlay {

/*
 * Флаги комнаты для плагина: что из нового стример уже может видеть (`OverlayRoomFlags`).
 *
 * Заметки:
 * - Новое поведение стоит за флагом комнаты (правило корня «Room flags»): пока сервер не открыл
 *   `multistream`, кнопки «Мультистрим и вертикаль» в «Управлении» нет и цели не стартуют; без `vertical` нет двойного формата,
 *   без `vertical-preview` — дока «Вертикаль», без `youtube-canvas` — своей картинки YouTube и её дока.
 * - Флаги лежат в `config.json` и переживают перезапуск: открытая комната стартует свои цели и без
 *   связи с сервером. Отвязка их закрывает.
 * - `platforms` — площадки тарифа: цель вне них не стартует с эфиром, а идущая доживает эфир.
 */

const char *const ROOM_FLAGS_REQUEST = "OverlayRoomFlags";

/* RoomFlags — флаги комнаты; нет поля или оно не флаг — закрыто. */
struct RoomFlags {
	bool multistream = false;
	bool vertical = false;
	bool vertical_preview = false;                     // `verticalPreview`: док «overlay.uz · Вертикаль»
	bool youtube_canvas = false;                       // `youtubeCanvas`: своя картинка для YouTube и её док
	bool look_obs = false;                             // `lookObs`: части оформления в OBS (`OverlayLook`)
	bool background_rest = false;                      // `backgroundRest`: слежка «Фон под игрой» (`CoverWatch`)
	bool obs_clips = false;                            // `obsClips`: клипы из OBS (`Clips`)
	std::optional<std::vector<std::string>> platforms; // площадки тарифа (`twitch`, `youtube`…); нет — любые
	bool platforms_malformed = false; // поле есть, но не null и не список слов с `twitch` или `youtube`: любые
};

/*
 * read_room_flags — флаги из объекта; чужие поля не читаются.
 *
 * Заметки:
 * - `platforms` нет или null — любые площадки: сервер прошлой сборки поля не шлёт. Кривое поле
 *   (не список, пустой список, не слово в нём, ни `twitch`, ни `youtube`) — тоже любые: Twitch и YouTube
 *   не запираются ошибкой.
 */
RoomFlags read_room_flags(const nlohmann::json &given);

/* room_flags_json — флаги для `config.json`. */
nlohmann::json room_flags_json(const RoomFlags &flags);

/* starts_allowed — стартуют ли цели: только в комнате с открытым `multistream`. */
bool starts_allowed(const RoomFlags &flags);

/*
 * tier_allows — в тарифе ли комнаты площадка: её слово (`twitch`, `youtube`, `custom`) в `platforms`,
 * или площадки любые.
 *
 * Заметки:
 * - Площадка цели здесь — `stream::counted_platform`, та же, что у привязки: своя RTMP на приём YouTube
 *   — YouTube, на другой адрес — `custom`.
 */
bool tier_allows(const RoomFlags &flags, stream::Platform platform);

/*
 * dual_shown — виден ли двойной формат в окне: при открытом `vertical`, а без него — только чтобы
 * выключить то, что плагин сам включил.
 */
bool dual_shown(const RoomFlags &flags, bool own_and_enabled);

/*
 * adds_tools_item — пора ли поставить пункт «Сервис» → «overlay.uz: мультистрим и вертикаль»: при открытом `multistream`,
 * один раз за запуск OBS.
 *
 * Заметки:
 * - Убрать пункт у OBS нечем: закрытая потом комната оставляет его, и он ничего не открывает.
 */
bool adds_tools_item(const RoomFlags &flags, bool added);

/* preview_docked — есть ли док «overlay.uz · Вертикаль»: только при открытом `vertical-preview`. */
bool preview_docked(const RoomFlags &flags);

/*
 * own_picture_open — есть ли своя картинка для YouTube: галочка в окне, холст «Overlay · YouTube» и его
 * док — только при открытом `youtube-canvas` вместе с `multistream`.
 */
bool own_picture_open(const RoomFlags &flags);

} // namespace overlay
