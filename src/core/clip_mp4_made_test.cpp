/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "clip_mp4_made.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

#include "testing.hpp"

namespace overlay::clip_kit {

namespace {

using clip::Window;

/* Wanted — что должно быть в клипе: имена кадров по показу и начало клипа в исходнике, мкс. */
struct Wanted {
	std::vector<std::string> names;
	long long start_us = 0;
};

Wanted wanted_of(const Track &video, const Window &window)
{
	long long origin = video.edits.back().media;
	long long start = -1;
	std::vector<std::pair<long long, std::string>> shown;

	auto ticks = [origin](const Frame &frame) {
		return frame.dts + frame.shift - origin;
	};

	for (const Frame &frame : video.frames) {
		if (frame.key && ticks(frame) * 1000 <= window.from_ms * video.scale) {
			start = std::max(start, ticks(frame));
		}
	}

	for (const Frame &frame : video.frames) {
		if (ticks(frame) >= start && ticks(frame) * 1000 < (window.from_ms + window.ms) * video.scale) {
			shown.push_back({ticks(frame), frame.bytes});
		}
	}

	std::sort(shown.begin(), shown.end());

	Wanted wanted;

	wanted.start_us = start * 1'000'000 / video.scale;

	for (const auto &one : shown) {
		wanted.names.push_back(one.second);
	}

	return wanted;
}

} // namespace

Made make(const std::string &raw, const Window &window)
{
	Folder folder;
	Made made;

	made.cut = clip::cut(folder.write("raw.mp4", raw), folder.path / "clip.mp4", window, GOING);
	made.bytes = folder.read("clip.mp4");
	made.files = folder.names();
	made.video = track_of(made.bytes, "vide");
	made.sound = track_of(made.bytes, "soun");

	return made;
}

bool sound_stays(const Made &made, const SoundPlace &place)
{
	int before = -1;

	for (const Shown &shown : made.sound.shown) {
		int index = std::atoi(shown.bytes.substr(1, 4).c_str());
		long long raw_us = place.late_us + index * 1024LL * 1'000'000 / place.rate;

		if (std::llabs(shown.at_us - (raw_us - place.start_us)) > SOUND_SLIP_US ||
		    (before >= 0 && index != before + 1)) {
			std::printf("  %s at %lld us, wanted %lld us\n", shown.bytes.c_str(), shown.at_us,
				    raw_us - place.start_us);

			return false;
		}

		before = index;
	}

	return !made.sound.shown.empty();
}

bool sound_covers(const Made &made)
{
	return !made.sound.shown.empty() && made.sound.shown.front().at_us <= 0 &&
	       made.sound.shown.back().end_us >= made.video.length_us &&
	       std::llabs(made.sound.length_us - made.video.length_us) <= SOUND_SLIP_US;
}

void check_window(const std::vector<Track> &tracks, const Window &window)
{
	Made made = make(raw_bytes(tracks), window);
	Wanted wanted = wanted_of(tracks[0], window);

	CHECK(made.cut.reason.empty());
	CHECK(names_of(made.video.shown) == wanted.names);
	CHECK(!made.video.shown.empty() && made.video.shown.front().at_us == 0);
	CHECK(made.cut.bytes == (long long)made.bytes.size());
	CHECK(std::llabs(made.cut.ms * 1000 - made.video.length_us) <= 1000);

	if (tracks.size() > 1) {
		CHECK(sound_stays(made, {wanted.start_us, 0, tracks[1].scale}));
		CHECK(sound_covers(made));
	}
}

VideoShape long_shape()
{
	VideoShape shape;

	shape.frames = 600; // 20 с при 30 кадрах в секунду, ключевой кадр раз в секунду

	return shape;
}

std::vector<Track> long_raw()
{
	return {video_track(long_shape()), sound_track(940)};
}

} // namespace overlay::clip_kit
