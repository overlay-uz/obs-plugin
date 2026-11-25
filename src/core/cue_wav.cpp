/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "cue_wav.hpp"

#include <cstdint>

namespace overlay::cue {

namespace {

const size_t HEADER = 12; // RIFF, размер, WAVE
const size_t CHUNK_HEAD = 8;
const size_t FORMAT_SIZE = 16;
const uint32_t PCM = 1;
const uint32_t BITS = 16;
const float FULL_SCALE = 32768.0F;

/* Format — то, что нужно из чанка `fmt `. */
struct Format {
	uint32_t tag = 0;
	uint32_t channels = 0;
	uint32_t rate = 0;
	uint32_t bits = 0;
};

uint32_t little(const std::string &bytes, size_t at, size_t width)
{
	uint32_t value = 0;

	for (size_t i = 0; i < width; i++) {
		value |= static_cast<uint32_t>(static_cast<unsigned char>(bytes[at + i])) << (8 * i);
	}

	return value;
}

Format read_format(const std::string &bytes, size_t body)
{
	Format format;

	format.tag = little(bytes, body, 2);
	format.channels = little(bytes, body + 2, 2);
	format.rate = little(bytes, body + 4, 4);
	format.bits = little(bytes, body + 14, 2);

	return format;
}

bool ours(const Format &format)
{
	bool rate_fits = format.rate >= static_cast<uint32_t>(RATE_MIN) &&
			 format.rate <= static_cast<uint32_t>(RATE_MAX);

	return format.tag == PCM && format.channels == 1 && format.bits == BITS && rate_fits;
}

std::optional<Sound> read_samples(const std::string &bytes, size_t body, size_t size, const Format &format)
{
	Sound sound;
	size_t count = size / 2;

	if (!ours(format) || count > static_cast<size_t>(format.rate) * SECONDS_LIMIT) {
		return std::nullopt;
	}

	sound.rate = static_cast<int>(format.rate);
	sound.samples.reserve(count);

	for (size_t i = 0; i < count; i++) {
		auto sample = static_cast<int16_t>(little(bytes, body + i * 2, 2));

		sound.samples.push_back(static_cast<float>(sample) / FULL_SCALE);
	}

	return sound;
}

} // namespace

std::optional<Sound> read_wav(const std::string &bytes)
{
	if (bytes.size() < HEADER || bytes.compare(0, 4, "RIFF") != 0 || bytes.compare(8, 4, "WAVE") != 0) {
		return std::nullopt;
	}

	std::optional<Format> format;
	size_t at = HEADER;

	while (at + CHUNK_HEAD <= bytes.size()) {
		std::string id = bytes.substr(at, 4);
		size_t size = little(bytes, at + 4, 4);
		size_t body = at + CHUNK_HEAD;

		if (size > bytes.size() - body) {
			return std::nullopt;
		}

		if (id == "fmt " && size >= FORMAT_SIZE) {
			format = read_format(bytes, body);
		}

		if (id == "data") {
			return format.has_value() ? read_samples(bytes, body, size, *format) : std::nullopt;
		}

		at = body + size + size % 2;
	}

	return std::nullopt;
}

} // namespace overlay::cue
