/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "queue.hpp"

#include <utility>

namespace overlay {

bool is_heavy(const std::string &type)
{
	return type == "OverlayCameraShot";
}

bool WorkQueue::push(const std::string &type, std::string frame)
{
	bool heavy = is_heavy(type);

	if (jobs.size() >= TOTAL_LIMIT || (heavy && heavy_count >= HEAVY_LIMIT)) {
		return false;
	}

	jobs.push_back({std::move(frame), heavy});

	if (heavy) {
		heavy_count++;
	}

	return true;
}

bool WorkQueue::pop(std::string &frame)
{
	if (jobs.empty()) {
		return false;
	}

	Job job = std::move(jobs.front());

	jobs.pop_front();

	if (job.heavy) {
		heavy_count--;
	}

	frame = std::move(job.frame);

	return true;
}

void WorkQueue::clear()
{
	jobs.clear();
	heavy_count = 0;
}

} // namespace overlay
