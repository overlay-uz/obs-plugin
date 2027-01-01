/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "on_air.hpp"

namespace overlay {

namespace {

bool is_transition(obs_source_t *source)
{
	return source != nullptr && obs_source_get_type(source) == OBS_SOURCE_TYPE_TRANSITION;
}

} // namespace

obs_source_t *drawn_by(obs_source_t *output)
{
	if (!is_transition(output)) {
		return output;
	}

	obs_source_t *active = obs_transition_get_active_source(output);

	obs_source_release(output);

	return active;
}

obs_source_t *program_now()
{
	return drawn_by(obs_get_output_source(0));
}

bool transitioning(obs_source_t *transition)
{
	float time = is_transition(transition) ? obs_transition_get_time(transition) : 0.0f;

	return time > 0.0f && time < 1.0f;
}

} // namespace overlay
