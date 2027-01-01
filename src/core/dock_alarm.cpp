/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "dock_alarm.hpp"

#include <algorithm>

namespace overlay::dock {

bool CueGate::open(const std::vector<std::string> &troubles, Clock::time_point now)
{
	bool fresh = std::any_of(troubles.begin(), troubles.end(), [this](const std::string &name) {
		return std::find(known.begin(), known.end(), name) == known.end();
	});

	known = troubles;

	if (fresh) {
		times = 0;
	}

	std::optional<Clock::time_point> next = due();

	if (troubles.empty() || (next.has_value() && now < *next)) {
		return false;
	}

	times++;
	played = now;

	return true;
}

std::optional<Clock::time_point> CueGate::due() const
{
	if (known.empty() || times == 0) {
		return std::nullopt;
	}

	return played + CUE_PAUSES[std::min(times, CUE_PAUSES.size()) - 1];
}

void ServerAlarm::lost(Clock::time_point now)
{
	link.lost(now);
}

void ServerAlarm::found()
{
	link.found();
}

void ServerAlarm::seen(const std::string &now_life, Clock::time_point now)
{
	if (!life.empty() && now_life != life) {
		restarts.push_back(now);
	}

	life = now_life;
	restarts.erase(std::remove_if(restarts.begin(), restarts.end(),
				      [now](Clock::time_point at) { return now - at >= RESTART_WINDOW; }),
		       restarts.end());
}

void ServerAlarm::forget()
{
	*this = ServerAlarm();
}

bool ServerAlarm::down(Clock::time_point now) const
{
	return link.standing(now);
}

bool ServerAlarm::looping(Clock::time_point now) const
{
	auto recent = std::count_if(restarts.begin(), restarts.end(),
				    [now](Clock::time_point at) { return now - at < RESTART_WINDOW; });

	return static_cast<size_t>(recent) >= RESTART_ALARM_COUNT;
}

bool ServerAlarm::met() const
{
	return !life.empty();
}

bool ServerAlarm::ring(Clock::time_point now)
{
	std::vector<std::string> troubles;

	if (met() && down(now)) {
		troubles.push_back("lost");
	}

	if (looping(now)) {
		troubles.push_back("restarts");
	}

	return cue.open(troubles, now);
}

std::optional<Clock::time_point> ServerAlarm::due(Clock::time_point now) const
{
	std::optional<Clock::time_point> soonest;

	for (std::optional<Clock::time_point> moment : {link.due(), cue.due()}) {
		if (moment.has_value() && *moment > now) {
			soonest = soonest.has_value() ? std::min(*soonest, *moment) : moment;
		}
	}

	return soonest;
}

} // namespace overlay::dock
