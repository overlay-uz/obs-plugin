/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "dual_format.hpp"

#include <nlohmann/json.hpp>

#include <obs-frontend-api.h>
#include <util/config-file.h>

#include "../core/frame.hpp"
#include "frontend_gate.hpp"

namespace overlay {

namespace {

const char *const SECTION = "Stream1";
const char *const ENABLED_KEY = "EnableMultitrackVideo";
const char *const CANVAS_KEY = "MultitrackExtraCanvas";
const char *const CONFIGURATION_URL = "multitrack_video_configuration_url";
const char *const OWN_SECTION = "OverlayUz";
const char *const OWN_KEY = "DualFormatOwn";

bool has_configuration_url()
{
	obs_service_t *service = streaming_service();

	if (service == nullptr) {
		return false;
	}

	obs_data_t *settings = obs_service_get_settings(service);
	bool has = obs_data_has_user_value(settings, CONFIGURATION_URL);

	obs_data_release(settings);

	return has;
}

} // namespace

vertical::DualFacts dual_facts(const std::string &canvas_uuid)
{
	vertical::DualFacts facts;
	config_t *profile = obs_frontend_get_profile_config();

	facts.streaming = obs_frontend_streaming_active();
	facts.has_multitrack_url = has_configuration_url();
	facts.our_uuid = canvas_uuid;

	if (profile != nullptr) {
		const char *canvas = config_get_string(profile, SECTION, CANVAS_KEY);

		facts.enabled = config_get_bool(profile, SECTION, ENABLED_KEY);
		facts.own = config_get_bool(profile, OWN_SECTION, OWN_KEY);
		facts.extra_canvas = canvas != nullptr ? canvas : "";
	}

	return facts;
}

Answer apply_dual(const vertical::DualFacts &facts, const vertical::DualPlan &plan)
{
	Answer answer;
	config_t *profile = obs_frontend_get_profile_config();

	answer.ready = true;

	if (plan.code != 0 || profile == nullptr) {
		answer.code = plan.code != 0 ? plan.code : vertical::NOT_CONFIGURABLE;
		answer.comment = plan.code == vertical::STREAM_RUNNING
					 ? "the stream is running"
					 : "the stream service has no enhanced broadcasting";

		return answer;
	}

	if (!vertical::plan_writes(facts, plan)) {
		answer.code = SUCCESS_CODE;
		answer.data = nlohmann::json({{"dualFormat", vertical::dual_word(facts)}}).dump();

		return answer;
	}

	if (plan.set_canvas) {
		config_set_string(profile, SECTION, CANVAS_KEY, facts.our_uuid.c_str());
	}

	if (plan.remove_canvas) {
		config_remove_value(profile, SECTION, CANVAS_KEY);
	}

	if (plan.set_enabled) {
		config_set_bool(profile, SECTION, ENABLED_KEY, plan.enabled);
	}

	config_set_bool(profile, OWN_SECTION, OWN_KEY, plan.own);
	config_save_safe(profile, "tmp", nullptr);

	vertical::DualFacts now = dual_facts(facts.our_uuid);

	answer.code = SUCCESS_CODE;
	answer.data = nlohmann::json({{"dualFormat", vertical::dual_word(now)}}).dump();

	return answer;
}

} // namespace overlay
