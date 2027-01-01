/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "clip_mp4_made.hpp"
#include "testing.hpp"

/* Звук клипа: место против картинки, спрятанный кадр разгона, звук, который начался или кончился не с картинкой. */

using namespace overlay::clip_kit;

OVERLAY_TEST(TheSoundOfAClipFarFromTheStartKeepsItsPlace)
{
	VideoShape shape = long_shape();

	shape.frames = 3600; // две минуты: сдвиг, который растёт, здесь виден

	check_window({video_track(shape), sound_track(5625)}, {115'300, 4000});
	check_window({video_track(shape), sound_track(5625)}, {61'017, 30'000});
}

OVERLAY_TEST(TheLeadInFrameOfTheSoundIsInTheFileAndHidden)
{
	Made made = make(raw_bytes(long_raw()), {7000, 5000});

	CHECK(made.sound.frames.size() == made.sound.shown.size() + 1);
	CHECK(!made.sound.frames.empty() && made.sound.frames.front().bytes == "a0327.....");
	CHECK(!made.sound.shown.empty() && made.sound.shown.front().bytes == "a0328......");
}

OVERLAY_TEST(SoundThatStartsAfterThePictureStaysLate)
{
	Track sound = sound_track(900);

	sound.edits.insert(sound.edits.begin(), {500, -1});

	std::string raw = raw_bytes({video_track(long_shape()), sound});
	Made first = make(raw, {0, 6000});
	Made later = make(raw, {8000, 6000});

	CHECK(sound_stays(first, {0, 500'000}));
	CHECK(!first.sound.shown.empty() && first.sound.shown.front().bytes == "a0000");
	CHECK(sound_stays(later, {8'000'000, 500'000}));
	CHECK(sound_covers(later));
}

OVERLAY_TEST(SoundThatEndsBeforeThePictureEndsThereInTheClipToo)
{
	Made made = make(raw_bytes({video_track(long_shape()), sound_track(700)}), {12'000, 6000});

	CHECK(made.cut.reason.empty());
	CHECK(sound_stays(made, {12'000'000}));
	CHECK(!made.sound.shown.empty() && made.sound.shown.back().bytes == "a0699......");
	CHECK(made.video.length_us == 6'000'000);
}

OVERLAY_TEST(SilenceWithFramesOfOneSizeIsCut)
{
	std::vector<Track> tracks = long_raw();

	for (Frame &frame : tracks[1].frames) {
		frame.bytes.resize(12, '.');
	}

	std::string raw = raw_bytes(tracks);

	CHECK(number_at(raw, box_at(raw, "moov/trak/mdia/minf/stbl/stsz", 1).at + 12, 4) == 12);
	check_window(tracks, {7400, 5033});
}

OVERLAY_TEST(SoundOf44100KeepsItsPlaceFarFromTheStart)
{
	VideoShape shape = long_shape();

	shape.frames = 3600;
	check_window({video_track(shape), sound_track(5168, 44'100)}, {113'300, 5000});
}

OVERLAY_TEST(AWindowAfterTheEndOfTheSoundGivesAClipWithoutASoundTrack)
{
	Made made = make(raw_bytes({video_track(long_shape()), sound_track(300)}), {12'000, 6000});

	CHECK(made.cut.reason.empty());
	CHECK(made.video.shown.size() == 180);
	CHECK(read_tracks(made.bytes).size() == 1);
}

OVERLAY_TEST(SoundThatStartsAfterTheWindowGivesAClipWithoutASoundTrack)
{
	Track sound = sound_track(300);

	sound.edits.insert(sound.edits.begin(), {8000, -1});

	Made made = make(raw_bytes({video_track(long_shape()), sound}), {0, 5000});

	CHECK(made.cut.reason.empty());
	CHECK(made.video.shown.size() == 150);
	CHECK(read_tracks(made.bytes).size() == 1);
}

OVERLAY_TEST(AFrameOfSoundThatTheRawHidesIsNotHeardInTheClip)
{
	Track sound = sound_track(300);

	sound.edits[0].duration = 5995; // правка кончает звук посреди кадра a0281, а клип начинается за ней, в нём же

	Made made = make(raw_bytes({video_track(long_shape()), sound}), {6000, 5000});

	CHECK(made.cut.reason.empty());
	CHECK(read_tracks(made.bytes).size() == 1);
}
