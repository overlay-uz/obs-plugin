/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "local_targets.hpp"
#include "stream_target.hpp"

namespace overlay {

/*
 * Площадки, привязанные к аккаунту в панели (`OverlayRoomLinks`), и правило мультистрима: цель на YouTube
 * или Twitch — только с привязанной площадкой.
 *
 * Заметки:
 * - Без привязки чат, Super Chat и подписки площадки не дойдут до оверлея: стример отрезал бы себя от
 *   продукта. Своя RTMP на приём YouTube или Twitch — та же площадка.
 * - Связи лежат в `config.json`, как флаги: нет поля — не привязана, отвязка устройства их стирает.
 */

const char *const ROOM_LINKS_REQUEST = "OverlayRoomLinks";

/* RoomLinks — какие площадки привязаны к аккаунту. */
struct RoomLinks {
	bool twitch = false;
	bool youtube = false;
};

/* read_room_links — связи из объекта; нет поля или оно не `true` — не привязана. */
RoomLinks read_room_links(const nlohmann::json &given);

/* room_links_json — связи для `config.json`. */
nlohmann::json room_links_json(const RoomLinks &links);

/* ingest_platform — чей приём у адреса RTMP: YouTube, Twitch или ничей (Kick, VK, Telegram…). */
std::optional<stream::Platform> ingest_platform(const std::string &url);

/* needed_link — какую площадку нужно привязать для цели; свободной цели — ничего. */
std::optional<stream::Platform> needed_link(stream::Platform platform, const std::string &url);

/* missing_link — площадка, которой цели не хватает привязки; всё есть — ничего. */
std::optional<stream::Platform> missing_link(stream::Platform platform, const std::string &url, const RoomLinks &links);

/* live_unlinked — площадка идущей цели без привязки (она стартовала до отвязки); таких нет — ничего. */
std::optional<stream::Platform> live_unlinked(const std::vector<local::Row> &rows);

/* DashboardPage — страница панели, куда ведёт кнопка плагина. */
enum class DashboardPage { Connections, Dock, VerticalLayouts };

/*
 * dashboard_url — адрес страницы панели на хосте сервера из настроек; кривой адрес сервера — пусто.
 *
 * Заметки:
 * - Адрес строит сам плагин из своего хоста и постоянного пути: сервер его не присылает.
 */
std::string dashboard_url(const std::string &server, DashboardPage page);

} // namespace overlay
