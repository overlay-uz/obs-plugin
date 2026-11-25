/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "dock_input.hpp"

#include <algorithm>
#include <cctype>

namespace overlay::dock {

namespace {

const size_t DIGITS_LIMIT = 12;

std::string trimmed(const std::string &text)
{
	size_t start = text.find_first_not_of(' ');

	if (start == std::string::npos) {
		return "";
	}

	return text.substr(start, text.find_last_not_of(' ') - start + 1);
}

} // namespace

NumberText read_number(const std::string &text, const NumberRange &range)
{
	NumberText read;
	std::string digits = trimmed(text);

	if (digits.empty()) {
		read.fits = true;

		return read;
	}

	bool whole = digits.size() <= DIGITS_LIMIT &&
		     std::all_of(digits.begin(), digits.end(),
				 [](unsigned char symbol) { return std::isdigit(symbol) != 0; });

	if (!whole) {
		return read;
	}

	long long number = std::stoll(digits);

	read.fits = number >= range.min && number <= range.max;
	read.value = number;

	return read;
}

void NumberField::serve(std::optional<long long> value)
{
	served = value;
}

void NumberField::edit(std::optional<long long> value)
{
	local = value;
	editing = true;
}

void NumberField::sent()
{
	local.reset();
	editing = false;
}

std::optional<long long> NumberField::shown() const
{
	return editing ? local : served;
}

void SliderSend::move(int value, Clock::time_point now)
{
	pending = value;
	moved = now;
}

std::optional<int> SliderSend::due(Clock::time_point now)
{
	if (!pending.has_value() || now - moved < SLIDER_QUIET) {
		return std::nullopt;
	}

	std::optional<int> value = pending;

	pending.reset();

	return value;
}

std::optional<Clock::time_point> SliderSend::next() const
{
	if (!pending.has_value()) {
		return std::nullopt;
	}

	return moved + SLIDER_QUIET;
}

} // namespace overlay::dock
