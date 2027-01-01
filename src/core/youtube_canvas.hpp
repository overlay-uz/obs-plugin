/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "url.hpp"

namespace overlay::youtube {

/*
 * Своя картинка для YouTube без OBS: какие наши страницы получают близнеца с `out=youtube`, какие
 * сцены копируются в двойника, годится ли кодировщик и что уходит на сервер.
 *
 * Заметки:
 * - Двойник — копия сцены программы, где меняются только наши браузеры: игра, камера и всё прочее —
 *   те же источники стримера. Группу OBS не копирует, поэтому наш браузер в группе — `partial`.
 * - Своя картинка — только на кодировании видеокартой: x264 второй раз съел бы процессор игры.
 */

const char *const CANVAS_NAME = "Overlay · YouTube";
const char *const TWIN_PREFIX = "Overlay · YouTube · "; // имя частной копии: префикс и имя оригинала
const char *const TRANSITION_NAME = "Overlay · YouTube · Переход";
const char *const OUT_WORD = "youtube";
const size_t TWINS_LIMIT = 8;        // близнецов-браузеров в двойнике
const int DEPTH_LIMIT = 8;           // вложенных сцен на пути к нашему браузеру
const int NVENC_SESSIONS_LIMIT = 11; // идущих кодировщиков NVENC, при которых второе не берётся: их 12 на систему

/* Refusal — почему своя картинка уступила общей; `None` — не уступила. */
enum class Refusal { None, Software, Scaling, Sessions, Encoder, Canvas };

/* refusal_word — `software`, `scaling`, `sessions`, `encoder`, `canvas`; `None` — пусто. */
const char *refusal_word(Refusal refusal);

/* Picture — своя картинка цели: не заказана, идёт своя или уступила общей. */
enum class Picture { None, Own, Fallback };

/* picture_word — `own`, `fallback`; `None` — пусто. */
const char *picture_word(Picture picture);

/* is_hardware — кодирует ли видеокарта: NVENC, Intel QSV, AMD AMF, Apple VideoToolbox — по id кодировщика OBS. */
bool is_hardware(const std::string &encoder_id);

/*
 * is_hardware_setting — видеокарта ли кодировщик из профиля OBS, пока выхода эфира нет: id расширенного
 * режима или слово простого (`nvenc`, `qsv`, `amd`, `apple_h264`…).
 */
bool is_hardware_setting(const std::string &setting);

/* is_nvenc — кодировщик NVENC: их сессии считаются. */
bool is_nvenc(const std::string &encoder_id);

/* PictureFacts — что известно о своей картинке перед стартом цели. */
struct PictureFacts {
	bool hardware = true;    // кодировщик основного выхода — видеокарта
	bool scaled = false;     // и он масштабирует вывод сам (GPU): своему кодировщику этого не дать
	bool nvenc = false;      // и он NVENC
	int nvenc_active = 0;    // идущих кодировщиков NVENC сейчас
	bool video_ready = true; // у холста «Overlay · YouTube» есть видео основного размера
};

/*
 * picture_refusal — уступит ли своя картинка общей и почему; проверки — по порядку важности.
 *
 * Заметки:
 * - Масштаб вывода основного кодировщика («Масштабировать вывод», дорожка улучшенного вещания меньше
 *   холста) своему не даётся: libobs строит под него смесь на виде холста и не освобождает её, если
 *   кодировщик отказал, — удаление холста роняло бы OBS. Позже — холст сразу в размер масштаба.
 */
Refusal picture_refusal(const PictureFacts &facts);

/* twins_page — получает ли браузер близнеца: наш хост, страница-сцена или виджет, кроме фона. */
bool twins_page(const std::string &url, const AppOrigin &origin);

/* twin_url — адрес близнеца: тот же, а `out` — `youtube`; прочие части запроса и ключ остаются. */
std::string twin_url(const std::string &url);

/* Kind — что стоит элементом сцены. */
enum class Kind { Other, Browser, Scene, Group };

/* Node — источник в дереве сцены программы: вид, uuid, адрес браузера, элементы сцены или группы. */
struct Node {
	Kind kind = Kind::Other;
	std::string uuid;
	std::string url;
	std::vector<Node> children;
};

/* TwinPlan — что делает двойник: близнецы браузеров и копии сцен по uuid; `partial` — не все наши страницы. */
struct TwinPlan {
	std::vector<std::string> browsers;
	std::vector<std::string> scenes;
	bool partial = false;
};

/*
 * plan_twin — план двойника: каждая сцена на пути к нашему браузеру копируется, браузер получает
 * близнеца; без наших браузеров план пуст, и холст показывает саму сцену программы.
 *
 * Заметки:
 * - Наш браузер в группе, глубже `DEPTH_LIMIT` или сверх `TWINS_LIMIT` остаётся общим: `partial`.
 */
TwinPlan plan_twin(const Node &program, const AppOrigin &origin);

/* plan_signature — план строкой для сверки: другой план — двойник собирается заново. */
std::string plan_signature(const TwinPlan &plan);

/* VideoFacts — видео холста по `obs_video_info`: размеры, кадры и цвет. */
struct VideoFacts {
	uint32_t base_width = 0;
	uint32_t base_height = 0;
	uint32_t output_width = 0;
	uint32_t output_height = 0;
	uint32_t fps_num = 0;
	uint32_t fps_den = 0;
	int format = 0;
	int colorspace = 0;
	int range = 0;
};

/* same_video — то же ли видео у холста, что у основного: иначе холст создаётся заново вне эфира. */
bool same_video(const VideoFacts &canvas, const VideoFacts &main);

/* CanvasFacts — холст своей картинки для отчёта: есть ли он с видео и весь ли двойник. */
struct CanvasFacts {
	bool ready = false;
	bool partial = false;
};

/* canvas_word — `none`, `ready` или `partial` для `youtubeCanvas.state` отчёта. */
const char *canvas_word(const CanvasFacts &facts);

/* CopyStep — что делать с частной копией перехода OBS в канале холста: оставить, снять заново или ждать. */
enum class CopyStep { Keep, Swap, Wait };

/*
 * copy_step — по метке перехода OBS (uuid и настройки) и метке, с которой снята копия.
 *
 * Заметки:
 * - Другая метка — другой переход или новые настройки (файл стингера оформления, его снятие): копия снимается заново,
 *   но не посреди своего перехода (`copy_running`) — он оборвался бы на картинке YouTube.
 */
CopyStep copy_step(const std::string &mark, const std::string &copied, bool copy_running);

} // namespace overlay::youtube
