/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "frontend_gate.hpp"

#include <functional>

namespace overlay {

namespace {

frontend::ReadyGate gate;

frontend::Moment moment_of(enum obs_frontend_event event)
{
	switch (event) {
	case OBS_FRONTEND_EVENT_FINISHED_LOADING:
		return frontend::Moment::Loaded;
	case OBS_FRONTEND_EVENT_EXIT:
		return frontend::Moment::Exiting;
	default:
		return frontend::Moment::Other;
	}
}

} // namespace

const frontend::ReadyGate &frontend_gate()
{
	return gate;
}

void take_frontend_event(enum obs_frontend_event event)
{
	gate.take(moment_of(event));
}

obs_output_t *streaming_output()
{
	std::function<obs_output_t *()> work = [] {
		return obs_frontend_get_streaming_output();
	};

	return gate.ask<obs_output_t *>(work, nullptr);
}

obs_service_t *streaming_service()
{
	std::function<obs_service_t *()> work = [] {
		return obs_frontend_get_streaming_service();
	};

	return gate.ask<obs_service_t *>(work, nullptr);
}

} // namespace overlay
