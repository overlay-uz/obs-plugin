/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "dock_time.hpp"

#include <algorithm>
#include <chrono>

namespace overlay::dock {

namespace {

const char *const TIME_MARK = "{t}";
const long long SECOND_MS = 1000;

std::string two_digits(long long number)
{
	return (number < 10 ? "0" : "") + std::to_string(number);
}

/* minutes_text — мм:сс; минут бывает и больше 59: отсчёт экрана идёт до 180 минут. */
std::string minutes_text(long long seconds)
{
	return two_digits(seconds / 60) + ":" + two_digits(seconds % 60);
}

} // namespace

void ServerClock::anchor(long long view_at, Clock::time_point moment)
{
	at = view_at;
	received = moment;
	set = true;
}

long long ServerClock::now(Clock::time_point moment) const
{
	if (!set) {
		return 0;
	}

	return at + std::chrono::duration_cast<Milliseconds>(moment - received).count();
}

std::string line_text(const Line &line, long long server_now)
{
	size_t mark = line.text.find(TIME_MARK);

	if (mark == std::string::npos) {
		return line.text;
	}

	long long seconds = 0;

	if (line.until.has_value()) {
		long long left = std::max(0LL, *line.until - server_now);

		seconds = (left + SECOND_MS - 1) / SECOND_MS;
	} else if (line.since.has_value()) {
		seconds = std::max(0LL, server_now - *line.since) / SECOND_MS;
	}

	std::string text = line.text;

	return text.replace(mark, std::string(TIME_MARK).size(), minutes_text(seconds));
}

std::string uptime_text(long long since, long long server_now)
{
	long long seconds = std::max(0LL, server_now - since) / SECOND_MS;

	return std::to_string(seconds / 3600) + ":" + two_digits(seconds / 60 % 60) + ":" + two_digits(seconds % 60);
}

void LinkWatch::lost(Clock::time_point now)
{
	if (!since.has_value()) {
		since = now;
	}
}

void LinkWatch::found()
{
	since.reset();
}

bool LinkWatch::standing(Clock::time_point now) const
{
	return since.has_value() && now - *since >= LINK_ALARM_AFTER;
}

std::optional<Clock::time_point> LinkWatch::due() const
{
	if (!since.has_value()) {
		return std::nullopt;
	}

	return *since + LINK_ALARM_AFTER;
}

} // namespace overlay::dock
