/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <optional>
#include <string>
#include <vector>

namespace overlay::stream {

/*
 * Цели мультистрима: пределы, адреса и то, что о цели можно показать.
 *
 * Заметки:
 * - Адрес YouTube живёт только здесь, а адрес своей площадки — только `rtmp://` или `rtmps://`, хост
 *   `[a-z0-9.-]` с портом или без, без логина, `#`, пробелов и знаков управления.
 * - Ключ — печатный ASCII без пробелов: он живёт под DPAPI в настройках плагина и в сервисе OBS, и
 *   больше нигде — ни в журнале, ни в кадре.
 */

const char *const STATE_EVENT = "OverlayMultistreamState";
const char *const YOUTUBE_URL = "rtmps://a.rtmps.youtube.com:443/live2";
const char *const TWITCH_AUTO = "auto"; // «Авто» в списке серверов Twitch самого OBS
const size_t TARGETS_LIMIT = 8;
const size_t KEY_LIMIT = 512;
const size_t URL_LIMIT = 512;
const size_t ID_LIMIT = 32;

/* Platform — площадка цели. */
enum class Platform { YouTube, Custom, Twitch };

/* Canvas — холст, чью картинку несёт цель. */
enum class Canvas { Main, Vertical };

/* Target — цель к старту: адрес уже свой у YouTube, ключ открыт из печати на миг старта. */
struct Target {
	std::string id;
	Platform platform = Platform::Custom;
	std::string url;
	std::string key;
	Canvas canvas = Canvas::Main;
	bool own_picture = false; // своя картинка YouTube: холст «Overlay · YouTube» и свой кодировщик
};

/* is_key — печатный ASCII без пробелов, от 1 до 512 байт. */
bool is_key(const std::string &key);

/* is_twitch_key — ключ Twitch: `live_` и знаки `[A-Za-z0-9_]`, как его выдаёт панель Twitch. */
bool is_twitch_key(const std::string &key);

/*
 * is_twitch_server — сервер цели Twitch: `auto` или адрес приёма Twitch (`ingest_platform`).
 *
 * Заметки:
 * - Выход Twitch — сервис `rtmp_common` OBS с этим сервером: «Авто» OBS разрешает так же, как у основного эфира.
 */
bool is_twitch_server(const std::string &server);

/* ServerItem — строка списка серверов Twitch из свойств сервиса OBS: имя и значение. */
struct ServerItem {
	std::string name;
	std::string value;
};

/* twitch_servers — список окна: «Авто» первым (имя пусто — его слово дают слова плагина), затем годные серверы OBS. */
std::vector<ServerItem> twitch_servers(const std::vector<ServerItem> &listed);

/* is_custom_url — адрес своей площадки по правилам выше. */
bool is_custom_url(const std::string &url);

/* is_id — id цели: `^[a-z0-9-]{1,32}$`. */
bool is_id(const std::string &id);

/* host_of — хост адреса цели в нижнем регистре, без порта: его показывает окно. */
std::string host_of(const std::string &url);

/* ingest_of_host — чей приём у хоста (в нижнем регистре): YouTube, Twitch или ничей (Kick, VK, Telegram…). */
std::optional<Platform> ingest_of_host(const std::string &host);

/* ingest_platform — чей приём у адреса RTMP: `ingest_of_host` его хоста. */
std::optional<Platform> ingest_platform(const std::string &url);

/*
 * counted_platform — площадка цели для привязки и тарифа: своя RTMP на приём YouTube или Twitch — та
 * площадка, своя на любой другой адрес — `Custom`.
 *
 * Заметки:
 * - Одно слово на оба правила: и привязка, и тариф (`tier_allows`), и сервер (`ingest` в отчёте) судят
 *   цель по нему, так что своя RTMP на YouTube на Free и нужна привязки, и в тарифе.
 */
Platform counted_platform(Platform platform, const std::string &url);

/* key_hint — последние 4 знака ключа: окно пишет `••••` и их. */
std::string key_hint(const std::string &key);

/* canvas_word — `main` или `vertical`, как на проводе. */
const char *canvas_word(Canvas canvas);

/* platform_word — `youtube` или `custom`, как на проводе. */
const char *platform_word(Platform platform);

/* shown_name — как цель названа стримеру: «YouTube» или хост своей площадки. */
std::string shown_name(const Target &target);

/*
 * codec_fits — примет ли площадка кодек основного выхода (`obs_encoder_get_codec`).
 *
 * Заметки:
 * - YouTube берёт `h264`, `hevc` и `av1` (файл сервисов OBS); своя площадка — их же, а о кодеке не
 *   `h264` панель предупреждает стримера заранее.
 */
bool codec_fits(Platform platform, const std::string &codec);

} // namespace overlay::stream
