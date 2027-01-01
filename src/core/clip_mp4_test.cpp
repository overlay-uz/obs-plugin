/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "clip_mp4.hpp"

#include <algorithm>
#include <cstdlib>

#include "clip_mp4_made.hpp"
#include "testing.hpp"

/*
 * Клип против исходника: те же кадры в том же порядке, звук на своём месте, таблицы заново. Исходник и ожидание строит
 * набор тестов, клип читает его же читатель: код резака здесь только режет.
 */

namespace {

using namespace overlay::clip_kit;
using overlay::clip::Window;

std::vector<std::string> stbl_boxes(const std::string &bytes)
{
	std::vector<std::string> names;

	for (const Box &box : boxes_of(bytes)) {
		size_t at = box.path.find("stbl/");

		if (at != std::string::npos) {
			names.push_back(box.path.substr(at + 5));
		}
	}

	return names;
}

/* file_order — имена кадров обеих дорожек по месту в файле. */
std::vector<std::string> file_order(const std::string &bytes)
{
	std::vector<std::pair<uint64_t, std::string>> placed;
	std::vector<std::string> names;

	for (const ReadTrack &track : read_tracks(bytes)) {
		for (size_t i = 0; i < track.offsets.size() && i < track.frames.size(); i++) {
			placed.push_back({track.offsets[i], track.frames[i].bytes});
		}
	}

	std::sort(placed.begin(), placed.end());

	for (const auto &one : placed) {
		names.push_back(one.second);
	}

	return names;
}

} // namespace

OVERLAY_TEST(AClipWithBFramesShowsExactlyTheFramesOfItsWindow)
{
	for (long long ms : {5000, 5033, 5034, 5066, 5067, 5100, 5133}) {
		check_window(long_raw(), {7400, ms});
	}
}

