/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "clip_mp4_write.hpp"

#include <algorithm>
#include <vector>

namespace overlay::clip::mp4 {

namespace {

const uint64_t WIDE_FROM = 0xF000'0000;  // с таким запасом до 4 ГиБ места кадров пишутся по 8 байтов (co64)
const uint64_t NORMAL_SPEED = 0x1'0000;  // 1,0 в числе 16.16
const uint64_t FULL_VOLUME = 0x100;      // 1,0 в числе 8.8
const uint64_t MATRIX_ONE = 0x4000'0000; // 1,0 в числе 2.30
const uint64_t EMPTY_EDIT = 0xFFFF'FFFF; // у пустой правки такт дорожки -1
const uint64_t FILE_ITSELF = 1;          // флаг url: данные в этом же файле

/* Runs — строки таблицы «столько-то подряд — значение»; равный сосед растит прежнюю. */
struct Runs {
	std::string rows;
	size_t count = 0;
	uint64_t same = 0;
	uint64_t value = 0;

	void add(uint64_t next)
	{
		if (same > 0 && next != value) {
			close();
		}

		value = next;
		same++;
	}

	void close()
	{
		rows += number(same) + number(value);
		count++;
		same = 0;
	}

	std::string table(const char *name, uint32_t version)
	{
		if (same > 0) {
			close();
		}

		return box(name, number(uint64_t(version) << 24) + number(count) + rows);
	}
};

/* time_tables — `stts` и, когда показ расходится с декодированием, `ctts`; версия 1 — только ради чисел ниже нуля. */
std::string time_tables(const Samples &samples)
{
	Runs times;
	Runs shifts;
	bool shifted = false;
	bool negative = false;

	for (const Sample &sample : samples) {
		times.add(sample.duration);
		shifts.add(static_cast<uint32_t>(sample.shift));
		shifted = shifted || sample.shift != 0;
		negative = negative || sample.shift < 0;
	}

	return times.table("stts", 0) + (shifted ? shifts.table("ctts", negative ? 1 : 0) : "");
}

/* key_table — `stss`; когда ключевой каждый кадр, таблицы нет. */
std::string key_table(const Samples &samples)
{
	std::string rows;
	size_t count = 0;

	for (size_t i = 0; i < samples.size(); i++) {
		if (samples[i].key) {
			rows += number(i + 1);
			count++;
		}
	}

	return count == samples.size() ? "" : box("stss", number(0) + number(count) + rows);
}

std::string size_table(const Samples &samples)
{
	std::string rows;

	for (const Sample &sample : samples) {
		rows += number(sample.size);
	}

	return box("stsz", number(0) + number(0) + number(samples.size()) + rows);
}

/* chunk_tables — `stsc` и места кусков: данные клипа начинаются с `media_at`. */
std::string chunk_tables(const Part &part, uint64_t media_at, bool wide)
{
	std::string runs;
	std::string offsets;
	size_t count = 0;
	size_t before = 0;

	for (size_t i = 0; i < part.chunks.size(); i++) {
		if (part.chunks[i].samples != before) {
			runs += number(i + 1) + number(part.chunks[i].samples) + number(1);
			count++;
		}

		before = part.chunks[i].samples;
		offsets += number(media_at + part.chunks[i].offset, wide ? 8 : 4);
	}

	return box("stsc", number(0) + number(count) + runs) +
	       box(wide ? "co64" : "stco", number(0) + number(part.chunks.size()) + offsets);
}

std::string edit_list(const Part &part)
{
	std::string rows = number(static_cast<uint64_t>(part.length)) + number(static_cast<uint64_t>(part.media)) +
			   number(NORMAL_SPEED);

	if (part.empty > 0) {
		rows = number(static_cast<uint64_t>(part.empty)) + number(EMPTY_EDIT) + number(NORMAL_SPEED) + rows;
	}

	return box("edts", box("elst", number(0) + number(part.empty > 0 ? 2 : 1) + rows));
}

/* media_box — `mdia`: часы дорожки, её вид и таблицы; данные лежат в этом же файле. */
std::string media_box(const Part &part, uint64_t media_at, bool wide)
{
	const Track &track = *part.track;
	uint64_t length = 0;

	for (const Sample &sample : part.samples) {
		length += sample.duration;
	}

	bool video = track.kind == "vide";
	std::string head = number(0) + number(0) + number(0) + number(track.scale) + number(length) + track.language +
			   number(0, 2);
	std::string handler = number(0) + number(0) + track.kind + number(0, 12) +
			      (video ? "VideoHandler" : "SoundHandler") + number(0, 1);
	std::string kind = video ? box("vmhd", number(1) + number(0, 8)) : box("smhd", number(0) + number(0));
	std::string place = box("dinf", box("dref", number(0) + number(1) + box("url ", number(FILE_ITSELF))));
	std::string tables = box("stsd", track.description) + time_tables(part.samples) + key_table(part.samples) +
			     size_table(part.samples) + chunk_tables(part, media_at, wide);

	return box("mdia", box("mdhd", head) + box("hdlr", handler) + box("minf", kind + place + box("stbl", tables)));
}

/* movie_box — `moov`, чьи кадры лежат с `media_at`. */
std::string movie_box(const Plan &plan, uint64_t media_at)
{
	bool wide = plan.bytes > WIDE_FROM;
	std::string tracks;
	uint64_t length = 0;

	for (size_t i = 0; i < plan.parts.size(); i++) {
		const Part &part = plan.parts[i];
		uint64_t shown = static_cast<uint64_t>(part.empty + part.length);
		std::string head = number(part.track->flags) + number(0) + number(0) + number(i + 1) + number(0) +
				   number(shown) + part.track->look;

		tracks += box("trak", box("tkhd", head) + edit_list(part) + media_box(part, media_at, wide));
		length = std::max(length, shown);
	}

	std::string matrix =
		number(NORMAL_SPEED) + number(0, 12) + number(NORMAL_SPEED) + number(0, 12) + number(MATRIX_ONE);
	std::string head = number(0) + number(0) + number(0) + number(plan.scale) + number(length) +
			   number(NORMAL_SPEED) + number(FULL_VOLUME, 2) + number(0, 10) + matrix + number(0, 24) +
			   number(plan.parts.size() + 1);

	return box("moov", box("mvhd", head) + tracks);
}

} // namespace

std::string heads_of(const Plan &plan, const std::string &type)
{
	bool wide = plan.bytes > WIDE_FROM;
	size_t media_head = wide ? WIDE_BOX_HEAD : BOX_HEAD;
	uint64_t media_at = type.size() + movie_box(plan, 0).size() + media_head;
	std::string heads = type + movie_box(plan, media_at);

	heads += number(wide ? 1 : plan.bytes + BOX_HEAD) + "mdat";

	return wide ? heads + number(plan.bytes + WIDE_BOX_HEAD, 8) : heads;
}

} // namespace overlay::clip::mp4
