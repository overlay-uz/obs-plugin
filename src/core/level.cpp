/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "level.hpp"

#include <algorithm>
#include <cmath>

#include <nlohmann/json.hpp>

namespace overlay {

float level_of(float peak_db)
{
	if (std::isnan(peak_db) || peak_db <= SILENCE_DB) {
		return 0.0f;
	}

	if (peak_db >= 0.0f) {
		return 1.0f;
	}

	return (peak_db - SILENCE_DB) / -SILENCE_DB;
}

int bar_of(float level)
{
	if (!(level > 0.0f)) {
		return 0;
	}

	if (level >= 1.0f) {
		return BAR_TOP;
	}

	return static_cast<int>(std::lround(level * static_cast<float>(BAR_TOP)));
}

MicAim::MicAim()
{
	next.off = true;
	waiting = true;
}

void MicAim::aim(const MicTarget &target)
{
	{
		std::lock_guard<std::mutex> lock(mutex);

		next = target;
		waiting = true;
	}

	wake.notify_all();
}

bool MicAim::take(MicTarget &target)
{
	std::lock_guard<std::mutex> lock(mutex);

	if (!waiting) {
		return false;
	}

	waiting = false;
	target = next;

	return true;
}

void MicAim::wait(const std::optional<Clock::time_point> &until)
{
	std::unique_lock<std::mutex> lock(mutex);
	auto called = [this] {
		return waiting || shut;
	};

	if (until.has_value()) {
		wake.wait_until(lock, *until, called);
	} else {
		wake.wait(lock, called);
	}
}

void MicAim::close()
{
	{
		std::lock_guard<std::mutex> lock(mutex);

		shut = true;
	}

	wake.notify_all();
}

bool MicAim::closed()
{
	std::lock_guard<std::mutex> lock(mutex);

	return shut;
}

std::optional<Clock::time_point> meter_wake(const MeterRest &rest)
{
	if (rest.attached) {
		return rest.next_level;
	}

	if (rest.off) {
		return std::nullopt;
	}

	return std::min(rest.next_attach, rest.next_report);
}

Clock::time_point next_level_at(Clock::time_point due, Clock::time_point now)
{
	return std::max<Clock::time_point>(due + LEVEL_PERIOD, now);
}

MicStep mic_step(const MicTick &tick)
{
	if (tick.off) {
		return tick.attached ? MicStep::Detach : MicStep::Keep;
	}

	return !tick.attached && tick.attach_due ? MicStep::Attach : MicStep::Keep;
}

void PeakHold::hear(float peak_db)
{
	float known = peak.load();

	while (peak_db > known && !peak.compare_exchange_weak(known, peak_db)) {
	}
}

float PeakHold::take()
{
	return peak.exchange(NOTHING_DB);
}

bool PagePace::due(float peak_db, Clock::time_point now)
{
	if (peak_db >= PAGE_QUIET_DB) {
		loud_at = now;
	}

	bool fading = loud_at.has_value() && now - *loud_at < PAGE_TAIL;
	bool pulse = !sent_at.has_value() || now - *sent_at >= PAGE_PULSE;

	if (!fading && !pulse) {
		return false;
	}

	sent_at = now;

	return true;
}

void PagePace::restart()
{
	sent_at.reset();
}

std::string meter_data(const MeterCounts &counts)
{
	float shown_db = std::isfinite(counts.peak_db) ? std::max(counts.peak_db, QUIETEST_DB) : QUIETEST_DB;
	nlohmann::json data = {
		{"sent", counts.sent},           {"failed", counts.failed}, {"code", counts.code},
		{"listening", counts.listening}, {"peak", shown_db},
	};

	return data.dump();
}

} // namespace overlay
