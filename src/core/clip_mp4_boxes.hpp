/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace overlay::clip::mp4 {

const size_t BOX_HEAD = 8;       // размер и имя
const size_t WIDE_BOX_HEAD = 16; // и 64-битный размер, когда в поле размера 1
const size_t BOXES_CAP = 1024;   // боксов на одном уровне: у файла OBS их меньше десятка

/* BoxHead — заголовок бокса: имя, длина заголовка, длина вместе с ним. */
struct BoxHead {
	std::string name;
	uint64_t head = 0;
	uint64_t size = 0;
};

/* Box — бокс внутри прочитанного `moov`: имя и содержимое. */
struct Box {
	std::string_view name;
	std::string_view body;
};

using Boxes = std::vector<Box>;

/*
 * Боксы MP4 (ISO 14496-12): разбор без доверия к размерам и сборка.
 *
 * Заметки:
 * - Размер бокса проверяется по месту, что ему осталось: бокс больше родителя, короче своего заголовка или с размером
 *   «до конца» внутри родителя — ложь, весь файл не читается.
 */

/* number_at — число из `width` байтов, старший первым; за концом байтов — 0. */
uint64_t number_at(std::string_view bytes, size_t at, size_t width);

/* read_head — заголовок из первых байтов бокса, которому осталось `room`; ложный размер — пусто. */
std::optional<BoxHead> read_head(std::string_view bytes, uint64_t room);

/* split — боксы участка подряд; хвост, который ими не заполнен, — пусто. */
std::optional<Boxes> split(std::string_view bytes);

/* body_of — содержимое первого бокса с этим именем; нет такого — пусто. */
std::optional<std::string_view> body_of(const Boxes &boxes, std::string_view name);

/* number — `width` байтов числа, старший первым. */
std::string number(uint64_t value, size_t width = 4);

std::string box(std::string_view name, std::string_view body);

} // namespace overlay::clip::mp4
