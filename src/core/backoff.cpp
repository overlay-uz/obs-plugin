/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "backoff.hpp"

#include <algorithm>

namespace overlay {

namespace {

const Milliseconds REPLACED_WAIT = std::chrono::minutes(5); // две машины с одним токеном не мигают
const Milliseconds TRY_LATER_WAIT = std::chrono::minutes(5);
const Milliseconds TRY_LATER_SPREAD = std::chrono::minutes(1);
const Milliseconds DEPLOY_SPREAD = std::chrono::seconds(10);

} // namespace

Milliseconds Backoff::next(Clock::time_point now)
{
	if (up && now - since >= STABLE) {
		delay = BASE;
	}

	up = false;

	Milliseconds wait = delay;

	delay = std::min(delay * 2, MAX);

	return wait;
}

void Backoff::opened(Clock::time_point now)
{
	up = true;
	since = now;
}

Redial plan_redial(const RedialInput &input, Backoff &backoff)
{
	Redial redial;

	switch (input.close_code) {
	case CLOSE_TOKEN_GONE:
		redial.again = false;
		redial.drop_token = true;
		break;
	case CLOSE_REPLACED:
		redial.wait = REPLACED_WAIT;
		break;
	case CLOSE_TRY_LATER:
		redial.wait = TRY_LATER_WAIT + input.random(TRY_LATER_SPREAD);
		break;
	case CLOSE_GOING_AWAY:
	case CLOSE_RESTARTING:
		redial.wait = input.random(DEPLOY_SPREAD);
		break;
	default:
		redial.wait = input.random(backoff.next(input.now));
		break;
	}

	return redial;
}

int close_code_of(const char *payload, size_t size)
{
	if (size < 2) {
		return NO_CLOSE_CODE;
	}

	return (static_cast<unsigned char>(payload[0]) << 8) | static_cast<unsigned char>(payload[1]);
}

} // namespace overlay
