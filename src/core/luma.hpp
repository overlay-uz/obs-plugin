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

} // namespace overlay