OVERLAY_TEST(AClipFromTheStartAcrossAKeyframeAndToTheEndKeepsEveryFrame)
{
	check_window(long_raw(), {0, 5000});
	check_window(long_raw(), {999, 2});
	check_window(long_raw(), {12'000, 8000});
	check_window(long_raw(), {0, 20'000});
}

OVERLAY_TEST(AFrameAtTheVeryEndOfTheWindowIsNotShown)
{
	Made whole = make(raw_bytes(long_raw()), {2000, 3000});
	Made more = make(raw_bytes(long_raw()), {2000, 3001});

	CHECK(whole.video.shown.size() == 90);
	CHECK(more.video.shown.size() == 91);
}

OVERLAY_TEST(AFrameDecodedOnlyForAnEarlierOneStaysInTheFileUnshown)
{
	Made made =
		make(raw_bytes(long_raw()), {3000, 1034}); // последний показанный — B-кадр v0121 перед P-кадром v0123

	CHECK(!made.video.shown.empty() && made.video.shown.back().bytes == "v0121..");
	CHECK(made.video.frames.size() > made.video.shown.size());
	CHECK(std::any_of(made.video.frames.begin(), made.video.frames.end(),
			  [](const Frame &frame) { return frame.bytes == "v0123...."; }));
}

OVERLAY_TEST(AClipBeginsAtTheKeyframeAtOrBeforeItsStart)
{
	std::string raw = raw_bytes(long_raw());

	for (const auto &[from_ms, first] : std::vector<std::pair<long long, std::string>>{{4000, "v0120."},
											   {3999, "v0090......"},
											   {4001, "v0120."},
											   {4999, "v0120."},
											   {5000, "v0150..."}}) {
		Made made = make(raw, {from_ms, 5000});

		CHECK(!made.video.frames.empty() && made.video.frames.front().bytes == first);
		CHECK(!made.video.shown.empty() && made.video.shown.front().bytes == first);
	}
}

OVERLAY_TEST(ARawWithoutBFramesIsCut)
{
	VideoShape shape = long_shape();

	shape.between = 0;
	check_window({video_track(shape), sound_track(940)}, {7400, 5033});
}

OVERLAY_TEST(ARawWithOneKeyframeIsCutFromItsStart)
{
	VideoShape shape = long_shape();

	shape.gop = 600;

	Made made = make(raw_bytes({video_track(shape), sound_track(940)}), {7400, 5000});

	CHECK(made.cut.reason.empty());
	CHECK(made.video.shown.size() == 372);
	CHECK(sound_stays(made, {0}));
	CHECK(sound_covers(made));
}

OVERLAY_TEST(ARawOfKeyframesAloneIsCutAtTheFrameAsked)
{
	VideoShape shape = long_shape();

	shape.gop = 1;
	shape.between = 0;

	Made made = make(raw_bytes({video_track(shape), sound_track(940)}), {7400, 5000});

	CHECK(made.cut.reason.empty());
	CHECK(made.video.shown.size() == 150);
	CHECK(!made.video.shown.empty() && made.video.shown.front().bytes == "v0222.....");
	CHECK(sound_stays(made, {7'400'000}));
}

OVERLAY_TEST(ARawWithoutSoundGivesAClipWithoutSound)
{
	check_window({video_track(long_shape())}, {7400, 5000});
	CHECK(read_tracks(make(raw_bytes({video_track(long_shape())}), {7400, 5000}).bytes).size() == 1);
}

OVERLAY_TEST(ShiftsBelowZeroAreCutLikeTheOthers)
{
	VideoShape shape = long_shape();

	shape.negative = true;

	for (long long ms : {5000, 5033, 5034, 5067}) {
		check_window({video_track(shape), sound_track(940)}, {7400, ms});
	}
}

OVERLAY_TEST(FramesThatLeanOnThePreviousGroupAreLeftOut)
{
	VideoShape shape = long_shape();

	shape.open = true;
	check_window({video_track(shape), sound_track(940)}, {7400, 5000});

	Made made = make(raw_bytes({video_track(shape), sound_track(940)}), {7400, 5000});

	CHECK(made.video.frames.size() > 1 && made.video.frames[1].bytes == "v0213...");
}

OVERLAY_TEST(FractionalFrameRatesLoseNoFrameAtTheEnd)
{
	VideoShape shape = long_shape();

	shape.scale = 60'000; // 59,94 кадра в секунду
	shape.step = 1001;
	shape.gop = 120;

	for (long long ms : {4000, 4016, 4017, 4018, 5005, 5006}) {
		check_window({video_track(shape), sound_track(465)}, {2002, ms});
	}
}

OVERLAY_TEST(ChunksOfChangingLengthAndWideOffsetsAreRead)
{
	std::vector<Track> tracks = long_raw();

	tracks[0].chunks = {1, 2, 1, 3};
	tracks[1].chunks = {2, 2, 5, 1, 1};
	check_window(tracks, {7400, 5033});

	tracks[0].wide = true;
	tracks[1].wide = true;
	check_window(tracks, {7400, 5033});
}

OVERLAY_TEST(TablesWithARowForEverySampleAreRead)
{
	std::vector<Track> tracks = long_raw();

	for (Track &track : tracks) {
		track.merged = false;
		track.chunks = {1, 2, 1, 3};
	}

	check_window(tracks, {7400, 5033});
}

OVERLAY_TEST(TheHeadsTellTheLengthAndTheLookOfTheClip)
{
	std::vector<Track> tracks = long_raw();
	Made made = make(raw_bytes(tracks), {7400, 5033}); // от ключевого кадра на 7 с до конца кадра v0372: 5,4333 с
	long long scale = (long long)number_at(made.bytes, box_at(made.bytes, "moov/mvhd").at + 20, 4);
	long long length = (long long)number_at(made.bytes, box_at(made.bytes, "moov/mvhd").at + 24, 4);

	CHECK(scale > 0 && std::llabs(length * 1'000'000 / scale - 5'433'333) <= 1000);

	for (const ReadTrack &track : {made.video, made.sound}) {
		long long ticks = 0;

		for (const Frame &frame : track.frames) {
			ticks += frame.duration;
		}

		CHECK(track.flags == 3);
		CHECK(std::llabs(track.head_us - 5'433'333) <= 1000);
		CHECK(ticks > 0 && track.media_ticks == ticks);
	}

	CHECK(made.video.look == tracks[0].look);
	CHECK(made.sound.look == tracks[1].look);
	CHECK(made.video.id != 0 && made.sound.id != 0 && made.video.id != made.sound.id);
	CHECK(box_at(made.bytes, "moov/udta").size == 0);
}

OVERLAY_TEST(TheSampleDescriptionsAreCopiedByteForByte)
{
	std::vector<Track> tracks = long_raw();

	tracks[0].description += std::string("\0unknown codec\xFF", 15);

	Made made = make(raw_bytes(tracks), {7400, 5000});

	CHECK(made.video.description == tracks[0].description);
	CHECK(made.sound.description == tracks[1].description);
}

OVERLAY_TEST(TheMovieStandsBeforeTheMediaAndCarriesNoStaleTable)
{
	Made made = make(raw_bytes(long_raw()), {7400, 5000});
	std::vector<std::string> names = stbl_boxes(made.bytes);

	CHECK(box_at(made.bytes, "ftyp").size > 0);
	CHECK(box_at(made.bytes, "moov").at < box_at(made.bytes, "mdat").at);
	CHECK(!names.empty());

	for (const char *stale : {"sgpd", "sbgp", "sdtp", "subs"}) {
		CHECK(std::count(names.begin(), names.end(), stale) == 0);
	}
}

OVERLAY_TEST(TheSamplesOfAClipKeepTheOrderOfTheRaw)
{
	std::string raw = raw_bytes(long_raw());
	std::vector<std::string> before = file_order(raw);
	std::vector<std::string> after = file_order(make(raw, {7000, 5000}).bytes);

	CHECK(after.size() > 300);

	size_t at = 0;

	for (const std::string &name : after) {
		at = size_t(std::find(before.begin() + long(at), before.end(), name) - before.begin());
		CHECK(at < before.size());
	}
}

OVERLAY_TEST(AWindowPastTheEndIsCutAtTheEnd)
{
	Made made = make(raw_bytes(long_raw()), {18'000, 90'000});

	CHECK(made.cut.reason.empty());
	CHECK(made.cut.ms == 2000);
	CHECK(made.video.shown.size() == 60);
}

OVERLAY_TEST(AWindowOutsideTheRawIsEmptyAndLeavesNoFile)
{
	std::string raw = raw_bytes(long_raw());

	for (const Window &window : std::vector<Window>{{20'000, 5000},
							{9'000'000'000'000'000'000, 5000},
							{5000, 0},
							{5000, -1},
							{-9000, 5000}}) {
		Made made = make(raw, window);

		CHECK(made.cut.reason == "empty");
		CHECK(made.files == std::vector<std::string>{"raw.mp4"});
	}
}

OVERLAY_TEST(AWindowOfAbsurdLengthIsTheRestOfTheRaw)
{
	Made made = make(raw_bytes(long_raw()), {15'000, 9'000'000'000'000'000'000});

	CHECK(made.cut.reason.empty());
	CHECK(made.cut.ms == 5000);
}

OVERLAY_TEST(TheProbeTellsTheLengthOfThePicture)
{
	Folder folder;

	overlay::clip::Probe whole = overlay::clip::probe(folder.write("raw.mp4", raw_bytes(long_raw())));
	overlay::clip::Probe nothing = overlay::clip::probe(folder.path / "nothing.mp4");
	overlay::clip::Probe text = overlay::clip::probe(folder.write("text.mp4", std::string(5000, 'x')));
	overlay::clip::Probe empty = overlay::clip::probe(folder.write("empty.mp4", ""));

	CHECK(whole.reason.empty());
	CHECK(whole.ms == 20'000);
	CHECK(nothing.reason == "read");
	CHECK(text.reason == "format");
	CHECK(empty.reason == "format");
}

OVERLAY_TEST(AClipCanBeCutAgain)
{
	Made first = make(raw_bytes(long_raw()), {4000, 9500});
	Made second = make(first.bytes, {3000, 9500});

	CHECK(second.cut.reason.empty());
	CHECK(second.cut.ms == 6500);
	CHECK(!second.video.shown.empty() && second.video.shown.front().bytes == "v0210");
	CHECK(second.video.shown.size() == 195);
	CHECK(sound_stays(second, {{7'000'000}}));
}

OVERLAY_TEST(ARawWithAWideMediaBoxIsCut)
{
	std::string raw = raw_bytes(long_raw());
	Box media = box_at(raw, "mdat");
	std::string wide = std::string("\0\0\0\x01mdat\0\0\0\0", 12) + std::string(4, '\0');

	put_number(wide, 12, uint32_t(media.size + 8));

	std::string changed = raw;

	changed.replace(media.at - 8, 16, wide); // ffmpeg держит для этого пустой `free` перед `mdat`

	Made plain = make(raw, {7400, 5000});
	Made made = make(changed, {7400, 5000});

	CHECK(made.cut.reason.empty());
	CHECK(!made.bytes.empty() && made.bytes == plain.bytes);
}
