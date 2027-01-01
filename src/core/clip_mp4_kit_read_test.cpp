/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "clip_mp4_kit.hpp"

#include <algorithm>
#include <set>

#include "testing.hpp"

/* Читатель набора: боксы по пути, таблицы дорожек и то, что покажет плеер. Писатель — в `clip_mp4_kit_test.cpp`. */

namespace overlay::clip_kit {

namespace {

const std::set<std::string> PARENTS = {"moov", "trak", "edts", "mdia", "minf", "stbl"};
const long long SECOND_US = 1'000'000;

/* collect — боксы участка; заголовок с ложным размером обрывает чтение. */
void collect(const std::string &bytes, const Box &parent, std::vector<Box> &found)
{
	size_t at = parent.at;
	size_t end = parent.at + parent.size;

	while (at + 8 <= end) {
		Box next;
		std::string type = bytes.substr(at + 4, 4);

		next.path = parent.path.empty() ? type : parent.path + "/" + type;
		next.at = at;
		next.size = size_t(number_at(bytes, at, 4));

		if (next.size < 8 || next.size > end - at) {
			return;
		}

		found.push_back(next);

		if (PARENTS.count(type) > 0) {
			Box inside = next;

			inside.at += 8;
			inside.size -= 8;
			collect(bytes, inside, found);
		}

		at += next.size;
	}
}

/* Tables — боксы одной дорожки по последнему имени. */
struct Tables {
	const std::string &bytes;
	std::vector<Box> boxes;

	Box find(const std::string &name) const
	{
		for (const Box &box : boxes) {
			if (box.path.size() >= 4 && box.path.substr(box.path.size() - 4) == name) {
				return box;
			}
		}

		return {};
	}

