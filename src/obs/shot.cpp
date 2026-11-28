/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "shot.hpp"

#include <graphics/graphics.h>
#include <graphics/vec4.h>
#include <obs.h>

#include "../core/frame.hpp"
#include "../core/luma.hpp"

namespace overlay {

namespace {

const uint32_t SHOT_WIDTH = 64;
const uint32_t SHOT_HEIGHT = 36;
const int PROCESSING_FAILED = 702; // obs-websocket: RequestProcessingFailed

Answer failure(int code, const char *comment)
{
	Answer answer;

	answer.ready = true;
	answer.code = code;
	answer.comment = comment;

	return answer;
}

/* draw_source — источник в текстуру размером со снимок; ложь — текстуру занять не удалось. */
bool draw_source(obs_source_t *source, gs_texrender_t *target)
{
	if (!gs_texrender_begin(target, SHOT_WIDTH, SHOT_HEIGHT)) {
		return false;
	}

	vec4 background;
	float width = static_cast<float>(obs_source_get_width(source));
	float height = static_cast<float>(obs_source_get_height(source));

	vec4_zero(&background);
	gs_clear(GS_CLEAR_COLOR, &background, 0.0f, 0);
	gs_ortho(0.0f, width, 0.0f, height, -100.0f, 100.0f);
	gs_blend_state_push();
	gs_blend_function(GS_BLEND_ONE, GS_BLEND_ZERO);
	obs_source_video_render(source);
	gs_blend_state_pop();
	gs_texrender_end(target);

	return true;
}

/* digest_of — текстура → 144 байта яркости; пусто — кадр не прочитать. */
std::string digest_of(gs_texrender_t *target, gs_stagesurf_t *stage)
{
	std::string digest;
	uint8_t *data = nullptr;
	uint32_t line_size = 0;

	gs_stage_texture(stage, gs_texrender_get_texture(target));

	if (!gs_stagesurface_map(stage, &data, &line_size)) {
		return digest;
	}

	Pixels pixels;

	pixels.data = data;
	pixels.width = static_cast<int>(SHOT_WIDTH);
	pixels.height = static_cast<int>(SHOT_HEIGHT);
	pixels.line_size = static_cast<int>(line_size);

	digest = luma_digest(pixels);
	gs_stagesurface_unmap(stage);

	return digest;
}

std::string take_digest(obs_source_t *source)
{
	std::string digest;

	obs_enter_graphics();

	gs_texrender_t *target = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
	gs_stagesurf_t *stage = gs_stagesurface_create(SHOT_WIDTH, SHOT_HEIGHT, GS_RGBA);

	if (target != nullptr && stage != nullptr && draw_source(source, target)) {
		digest = digest_of(target, stage);
	}

	gs_stagesurface_destroy(stage);
	gs_texrender_destroy(target);

	obs_leave_graphics();

	return digest;
}

} // namespace

Answer camera_shot(const std::string &source_uuid)
{
	obs_source_t *source = obs_get_source_by_uuid(source_uuid.c_str());
	ShotSource facts;

	if (source != nullptr) {
		const char *kind = obs_source_get_unversioned_id(source);

		facts.found = true;
		facts.kind = kind == nullptr ? "" : kind;
		facts.showing = obs_source_showing(source);
		facts.has_picture = obs_source_get_width(source) > 0 && obs_source_get_height(source) > 0;
	}

	ShotVerdict verdict = shot_verdict(facts);
	std::string digest = verdict.code == 0 ? take_digest(source) : "";

	obs_source_release(source);

	if (verdict.code != 0) {
		return failure(verdict.code, verdict.comment);
	}

	if (digest.empty()) {
		return failure(PROCESSING_FAILED, "the source has no picture");
	}

	Answer answer;

	answer.ready = true;
	answer.code = SUCCESS_CODE;
	answer.data = luma_answer(digest);

	return answer;
}

} // namespace overlay
