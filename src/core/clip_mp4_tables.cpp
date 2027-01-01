/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "clip_mp4_tables.hpp"

namespace overlay::clip::mp4 {

namespace {

const size_t TABLE_HEAD = 8;  // версия с флагами и число строк
const size_t SIZES_HEAD = 12; // у stsz между ними общий размер
const size_t RUN = 8;
const size_t CHUNK_RUN = 12;

/* read_sizes — `stsz`: число кадров и размер каждого. */
bool read_sizes(const Boxes &tables, Samples &samples)
{
	std::optional<std::string_view> table = body_of(tables, "stsz");

	if (!table.has_value() || table->size() < SIZES_HEAD) {
		return false;
	}

	uint32_t same = static_cast<uint32_t>(number_at(*table, 4, 4));
	uint64_t count = number_at(*table, 8, 4);
	bool fills = same > 0 ? table->size() == SIZES_HEAD : rows_fill(*table, SIZES_HEAD, 4);

	if (!fills || count > SAMPLES_CAP) {
		return false;
	}

	samples.resize(static_cast<size_t>(count));

	for (size_t i = 0; i < samples.size(); i++) {
		samples[i].size = same > 0 ? same : static_cast<uint32_t>(number_at(*table, SIZES_HEAD + i * 4, 4));
	}

	return true;
}

/* each_run — раздаёт кадрам значения строк «столько-то подряд»; сумма не равна числу кадров — false. */
template<typename Give> bool each_run(std::string_view table, size_t samples, Give give)
{
	if (!rows_fill(table, TABLE_HEAD, RUN)) {
		return false;
	}

	size_t index = 0;

	for (size_t at = TABLE_HEAD; at < table.size(); at += RUN) {
		uint64_t count = number_at(table, at, 4);
		uint32_t value = static_cast<uint32_t>(number_at(table, at + 4, 4));

		if (count > samples - index) {
			return false;
		}

		for (uint64_t i = 0; i < count; i++) {
			give(index, value);
			index++;
		}
	}

	return index == samples;
}

/* read_times — `stts` и `ctts`: сдвиг показа знаковый в обеих версиях, как его читают плееры. */
bool read_times(const Boxes &tables, Samples &samples)
{
	std::optional<std::string_view> times = body_of(tables, "stts");
	std::optional<std::string_view> shifts = body_of(tables, "ctts");
	long long dts = 0;

	bool timed = times.has_value() && each_run(*times, samples.size(), [&](size_t index, uint32_t duration) {
			     samples[index].dts = dts;
			     samples[index].duration = duration;
			     dts += duration;
		     });

	if (!timed || !shifts.has_value()) {
		return timed;
	}

	return each_run(*shifts, samples.size(),
			[&](size_t index, uint32_t shift) { samples[index].shift = static_cast<int32_t>(shift); });
}

/* read_keys — `stss`: номера ключевых кадров по возрастанию; таблицы нет — ключевой каждый. */
bool read_keys(const Boxes &tables, Samples &samples)
{
	std::optional<std::string_view> table = body_of(tables, "stss");

	if (!table.has_value()) {
		return true;
	}

	if (!rows_fill(*table, TABLE_HEAD, 4)) {
		return false;
	}

	for (Sample &sample : samples) {
		sample.key = false;
	}

	uint64_t before = 0;

	for (size_t at = TABLE_HEAD; at < table->size(); at += 4) {
		uint64_t row = number_at(*table, at, 4);

		if (row <= before || row > samples.size()) {
			return false;
		}

		samples[static_cast<size_t>(row) - 1].key = true;
		before = row;
	}

	return true;
}

/* Places — где лежат куски (`stco` или `co64`) и сколько в них кадров (`stsc`). */
struct Places {
	std::string_view offsets;
	std::string_view runs;
	size_t width = 4;
	size_t chunks = 0;
};

std::optional<Places> places_of(const Boxes &tables)
{
	std::optional<std::string_view> narrow = body_of(tables, "stco");
	std::optional<std::string_view> wide = body_of(tables, "co64");
	std::optional<std::string_view> runs = body_of(tables, "stsc");
	Places places;

	if (narrow.has_value() == wide.has_value() || !runs.has_value()) {
		return std::nullopt;
	}

	places.offsets = narrow.has_value() ? *narrow : *wide;
	places.width = narrow.has_value() ? 4 : 8;
	places.runs = *runs;

	if (!rows_fill(places.offsets, TABLE_HEAD, places.width) || !rows_fill(places.runs, TABLE_HEAD, CHUNK_RUN)) {
		return std::nullopt;
	}

	places.chunks = (places.offsets.size() - TABLE_HEAD) / places.width;

	return places;
}

/* place_chunk — кадры куска встают подряд с `offset`; за конец файла или дорожки — false. */
bool place_chunk(Samples &samples, size_t &index, uint64_t offset, uint64_t count, uint64_t file_size)
{
	if (count == 0 || count > samples.size() - index) {
		return false;
	}

	for (uint64_t i = 0; i < count; i++) {
		Sample &sample = samples[index];

		if (offset > file_size || sample.size > file_size - offset) {
			return false;
		}

		sample.offset = offset;
		offset += sample.size;
		index++;
	}

	return true;
}

/* read_places — место каждого кадра: строка `stsc` действует до первого куска следующей. */
bool read_places(const Boxes &tables, Samples &samples, uint64_t file_size)
{
	std::optional<Places> places = places_of(tables);

	if (!places.has_value()) {
		return false;
	}

	size_t index = 0;
	uint64_t chunk = 1;

	for (size_t at = TABLE_HEAD; at < places->runs.size(); at += CHUNK_RUN) {
		bool last = at + CHUNK_RUN == places->runs.size();
		uint64_t first = number_at(places->runs, at, 4);
		uint64_t next = last ? places->chunks + 1 : number_at(places->runs, at + CHUNK_RUN, 4);
		uint64_t count = number_at(places->runs, at + 4, 4);
		bool ordered = first == chunk && next > first && next <= places->chunks + 1;

		if (!ordered || number_at(places->runs, at + 8, 4) != 1) {
			return false;
		}

		for (; chunk < next; chunk++) {
			size_t row = TABLE_HEAD + static_cast<size_t>(chunk - 1) * places->width;
			uint64_t offset = number_at(places->offsets, row, places->width);

			if (!place_chunk(samples, index, offset, count, file_size)) {
				return false;
			}
		}
	}

	return index == samples.size();
}

} // namespace

bool rows_fill(std::string_view table, size_t head, size_t width)
{
	return table.size() >= head && (table.size() - head) % width == 0 &&
	       number_at(table, head - 4, 4) == (table.size() - head) / width;
}

std::optional<Samples> read_samples(const Boxes &tables, uint64_t file_size)
{
	Samples samples;

	if (!read_sizes(tables, samples) || !read_times(tables, samples) || !read_keys(tables, samples) ||
	    !read_places(tables, samples, file_size)) {
		return std::nullopt;
	}

	return samples;
}

} // namespace overlay::clip::mp4