	/* rows — строки таблицы по `width` чисел в 4 байта. */
	std::vector<std::vector<uint32_t>> rows(const std::string &name, size_t width) const
	{
		Box box = find(name);
		std::vector<std::vector<uint32_t>> all;

		for (size_t at = box.at + 16; box.size > 0 && at + width * 4 <= box.at + box.size; at += width * 4) {
			std::vector<uint32_t> row;

			for (size_t i = 0; i < width; i++) {
				row.push_back(uint32_t(number_at(bytes, at + i * 4, 4)));
			}

			all.push_back(row);
		}

		CHECK(box.size == 0 || all.size() == number_at(bytes, box.at + 12, 4));

		return all;
	}
};

void read_times(const Tables &tables, ReadTrack &track)
{
	long long dts = 0;

	for (const std::vector<uint32_t> &row : tables.rows("stts", 2)) {
		for (uint32_t i = 0; i < row[0] && track.frames.size() < 100'000; i++) {
			Frame frame;

			frame.dts = dts;
			frame.duration = row[1];
			frame.key = tables.find("stss").size == 0;
			track.frames.push_back(frame);
			dts += row[1];
		}
	}

	size_t index = 0;

	for (const std::vector<uint32_t> &row : tables.rows("ctts", 2)) {
		for (uint32_t i = 0; i < row[0] && index < track.frames.size(); i++) {
			track.frames[index].shift = int32_t(row[1]);
			index++;
		}
	}

	for (const std::vector<uint32_t> &row : tables.rows("stss", 1)) {
		if (row[0] >= 1 && row[0] <= track.frames.size()) {
			track.frames[row[0] - 1].key = true;
		}
	}
}

void read_places(const Tables &tables, ReadTrack &track)
{
	bool wide = tables.find("co64").size > 0;
	std::vector<std::vector<uint32_t>> chunks = tables.rows(wide ? "co64" : "stco", wide ? 2 : 1);
	std::vector<std::vector<uint32_t>> runs = tables.rows("stsc", 3);
	Box sizes = tables.find("stsz");
	size_t index = 0;

	for (size_t chunk = 0; chunk < chunks.size(); chunk++) {
		uint64_t at = wide ? uint64_t(chunks[chunk][0]) << 32 | chunks[chunk][1] : chunks[chunk][0];
		uint32_t count = 0;

		for (const std::vector<uint32_t> &run : runs) {
			count = run[0] <= chunk + 1 ? run[1] : count;
		}

		for (uint32_t i = 0; i < count && index < track.frames.size(); i++) {
			size_t same = size_t(number_at(tables.bytes, sizes.at + 12, 4));
			size_t size = same > 0 ? same : size_t(number_at(tables.bytes, sizes.at + 20 + index * 4, 4));

			track.frames[index].bytes = at < tables.bytes.size() ? tables.bytes.substr(at, size) : "";
			track.offsets.push_back(at);
			at += size;
			index++;
		}
	}

	CHECK(index == track.frames.size());
	CHECK(number_at(tables.bytes, sizes.at + 16, 4) == track.frames.size());
}

/* show — кадры, которые покажет плеер: список правок задаёт начало, конец и пустоту впереди. */
void show(ReadTrack &track, long long scale, long long movie_scale)
{
	long long empty_us = 0;
	long long from = 0;
	long long length_us = 0;

	for (const Edit &edit : track.edits) {
		long long us = edit.duration * SECOND_US / movie_scale;

		if (edit.media < 0) {
			empty_us += us;
		} else {
			from = edit.media;
			length_us = us;
		}
	}

	track.length_us = empty_us + length_us;

	for (const Frame &frame : track.frames) {
		long long at_us = (frame.dts + frame.shift - from) * SECOND_US / scale;
		long long end_us = at_us + frame.duration * SECOND_US / scale;

		if (at_us < length_us && end_us > 0 && (track.kind != "vide" || at_us >= 0)) {
			track.shown.push_back({frame.bytes, empty_us + at_us, empty_us + end_us});
		}
	}

	std::stable_sort(track.shown.begin(), track.shown.end(),
			 [](const Shown &one, const Shown &two) { return one.at_us < two.at_us; });
}

} // namespace

std::vector<Box> boxes_of(const std::string &bytes)
{
	std::vector<Box> found;

	collect(bytes, {"", 0, bytes.size()}, found);

	return found;
}

Box box_at(const std::string &bytes, const std::string &path, size_t nth)
{
	for (const Box &box : boxes_of(bytes)) {
		if (box.path == path && nth-- == 0) {
			return box;
		}
	}

	return {};
}

uint64_t number_at(const std::string &bytes, size_t at, size_t width)
{
	uint64_t value = 0;

	for (size_t i = 0; i < width; i++) {
		value = value << 8 | (at + i < bytes.size() ? static_cast<unsigned char>(bytes[at + i]) : 0);
	}

	return value;
}

void put_number(std::string &bytes, size_t at, uint32_t value)
{
	for (size_t i = 0; i < 4; i++) {
		bytes[at + i] = static_cast<char>(value >> (24 - 8 * i) & 0xFF);
	}
}

std::string replaced(const std::string &bytes, const std::string &path, const std::string &body)
{
	std::string changed = bytes;
	Box old = box_at(bytes, path);

	for (const Box &parent : boxes_of(bytes)) {
		if (parent.at <= old.at && old.at + old.size <= parent.at + parent.size) {
			put_number(changed, parent.at, uint32_t(parent.size - old.size + 8 + body.size()));
		}
	}

	return changed.replace(old.at + 8, old.size - 8, body);
}

std::vector<ReadTrack> read_tracks(const std::string &bytes)
{
	std::vector<ReadTrack> tracks;
	std::vector<Tables> found;
	long long movie_scale = (long long)number_at(bytes, box_at(bytes, "moov/mvhd").at + 20, 4);

	for (const Box &box : boxes_of(bytes)) {
		if (box.path == "moov/trak") {
			found.push_back({bytes, {}});
		} else if (!found.empty()) {
			found.back().boxes.push_back(box);
		}
	}

	for (const Tables &tables : found) {
		ReadTrack track;
		Box description = tables.find("stsd");
		long long scale = (long long)number_at(bytes, tables.find("mdhd").at + 20, 4);

		if (description.size < 8 || scale == 0 || movie_scale == 0) {
			return {};
		}

		Box head = tables.find("tkhd");

		track.kind = bytes.substr(tables.find("hdlr").at + 16, 4);
		track.look = bytes.substr(head.at + 32, 60);
		track.id = uint32_t(number_at(bytes, head.at + 20, 4));
		track.flags = uint32_t(number_at(bytes, head.at + 8, 4));
		track.head_us = (long long)number_at(bytes, head.at + 28, 4) * SECOND_US / movie_scale;
		track.media_ticks = (long long)number_at(bytes, tables.find("mdhd").at + 24, 4);
		track.description = bytes.substr(description.at + 8, description.size - 8);

		for (const std::vector<uint32_t> &row : tables.rows("elst", 3)) {
			track.edits.push_back({row[0], int32_t(row[1])});
		}

		read_times(tables, track);
		read_places(tables, track);
		show(track, scale, movie_scale);
		tracks.push_back(track);
	}

	return tracks;
}

ReadTrack track_of(const std::string &bytes, const std::string &kind)
{
	for (const ReadTrack &track : read_tracks(bytes)) {
		if (track.kind == kind) {
			return track;
		}
	}

	return {};
}

std::vector<std::string> names_of(const std::vector<Shown> &shown)
{
	std::vector<std::string> names;

	for (const Shown &one : shown) {
		names.push_back(one.bytes);
	}

	return names;
}

} // namespace overlay::clip_kit
