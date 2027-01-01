/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "clip_name.hpp"

#include <cstdint>
#include <ctime>

namespace overlay::clip {

namespace {

const uint32_t BROKEN = 0xFFFD; // байт, что не складывается в знак

/* Letter — знак UTF-8: его код и сколько байт он занял. */
struct Letter {
	uint32_t code = BROKEN;
	size_t bytes = 1;
};

/* Span — отрезок кодов, от первого до последнего. */
struct Span {
	uint32_t first;
	uint32_t last;
};

const Span LETTERS[] = {
	{'0', '9'},       {'A', 'Z'},       {'a', 'z'},
	{0x00C0, 0x00D6}, // латиница с надстрочными знаками, без знаков × и ÷ между отрезками
	{0x00D8, 0x00F6}, {0x00F8, 0x024F}, {0x02BB, 0x02BC}, // ʻ и ʼ узбекского письма
	{0x0400, 0x0481},                                     // кириллица без её надстрочных знаков
	{0x048A, 0x052F}, {0x1E00, 0x1EFF},
};

const char32_t MARKS[] = U" ·-_(),.'+!";

/* length_of — сколько байт у знака по его первому байту; продолжение или мусор — 0. */
size_t length_of(unsigned char lead)
{
	if (lead < 0x80) {
		return 1;
	}

	if (lead >= 0xC2 && lead < 0xE0) {
		return 2;
	}

	if (lead >= 0xE0 && lead < 0xF0) {
		return 3;
	}

	return lead >= 0xF0 && lead < 0xF5 ? 4 : 0;
}

Letter letter_at(const std::string &text, size_t at)
{
	unsigned char lead = static_cast<unsigned char>(text[at]);
	size_t length = length_of(lead);

	if (length == 0 || at + length > text.size()) {
		return Letter();
	}

	uint32_t code = length == 1 ? lead : lead & (0xFFu >> (length + 1));

	for (size_t i = 1; i < length; i++) {
		unsigned char next = static_cast<unsigned char>(text[at + i]);

		if ((next & 0xC0) != 0x80) {
			return Letter();
		}

		code = (code << 6) | (next & 0x3F);
	}

	return {code, length};
}

bool allowed(uint32_t code)
{
	for (const Span &span : LETTERS) {
		if (code >= span.first && code <= span.last) {
			return true;
		}
	}

	for (char32_t mark : MARKS) {
		if (mark != 0 && code == mark) {
			return true;
		}
	}

	return false;
}

std::tm local_time(std::time_t seconds)
{
	std::tm local = {};

#ifdef _WIN32
	localtime_s(&local, &seconds);
#else
	localtime_r(&seconds, &local);
#endif

	return local;
}

} // namespace

std::string clean_name(const std::string &text)
{
	std::string name;
	size_t letters = 0;

	for (size_t at = 0; at < text.size() && letters < NAME_LIMIT;) {
		Letter letter = letter_at(text, at);
		std::string piece = allowed(letter.code) ? text.substr(at, letter.bytes) : " ";
		bool leading = name.empty() && (piece == " " || piece == ".");
		bool doubled = piece == " " && !name.empty() && name.back() == ' ';

		at += letter.bytes;

		if (!leading && !doubled) {
			name += piece;
			letters++;
		}
	}

	while (!name.empty() && (name.back() == ' ' || name.back() == '.')) {
		name.pop_back();
	}

	return name;
}

std::string local_stamp(long long wall_ms)
{
	std::tm local = local_time(static_cast<std::time_t>(wall_ms / 1000));
	char text[32] = "";

	std::strftime(text, sizeof(text), "%Y-%m-%d %H-%M", &local);

	return text;
}

std::string file_stem(long long wall_ms, const std::string &name)
{
	std::string cleaned = clean_name(name);

	return local_stamp(wall_ms) + (cleaned.empty() ? "" : " " + cleaned);
}

std::filesystem::path free_path(const std::filesystem::path &folder, const std::string &stem)
{
	std::filesystem::path path = folder / std::filesystem::u8path(stem + ".mp4");
	std::error_code error;

	for (int i = 2; std::filesystem::exists(path, error); i++) {
		path = folder / std::filesystem::u8path(stem + " (" + std::to_string(i) + ").mp4");
	}

	return path;
}

} // namespace overlay::clip
