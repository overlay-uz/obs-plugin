/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <string>
#include <vector>

#include "dock_ids.hpp"
#include "local_targets.hpp"
#include "look_parts.hpp"
#include "room_flags.hpp"
#include "room_links.hpp"
#include "overlay.hpp"
#include "safe_zones.hpp"

namespace overlay {

/*
 * Настройки плагина из файла `config.json` в папке настроек плагина OBS
 * (`%APPDATA%\\obs-studio\\plugin_config\\overlay-uz\\config.json`).
 *
 * Заметки:
 * - Файл пишет и сам плагин (вход микрофона, токен, доки); чужие поля он сохраняет.
 * - `token` — токен устройства, запечатанный DPAPI (base64). Адреса дока в файле нет: в нём ключ
 *   дока, а сервер шлёт его после каждого hello.
 * - Поле не того вида берёт умолчание, незнакомое поле (`dock` сборок до 0.4) остаётся как есть.
 */

const char *const DEFAULT_SERVER = "wss://app.overlay.uz/ws";

/* Config — настройки плагина. */
struct Config {
	std::string server = DEFAULT_SERVER;
	MicTarget mic;
	std::string token;
	std::vector<dock::DockInfo> docks;            // доки, которые сервер добавил к вшитым
	std::vector<std::string> placed;              // доки, уже показанные по умолчанию один раз
	bool cues = true;                             // свой переключатель сигналов дока
	std::vector<local::StoredTarget> targets;     // площадки мультистрима из окна, ключи под DPAPI
	RoomFlags room_flags;                         // что сервер открыл комнате; отвязка закрывает
	RoomLinks room_links;                         // площадки, привязанные в панели; отвязка стирает
	zones::Pick preview_zones = zones::Pick::Off; // зоны площадок над картинкой дока «Вертикаль»
	look::Own look_own;                           // своё в OBS от частей оформления: стингер и фильтр камеры
};

/* ConfigRead — прочитанные настройки и слова о том, что в файле не так (пусто — всё так). */
struct ConfigRead {
	Config config;
	std::string problem;
};

/*
 * is_allowed_server — адрес сервера, который плагин берёт из файла: `wss://`, а `ws://` — только на
 * 127.0.0.1, если `plain_anywhere` ложно.
 *
 * Заметки:
 * - С сервера на `ws://` плагин берёт и страницы `http://` (`AppOrigin`): чужой хост без TLS открыл бы
 *   в OBS подменённый док. Сборка для разработки (`OVERLAY_PLAIN_SERVER`) берёт `ws://` на любом хосте.
 */
bool is_allowed_server(const std::string &url, bool plain_anywhere);

/* take_pairing — привязка из `from` целиком: токен, флаги комнаты и площадки, привязанные в панели. */
void take_pairing(Config &config, const Config &from);

/* forget_pairing — отвязка: токена нет, флаги комнаты закрыты; цели и их ключи остаются стримеру. */
void forget_pairing(Config &config);

/* parse_config — текст файла → настройки. */
ConfigRead parse_config(const std::string &text);

/* default_config_text — текст файла с умолчаниями, для первого запуска. */
std::string default_config_text();

/* config_text — настройки поверх старого текста файла: чужие поля остаются. */
std::string config_text(const std::string &old_text, const Config &config);

/*
 * where — адрес сервера для журнала: схема, хост и порт.
 *
 * Заметки:
 * - Путь, запрос и логин с паролем до `@` в журнал не идут: там может оказаться секрет.
 */
std::string where(const std::string &url);

} // namespace overlay
