/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "clip_mp4.hpp"
#include "clip_mp4_movie.hpp"

namespace overlay::clip::mp4 {

/* Chunk — подряд лежащие кадры одной дорожки: сколько их и место от начала данных клипа. */
struct Chunk {
	size_t samples = 0;
	uint64_t offset = 0;
};

/* Part — дорожка клипа: кадры со своими сдвигами и правка, которая ставит её на место. */
struct Part {
	const Track *track = nullptr;
	Samples samples;
	long long media = 0;  // первый показанный такт дорожки
	long long empty = 0;  // пустота впереди, в шкале фильма
	long long length = 0; // показ, в шкале фильма
	std::vector<Chunk> chunks;
};

/* Range — кусок исходника, который копируется подряд. */
struct Range {
	uint64_t offset = 0;
	uint64_t size = 0;
};

/* Plan — весь клип до записи; `reason` не пуст (format, empty) — резать нечего. */
struct Plan {
	std::string reason;
	long long ms = 0;
	uint32_t scale = 0; // шкала фильма
	std::vector<Part> parts;
	std::vector<Range> ranges;
	uint64_t bytes = 0; // данных клипа
};

/*
 * plan_of — окно дорожек → что взять, что показать и что скопировать.
 *
 * Заметки:
 * - Шкала фильма кратна шкале картинки: конец последнего кадра в правке точен, скрытый кадр за ним не покажется.
 * - Кадры после ключевого, которые показаны раньше него, не берутся: они опираются на прошлую группу.
 * - Кадр звука перед началом берётся и прячется правкой: AAC собирает кадр из него и соседа.
 */
Plan plan_of(const Movie &movie, const Window &window);

} // namespace overlay::clip::mp4
