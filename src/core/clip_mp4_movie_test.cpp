/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "clip_mp4_movie.hpp"

#include "clip_mp4_kit.hpp"
#include "testing.hpp"

/* Заголовки `moov` в видах, которых набор тестов сам не пишет: времена по 8 байтов, несколько правок, чужие дорожки. */

namespace {

using overlay::clip::mp4::Movie;
using overlay::clip::mp4::number;

namespace kit = overlay::clip_kit;

std::string small_raw()
{
	return kit::raw_bytes({kit::video_track({}), kit::sound_track(180)});
}

std::string body_at(const std::string &raw, const std::string &path)
{
	kit::Box box = kit::box_at(raw, path);

	return raw.substr(box.at + 8, box.size - 8);
}

std::optional<Movie> movie_of(const std::string &raw)
{
	return overlay::clip::mp4::read_movie(body_at(raw, "moov"), raw.size());
}

/* with_edits — первая дорожка с такими строками `elst`. */
std::string with_edits(size_t rows, const std::string &edits)
{
	return kit::replaced(small_raw(), "moov/trak/edts/elst", number(0) + number(rows) + edits);
}

const uint64_t ONE = 0x1'0000;
const uint64_t EMPTY = 0xFFFF'FFFF;

} // namespace

OVERLAY_TEST(HeadsWithLongTimesReadLikeTheShortOnes)
{
	std::string raw = small_raw();
	std::string movie = body_at(raw, "moov/mvhd");
	std::string head = body_at(raw, "moov/trak/tkhd");
	std::string media = body_at(raw, "moov/trak/mdia/mdhd");
	const std::string version = number(0x0100'0000);

	raw = kit::replaced(raw, "moov/mvhd",
			    version + number(0, 16) + movie.substr(12, 4) + number(4000, 8) + movie.substr(20));
	raw = kit::replaced(raw, "moov/trak/tkhd",
			    number(0x0100'0003) + number(0, 16) + number(1) + number(0) + number(4000, 8) +
				    head.substr(24));
	raw = kit::replaced(raw, "moov/trak/mdia/mdhd",
			    version + number(0, 16) + media.substr(12, 4) + number(61'440, 8) + media.substr(20));
	raw = kit::replaced(raw, "moov/trak/edts/elst",
			    version + number(1) + number(4000, 8) + number(512, 8) + number(ONE));

	std::optional<Movie> before = movie_of(small_raw());
	std::optional<Movie> after = movie_of(raw);

	CHECK(before.has_value() && after.has_value());

	if (before.has_value() && after.has_value()) {
		CHECK(after->video.look == before->video.look && after->video.look.size() == 60);
		CHECK(after->video.flags == 3);
		CHECK(after->video.scale == 15'360 && after->video.language == before->video.language);
		CHECK(after->video.origin == 512 && after->video.end == before->video.end);
		CHECK(after->video.samples.size() == 120);
	}
}

OVERLAY_TEST(EmptyEditsMoveATrackAndOnlyOneOrdinaryEditIsTaken)
{
	std::string gap = number(250) + number(EMPTY) + number(ONE);
	std::string shown = number(4000) + number(512) + number(ONE);
	std::optional<Movie> late = movie_of(with_edits(3, gap + gap + shown));

	CHECK(late.has_value() && late->video.origin == 512 - 7680);
	CHECK(late.has_value() && late->video.end == 7680 + 61'440);
	CHECK(!movie_of(with_edits(2, shown + shown)).has_value());
	CHECK(!movie_of(with_edits(2, shown + gap)).has_value());
	CHECK(!movie_of(with_edits(1, gap)).has_value());
	CHECK(!movie_of(with_edits(1, number(4000) + number(512) + number(ONE * 2))).has_value());
}

OVERLAY_TEST(AnEditCutsTheEndOfTheTrack)
{
	std::optional<Movie> shorter = movie_of(with_edits(1, number(2000) + number(512) + number(ONE)));
	std::optional<Movie> open = movie_of(with_edits(1, number(0) + number(512) + number(ONE)));

	CHECK(shorter.has_value() && shorter->video.end == 30'720);
	CHECK(open.has_value() && open->video.end == 61'440);
}

OVERLAY_TEST(TheFirstPictureAndTheFirstSoundAreTaken)
{
	kit::Track words = kit::sound_track(3);
	kit::Track first = kit::sound_track(100);

	words.kind = "text";
	first.description += "first";

	std::optional<Movie> movie =
		movie_of(kit::raw_bytes({words, first, kit::video_track({}), kit::sound_track(180)}));

	CHECK(movie.has_value() && movie->video.samples.size() == 120);
	CHECK(movie.has_value() && movie->sound.has_value() && movie->sound->description == first.description);
	CHECK(!movie_of(kit::raw_bytes({first})).has_value());
}
