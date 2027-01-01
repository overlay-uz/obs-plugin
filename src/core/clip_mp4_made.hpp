/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <atomic>
#include <string>
#include <vector>

#include "clip_mp4.hpp"
#include "clip_mp4_kit.hpp"

namespace overlay::clip_kit {

/* Клип одного окна рядом с тем, что в нём должно быть: общая часть тестов картинки и звука. */

const std::atomic<bool> GOING{false}; // слово «хватит», которое никто не говорит
const long long SOUND_SLIP_US = 1000; // правка звука точна до такта; кадр AAC — 21,4 мс

/* Made — клип одного окна: итог и дорожки, прочитанные обратно. */
struct Made {
	clip::Cut cut;
	std::string bytes;
	std::vector<std::string> files;
	ReadTrack video;
	ReadTrack sound;
};

Made make(const std::string &raw, const clip::Window &window);

/* SoundPlace — где звук стоит в исходнике: начало клипа в нём, опоздание дорожки, её частота. */
struct SoundPlace {
	long long start_us = 0;
	long long late_us = 0;
	long long rate = 48'000;
};

/* sound_stays — каждый показанный кадр звука стоит против картинки там же, где в исходнике; дыр нет. */
bool sound_stays(const Made &made, const SoundPlace &place);

/* sound_covers — звук идёт от первого показанного кадра до конца последнего. */
bool sound_covers(const Made &made);

/* check_window — окно целиком: картинка, звук, длина. */
void check_window(const std::vector<Track> &tracks, const clip::Window &window);

/* long_shape — 20 с при 30 кадрах в секунду, ключевой кадр раз в секунду; long_raw — она же со звуком. */
VideoShape long_shape();
std::vector<Track> long_raw();

} // namespace overlay::clip_kit
