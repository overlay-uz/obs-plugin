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
	std::lock_guard<std::mutex> lock(mutex);

	next = target;
	waiting = true;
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
