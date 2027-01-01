/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "clip_mp4_boxes.hpp"

namespace overlay::clip::mp4 {

const size_t SAMPLES_CAP = 1'000'000; // кадров в дорожке: больше четырёх часов при 60 кадрах в секунду

/* Sample — кадр дорожки: время в её шкале, `shift` — показ минус декодирование, `offset` — место в файле. */
struct Sample {
	long long dts = 0;
	long long shift = 0;
	uint32_t duration = 0;
	uint32_t size = 0;
	uint64_t offset = 0;
	bool key = true;
};

using Samples = std::vector<Sample>;

/*
 * read_samples — таблицы бокса `stbl` → кадры по порядку декодирования; ложь в любой из них — пусто.
 *
 * Заметки:
 * - Число кадров называет `stsz`, и память берётся после того, как это число сошлось с длиной таблицы и с пределом.
 * - Строки таблицы заполняют её бокс ровно, а их суммы равны числу кадров: так пишет ffmpeg, а таблица, которая
 *   спорит с соседней, — испорченный файл.
 */
std::optional<Samples> read_samples(const Boxes &tables, uint64_t file_size);

/* rows_fill — `rows` строк по `width` байтов после `head` байтов заполняют таблицу ровно. */
bool rows_fill(std::string_view table, size_t head, size_t width);

} // namespace overlay::clip::mp4
