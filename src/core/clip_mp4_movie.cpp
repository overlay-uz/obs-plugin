/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "clip_mp4_movie.hpp"

#include <algorithm>

namespace overlay::clip::mp4 {

namespace {

const size_t LOOK = 60;      // хвост tkhd после длины
const size_t EDITS_HEAD = 8; // версия с флагами и число правок
const uint64_t NORMAL_SPEED = 0x1'0000;

/* Around — что дорожке нужно знать о файле. */
struct Around {
	uint32_t movie_scale = 0;
	uint64_t file_size = 0;
};

/* is_long — у бокса версия 1: времена по 8 байтов. */
bool is_long(std::string_view body)
{
	return number_at(body, 0, 1) == 1;
}

/* read_scale — шкала из mvhd или mdhd: она стоит после двух дат. */
std::optional<uint32_t> read_scale(std::string_view body)
{
	uint64_t scale = number_at(body, is_long(body) ? 20 : 12, 4);

	if (scale == 0 || scale > SCALE_CAP) {
		return std::nullopt;
	}

	return static_cast<uint32_t>(scale);
}

/* inside — боксы внутри бокса `name`; нет его или размеры лгут — пусто. */
std::optional<Boxes> inside(const Boxes &boxes, std::string_view name)
{
	std::optional<std::string_view> body = body_of(boxes, name);

	return body.has_value() ? split(*body) : std::nullopt;
}

bool read_look(const Boxes &boxes, Track &track)
{
	std::optional<std::string_view> head = body_of(boxes, "tkhd");

	if (!head.has_value() || head->size() != (is_long(*head) ? 36 : 24) + LOOK) {
		return false;
	}

	track.flags = static_cast<uint32_t>(number_at(*head, 1, 3));
	track.look = std::string(head->substr(head->size() - LOOK));

	return true;
}

/* read_media — шкала и язык из mdhd, вид дорожки из hdlr. */
bool read_media(const Boxes &media, Track &track)
{
	std::optional<std::string_view> head = body_of(media, "mdhd");
	std::optional<std::string_view> handler = body_of(media, "hdlr");

	if (!head.has_value() || !handler.has_value() || handler->size() < 12) {
		return false;
	}

	std::optional<uint32_t> scale = read_scale(*head);
	size_t language = is_long(*head) ? 32 : 20;

	if (!scale.has_value() || head->size() < language + 2) {
		return false;
	}

	track.kind = std::string(handler->substr(8, 4));
	track.scale = *scale;
	track.language = std::string(head->substr(language, 2));

	return true;
}

/* Edits — правки дорожки: пустота впереди, первый такт показа и длина (0 — до конца), длины в шкале фильма. */
struct Edits {
	long long empty = 0;
	long long media = 0;
	long long length = 0;
};

/* Edit — одна правка; у пустой нет `media`. */
struct Edit {
	long long length = 0;
	std::optional<long long> media;
};

/* read_edit — строка `elst`; длина больше `cap` или скорость не обычная — ложь. */
std::optional<Edit> read_edit(std::string_view row, long long cap)
{
	Edit edit;
	size_t width = row.size() == 20 ? 8 : 4;
	uint64_t length = number_at(row, 0, width);
	uint64_t media = number_at(row, width, width);

	if (length > static_cast<uint64_t>(cap) || number_at(row, 2 * width, 4) != NORMAL_SPEED) {
		return std::nullopt;
	}

	edit.length = static_cast<long long>(length);

	if (media != (width == 8 ? UINT64_MAX : UINT32_MAX)) {
		edit.media = static_cast<long long>(std::min<uint64_t>(media, INT64_MAX));
	}

	return edit;
}

/* read_edits — список правок: пустые впереди, одна обычная последней; списка нет — дорожка идёт как есть. */
std::optional<Edits> read_edits(const Boxes &boxes, uint32_t movie_scale)
{
	Edits edits;

	if (!body_of(boxes, "edts").has_value()) {
		return edits;
	}

	const long long cap = DAY_SECONDS * movie_scale;
	std::optional<Boxes> list = inside(boxes, "edts");
	std::optional<std::string_view> table = list.has_value() ? body_of(*list, "elst") : std::nullopt;
	size_t width = table.has_value() && is_long(*table) ? 20 : 12;

	if (!table.has_value() || !rows_fill(*table, EDITS_HEAD, width) || table->size() == EDITS_HEAD) {
		return std::nullopt;
	}

	for (size_t at = EDITS_HEAD; at < table->size(); at += width) {
		bool last = at + width == table->size();
		std::optional<Edit> edit = read_edit(table->substr(at, width), cap);

		if (!edit.has_value() || edit->media.has_value() != last) {
			return std::nullopt;
		}

		if (last) {
			edits.media = *edit->media;
			edits.length = edit->length;
		} else {
			edits.empty += edit->length;
		}

		if (edits.empty > cap) {
			return std::nullopt;
		}
	}

	return edits;
}

/* sane — кадр лежит в пределах, за которыми расчёты клипа переполнились бы. */
bool sane(const Track &track, const Sample &sample)
{
	const long long day = DAY_SECONDS * track.scale;
	long long at = at_of(track, sample);

	return at >= -day && at + sample.duration <= day && sample.dts + sample.duration <= UINT32_MAX &&
	       sample.shift > -SHIFT_CAP && sample.shift < SHIFT_CAP;
}

/* set_times — начало и конец показа по правкам. */
bool set_times(Track &track, const Edits &edits, uint32_t movie_scale)
{
	long long empty = rescale(edits.empty, movie_scale, track.scale);
	long long last = 0;

	if (edits.media > UINT32_MAX) {
		return false;
	}

	track.origin = edits.media - empty;

	for (const Sample &sample : track.samples) {
		if (!sane(track, sample)) {
			return false;
		}

		last = std::max(last, at_of(track, sample) + sample.duration);
	}

	long long length = rescale(edits.length, movie_scale, track.scale);

	track.end = edits.length > 0 ? std::min(last, empty + length) : last;

	return track.samples.empty() || track.end > 0;
}

/* read_track — дорожка картинки или звука; вид другой — пустые таблицы и её `kind`, ложь — пусто. */
std::optional<Track> read_track(std::string_view trak, const Around &around)
{
	Track track;
	std::optional<Boxes> boxes = split(trak);
	std::optional<Boxes> media = boxes.has_value() ? inside(*boxes, "mdia") : std::nullopt;

	if (!media.has_value() || !read_media(*media, track)) {
		return std::nullopt;
	}

	if (track.kind != "vide" && track.kind != "soun") {
		return track;
	}

	std::optional<Boxes> info = inside(*media, "minf");
	std::optional<Boxes> tables = info.has_value() ? inside(*info, "stbl") : std::nullopt;
	std::optional<std::string_view> description = tables.has_value() ? body_of(*tables, "stsd") : std::nullopt;

	if (!description.has_value() || !read_look(*boxes, track)) {
		return std::nullopt;
	}

	std::optional<Samples> samples = read_samples(*tables, around.file_size);
	std::optional<Edits> edits = read_edits(*boxes, around.movie_scale);

	if (!samples.has_value() || !edits.has_value()) {
		return std::nullopt;
	}

	track.description = std::string(*description);
	track.samples = std::move(*samples);

	if (!set_times(track, *edits, around.movie_scale)) {
		return std::nullopt;
	}

	return track;
}

} // namespace

long long at_of(const Track &track, const Sample &sample)
{
	return sample.dts + sample.shift - track.origin;
}

long long rescale(long long ticks, long long from, long long to)
{
	return (ticks * to + (ticks < 0 ? -from : from) / 2) / from;
}

std::optional<Movie> read_movie(std::string_view moov, uint64_t file_size)
{
	std::optional<Boxes> boxes = split(moov);
	std::optional<std::string_view> head = boxes.has_value() ? body_of(*boxes, "mvhd") : std::nullopt;
	std::optional<uint32_t> scale = head.has_value() ? read_scale(*head) : std::nullopt;
	std::optional<Track> video;
	Movie movie;

	if (!scale.has_value()) {
		return std::nullopt;
	}

	for (const Box &box : *boxes) {
		if (box.name != "trak") {
			continue;
		}

		std::optional<Track> track = read_track(box.body, {*scale, file_size});

		if (!track.has_value()) {
			return std::nullopt;
		}

		std::optional<Track> &place = track->kind == "vide" ? video : movie.sound;

		if (!track->samples.empty() && !place.has_value()) {
			place = std::move(track);
		}
	}

	if (!video.has_value()) {
		return std::nullopt;
	}

	movie.video = std::move(*video);

	return movie;
}

} // namespace overlay::clip::mp4
