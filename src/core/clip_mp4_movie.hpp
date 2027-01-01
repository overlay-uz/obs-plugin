/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "clip_mp4_tables.hpp"

namespace overlay::clip::mp4 {

const uint32_t SCALE_CAP = 10'000'000; // быстрее часов дорожки не бывает: произведения шкал не переполняют 64 бита
const long long DAY_SECONDS = 86'400;  // длиннее дорожки не бывает

const long long SHIFT_CAP = 1 << 29; // дальше показ от декодирования не отходит: сумма двух сдвигов — в 32 битах

/* Track — дорожка исходника; показ кадра от начала файла — `at_of`, в шкале дорожки. */
struct Track {
	std::string kind;        // vide, soun
	std::string description; // содержимое stsd, байт в байт
	std::string look;        // хвост tkhd: слой, громкость, матрица, размеры
	std::string language;    // два байта языка из mdhd
	uint32_t flags = 0;
	uint32_t scale = 0;
	long long origin = 0; // такт показа, который стоит в начале файла
	long long end = 0;    // конец показа от начала файла
	Samples samples;
};

/* Movie — первая дорожка картинки и первая дорожка звука; звука может не быть. */
struct Movie {
	Track video;
	std::optional<Track> sound;
};

/* at_of — когда кадр показан: такты дорожки от начала файла. */
long long at_of(const Track &track, const Sample &sample);

/* rescale — время из одной шкалы в другую, к ближайшему такту. */
long long rescale(long long ticks, long long from, long long to);

/*
 * read_movie — содержимое `moov` → дорожки; ложь, нет картинки или в ней нет кадров — пусто.
 *
 * Заметки:
 * - Список правок понимается один: пустые правки впереди и одна обычная за ними, как пишет ffmpeg.
 * - Время каждого кадра лежит в пределах суток и 32 бит, сдвиг показа — в `SHIFT_CAP`: дальше их умножают на шкалы и
 *   пишут в таблицы без проверок.
 */
std::optional<Movie> read_movie(std::string_view moov, uint64_t file_size);

} // namespace overlay::clip::mp4
