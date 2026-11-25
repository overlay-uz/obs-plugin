/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "cue_wav.hpp"

#include <cstdint>
#include <fstream>
#include <sstream>

#include "testing.hpp"

#ifndef OVERLAY_SOUNDS_DIR
#define OVERLAY_SOUNDS_DIR "../../data/sounds"
#endif

namespace {

/* Chunk — чанк RIFF: имя и тело. */
struct Chunk {
	std::string id;
	std::string body;
};

std::string little(uint32_t value, size_t width)
{
	std::string bytes;

	for (size_t i = 0; i < width; i++) {
		bytes.push_back(static_cast<char>((value >> (8 * i)) & 0xFF));
	}

	return bytes;
}

/* FormatSpec — поля чанка `fmt ` для теста. */
struct FormatSpec {
	uint32_t tag = 1;
	uint32_t channels = 1;
	uint32_t rate = 48000;
	uint32_t bits = 16;
};

std::string format_chunk(const FormatSpec &spec)
{
	uint32_t block = spec.channels * spec.bits / 8;

	return little(spec.tag, 2) + little(spec.channels, 2) + little(spec.rate, 4) + little(spec.rate * block, 4) +
	       little(block, 2) + little(spec.bits, 2);
}

std::string samples_of(const std::vector<int16_t> &samples)
{
	std::string bytes;

	for (int16_t sample : samples) {
		bytes += little(static_cast<uint16_t>(sample), 2);
	}

	return bytes;
}

std::string wav(const std::vector<Chunk> &chunks)
{
	std::string body = "WAVE";

	for (const Chunk &chunk : chunks) {
		body += chunk.id + little(static_cast<uint32_t>(chunk.body.size()), 4) + chunk.body;

		if (chunk.body.size() % 2 == 1) {
			body.push_back('\0');
		}
	}

	return "RIFF" + little(static_cast<uint32_t>(body.size()), 4) + body;
}

std::string shipped(const std::string &name)
{
	std::ifstream file(std::string(OVERLAY_SOUNDS_DIR) + "/" + name, std::ios::binary);
	std::ostringstream bytes;

	bytes << file.rdbuf();

	return bytes.str();
}

} // namespace

OVERLAY_TEST(MonoPcmSixteenBitIsRead)
{
	std::string bytes = wav({{"fmt ", format_chunk({})}, {"data", samples_of({0, 16384, -32768, 32767})}});

	std::optional<overlay::cue::Sound> sound = overlay::cue::read_wav(bytes);

	CHECK(sound.has_value());
	CHECK(sound->rate == 48000);
	CHECK(sound->samples.size() == 4);
	CHECK(sound->samples[1] == 0.5F);
	CHECK(sound->samples[2] == -1.0F);
}

OVERLAY_TEST(OtherChunksAreSkippedWithTheirPadding)
{
	std::string bytes =
		wav({{"LIST", "odd"}, {"fmt ", format_chunk({})}, {"JUNK", "xx"}, {"data", samples_of({8192})}});

	std::optional<overlay::cue::Sound> sound = overlay::cue::read_wav(bytes);

	CHECK(sound.has_value() && sound->samples.size() == 1 && sound->samples[0] == 0.25F);
}

OVERLAY_TEST(AnotherFormatIsRefused)
{
	FormatSpec stereo;
	FormatSpec floats;
	FormatSpec slow;

	stereo.channels = 2;
	floats.tag = 3;
	floats.bits = 32;
	slow.rate = 4000;

	CHECK(!overlay::cue::read_wav(wav({{"fmt ", format_chunk(stereo)}, {"data", samples_of({1, 2})}})));
	CHECK(!overlay::cue::read_wav(wav({{"fmt ", format_chunk(floats)}, {"data", samples_of({1, 2})}})));
	CHECK(!overlay::cue::read_wav(wav({{"fmt ", format_chunk(slow)}, {"data", samples_of({1})}})));
	CHECK(!overlay::cue::read_wav(wav({{"data", samples_of({1})}})));
	CHECK(!overlay::cue::read_wav("RIFF\x04\0\0\0WAVX"));
	CHECK(!overlay::cue::read_wav(""));
}

OVERLAY_TEST(TruncatedDataIsRefused)
{
	std::string bytes = wav({{"fmt ", format_chunk({})}, {"data", samples_of({1, 2, 3, 4})}});

	CHECK(!overlay::cue::read_wav(bytes.substr(0, bytes.size() - 2)).has_value());
}

OVERLAY_TEST(SoundLongerThanFiveSecondsIsRefused)
{
	FormatSpec slow;

	slow.rate = 8000;

	std::vector<int16_t> five(8000 * 5, 1);
	std::vector<int16_t> longer(8000 * 5 + 1, 1);

	CHECK(overlay::cue::read_wav(wav({{"fmt ", format_chunk(slow)}, {"data", samples_of(five)}})).has_value());
	CHECK(!overlay::cue::read_wav(wav({{"fmt ", format_chunk(slow)}, {"data", samples_of(longer)}})).has_value());
}

OVERLAY_TEST(ShippedCuesAreReadAsShortSoundsAtFortyEightKilohertz)
{
	for (const char *name : {"dock-hub.wav", "dock-health.wav"}) {
		std::optional<overlay::cue::Sound> sound = overlay::cue::read_wav(shipped(name));

		CHECK(sound.has_value());
		CHECK(sound.has_value() && sound->rate == 48000);
		CHECK(sound.has_value() && sound->samples.size() > 4800 && sound->samples.size() < 48000);
	}
}
