/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace overlay {

/*
 * Снимок камеры для сервера: не кадр, а 144 числа яркости (16×9, 8 бит).
 *
 * Заметки:
 * - Сервер видит только, есть ли картинка; из этого не прочесть ни экран, ни лицо.
 * - Источник рисуется в 64×36 и усредняется по клеткам: точечная выборка дала бы шум.
 */

const int LUMA_WIDTH = 16;
const int LUMA_HEIGHT = 9;
const size_t LUMA_BYTES = 144;

/* Pixels — кадр RGBA: первый байт, размеры и шаг строки в байтах. */
struct Pixels {
	const uint8_t *data = nullptr;
	int width = 0;
	int height = 0;
	int line_size = 0;
};

/* luma_digest — кадр → 144 байта яркости (Rec. 601), слева направо, сверху вниз; пусто — нет кадра. */
std::string luma_digest(const Pixels &pixels);

/* luma_answer — данные ответа `OverlayCameraShot`: `{width, height, luma}`, `luma` — base64. */
std::string luma_answer(const std::string &digest);

/* ShotSource — что OBS знает об источнике снимка: есть ли он, его вид, показан ли он и есть ли картинка. */
struct ShotSource {
	bool found = false;
	std::string kind;
	bool showing = false;
	bool has_picture = false;
};

/* ShotVerdict — можно ли снимать: код 0 — да, иначе код ответа и слова о нём. */
struct ShotVerdict {
	int code = 0;
	const char *comment = "";
};

/*
 * is_camera_kind — вид источника камеры: захват DirectShow, V4L2 или AVFoundation, карта Blackmagic
 * (`decklink-input`) или поток NDI (`ndi_source`).
 *
 * Заметки:
 * - Камера внутри группы судится по своему виду, не по группе: сервер просит снимок самого источника.
 */
bool is_camera_kind(const std::string &kind);

/*
 * shot_verdict — снимать ли источник для `OverlayCameraShot`.
 *
 * Заметки:
 * - Только камера (`is_camera_kind`): снимок другого источника (окно, экран, браузер) был бы его
 *   отпечатком, а сервер просит только камеру. Другой вид — 903.
 * - Только показанный источник: снимок не будит скрытый (`obs_source_inc_showing` включил бы камеру,
 *   которую стример выключил), такой отвечает 702.
 */
ShotVerdict shot_verdict(const ShotSource &source);

} // namespace overlay
