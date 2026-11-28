/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <string>
#include <vector>

#include "target_seal.hpp"

namespace overlay::stream {

/*
 * Цели мультистрима на проводе: разбор `OverlayMultistreamConfirm`, `…Start` и `…Stop`, их пределы
 * и то, что окно подтверждения показывает стримеру.
 *
 * Заметки:
 * - Адрес YouTube живёт только здесь: сервер присылает площадку, а не адрес, и подменить его не
 *   может. Адрес своей площадки — только `rtmp://` или `rtmps://` без логина, пробелов и знаков
 *   управления.
 * - Ключ — печатный ASCII без пробелов: он уходит в сервис OBS и больше никуда, ни в журнал, ни в
 *   ответ.
 */

const char *const CONFIRM_REQUEST = "OverlayMultistreamConfirm";
const char *const START_REQUEST = "OverlayMultistreamStart";
const char *const STOP_REQUEST = "OverlayMultistreamStop";
const char *const FORGET_REQUEST = "OverlayMultistreamForget";
const char *const CONFIRMED_EVENT = "OverlayMultistreamConfirmed";
const char *const STATE_EVENT = "OverlayMultistreamState";
const char *const YOUTUBE_URL = "rtmps://a.rtmps.youtube.com:443/live2";
const size_t TARGETS_LIMIT = 4;
const size_t KEY_LIMIT = 512;
const size_t URL_LIMIT = 512;
const size_t ID_LIMIT = 32;
const int STREAM_NOT_RUNNING = 503; // obs-websocket: StreamNotRunning — основного эфира нет
const int ASKING_ALREADY = 604;     // obs-websocket: InvalidResourceState — окно уже открыто

/* Platform — площадка цели. */
enum class Platform { YouTube, Custom };

/* Canvas — холст, чью картинку несёт цель. */
enum class Canvas { Main, Vertical };

/* Target — разобранная цель: адрес уже свой у YouTube. */
struct Target {
	std::string id;
	Platform platform = Platform::Custom;
	std::string url;
	std::string key;
	Canvas canvas = Canvas::Main;
};

/* Confirm — разобранный `OverlayMultistreamConfirm` или слова отказа (903). */
struct Confirm {
	Target target;
	std::string refusal;
};

/* Start — разобранный `OverlayMultistreamStart` или слова отказа (903). */
struct Start {
	std::vector<Target> targets;
	std::string refusal;
};

/* Stop — разобранный `OverlayMultistreamStop`: `all` — без `ids`, гасить все. */
struct Stop {
	bool all = true;
	std::vector<std::string> ids;
	std::string refusal;
};

/* parse_confirm — `{id, platform, url?, key, canvas}`. */
Confirm parse_confirm(const std::string &data);

/* parse_forget — `{platform, url?, key, canvas}`: какой отпечаток забыть; id не нужен. */
Confirm parse_forget(const std::string &data);

/* parse_start — `{targets: [{id, platform, url?, key, canvas}]}`: от одной до четырёх, id не повторяются. */
Start parse_start(const std::string &data);

/* parse_stop — `{ids?: [id]}`. */
Stop parse_stop(const std::string &data);

/* is_id — id цели: `^[a-z0-9-]{1,32}$`. */
bool is_id(const std::string &id);

/* host_of — хост адреса цели в нижнем регистре, без порта: его показывает окно. */
std::string host_of(const std::string &url);

/* key_hint — последние 4 знака ключа: окно пишет `••••` и их. */
std::string key_hint(const std::string &key);

/* canvas_word — `main` или `vertical`, как на проводе. */
const char *canvas_word(Canvas canvas);

/* print_of — что скрепляет отпечаток этой цели. */
target_seal::PrintOf print_of(const Target &target);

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
