/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "target_seal.hpp"

#include "sha256.hpp"

namespace overlay::target_seal {

namespace {

const size_t PRINT_LENGTH = 64;

/* is_print — 64 строчных шестнадцатеричных знака: чужое поле файла отпечатком не станет. */
bool is_print(const std::string &text)
{
	if (text.size() != PRINT_LENGTH) {
		return false;
	}

	for (char symbol : text) {
		bool digit = symbol >= '0' && symbol <= '9';
		bool letter = symbol >= 'a' && symbol <= 'f';

		if (!digit && !letter) {
			return false;
		}
	}

	return true;
}

} // namespace

std::string fingerprint(const std::string &secret, const PrintOf &target)
{
	return hex(hmac_sha256(secret, target.url + "\n" + target.key + "\n" + target.canvas));
}

bool same_text(const std::string &left, const std::string &right)
{
	unsigned char difference = left.size() == right.size() ? 0 : 1;
	size_t longest = left.size() > right.size() ? left.size() : right.size();

	for (size_t i = 0; i < longest; i++) {
		unsigned char one = i < left.size() ? static_cast<unsigned char>(left[i]) : 0;
		unsigned char other = i < right.size() ? static_cast<unsigned char>(right[i]) : 0;

		difference = static_cast<unsigned char>(difference | (one ^ other));
	}

	return difference == 0;
}

Prints::Prints(std::vector<std::string> saved)
{
	for (const std::string &print : saved) {
		if (is_print(print)) {
			add(print);
		}
	}
}

bool Prints::has(const std::string &print) const
{
	bool found = false;

	for (const std::string &known : prints) {
		found = same_text(known, print) || found;
	}

	return found;
}

bool Prints::remove(const std::string &print)
{
	bool found = has(print);
	std::vector<std::string> kept;

	for (const std::string &known : prints) {
		if (!same_text(known, print)) {
			kept.push_back(known);
		}
	}

	prints = kept;

	return found;
}

void Prints::add(const std::string &print)
{
	std::vector<std::string> kept;

	for (const std::string &known : prints) {
		if (!same_text(known, print)) {
			kept.push_back(known);
		}
	}

	kept.push_back(print);

	while (kept.size() > PRINTS_LIMIT) {
		kept.erase(kept.begin());
	}

	prints = kept;
}

} // namespace overlay::target_seal
