/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "url.hpp"

#include <algorithm>
#include <cctype>

namespace overlay {

namespace {

const char *const ALPHABET = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

bool starts_with(const std::string &text, const char *prefix)
{
	return text.rfind(prefix, 0) == 0;
}

/* authority_of — часть адреса между `://` и путём; нет `://` — пусто. */
std::string authority_of(const std::string &url)
{
	size_t scheme_end = url.find("://");

	if (scheme_end == std::string::npos) {
		return "";
	}

	size_t start = scheme_end + 3;
	size_t end = url.find_first_of("/?#", start);

	return url.substr(start, end == std::string::npos ? std::string::npos : end - start);
}

/* host_of — authority → хост в нижнем регистре, без порта; `@` или `\` — пусто. */
std::string host_of(const std::string &authority)
{
	if (authority.find_first_of("@\\") != std::string::npos) {
		return "";
	}

	std::string host = authority.substr(0, authority.rfind(':'));

	std::transform(host.begin(), host.end(), host.begin(),
		       [](unsigned char symbol) { return static_cast<char>(std::tolower(symbol)); });

	return host;
}

int value_of(char symbol)
{
	for (int i = 0; i < 64; i++) {
		if (ALPHABET[i] == symbol) {
			return i;
		}
	}

	return -1;
}

} // namespace

AppOrigin app_origin(const std::string &server)
{
	AppOrigin origin;

	origin.host = host_of(authority_of(server));
	origin.secure = !starts_with(server, "ws://");

	return origin;
}

std::string url_host(const std::string &url)
{
	if (!starts_with(url, "https://") && !starts_with(url, "http://")) {
		return "";
	}

	if (url.find('\\') != std::string::npos) {
		return "";
	}

	return host_of(authority_of(url));
}

bool is_ours(const std::string &url, const AppOrigin &origin)
{
	if (origin.host.empty() || (origin.secure && !starts_with(url, "https://"))) {
		return false;
	}

	return url_host(url) == origin.host;
}

std::string base64_encode(const std::string &bytes)
{
	std::string text;
	size_t i = 0;

	for (; i + 2 < bytes.size(); i += 3) {
		unsigned int chunk = (static_cast<unsigned char>(bytes[i]) << 16) |
				     (static_cast<unsigned char>(bytes[i + 1]) << 8) |
				     static_cast<unsigned char>(bytes[i + 2]);

		text += ALPHABET[(chunk >> 18) & 63];
		text += ALPHABET[(chunk >> 12) & 63];
		text += ALPHABET[(chunk >> 6) & 63];
		text += ALPHABET[chunk & 63];
	}

	size_t left = bytes.size() - i;

	if (left == 0) {
		return text;
	}

	unsigned int chunk = static_cast<unsigned char>(bytes[i]) << 16;

	if (left == 2) {
		chunk |= static_cast<unsigned char>(bytes[i + 1]) << 8;
	}

	text += ALPHABET[(chunk >> 18) & 63];
	text += ALPHABET[(chunk >> 12) & 63];
	text += left == 2 ? ALPHABET[(chunk >> 6) & 63] : '=';
	text += '=';

	return text;
}

std::string base64_decode(const std::string &text, bool &ok)
{
	std::string bytes;
	unsigned int chunk = 0;
	int bits = 0;
	size_t pad = 0;

	ok = text.size() % 4 == 0;

	for (char symbol : text) {
		if (symbol == '=') {
			pad++;

			continue;
		}

		int value = value_of(symbol);

		if (value < 0 || pad > 0) {
			ok = false;

			return "";
		}

		chunk = (chunk << 6) | static_cast<unsigned int>(value);
		bits += 6;

		if (bits >= 8) {
			bits -= 8;
			bytes += static_cast<char>((chunk >> bits) & 255);
		}
	}

	ok = ok && pad <= 2;

	return ok ? bytes : "";
}

} // namespace overlay
