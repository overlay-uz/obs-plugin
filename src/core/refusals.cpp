/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "refusals.hpp"

namespace overlay {

namespace {

const Clock::duration LINE_PERIOD = std::chrono::minutes(1);

} // namespace

bool RefusalTally::note(const std::string &type, int code, Clock::time_point now)
{
	waiting.count++;
	waiting.type = type;
	waiting.code = code;

	if (ever && now - last_written < LINE_PERIOD) {
		return false;
	}

	ever = true;
	last_written = now;
	written = waiting;
	waiting = RefusalLine();

	return true;
}

} // namespace overlay
