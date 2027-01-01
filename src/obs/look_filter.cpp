/* SPDX-License-Identifier: GPL-2.0-or-later */

/* Цветовое пространство — по образцу фильтров OBS 32.0.4 (GPL-2.0-or-later): `color-grade-filter.c`. */

#include "look_filter.hpp"

#include <algorithm>
#include <atomic>

#include <graphics/vec2.h>
#include <obs-module.h>
#include <plugin-support.h>

#include "../core/look_parts.hpp"

namespace overlay::look {

namespace {

const char *const TECHNIQUES[] = {"Grade", "Vhs", "Night", "Scan"}; // по порядку `effect_names`

/* EffectState — собрался ли эффект: ещё не пробовали, собрался, не собрался. */
enum class EffectState { Unknown, Works, Failed };

std::atomic<EffectState> effect_state{EffectState::Unknown};

/* Filter — один фильтр: его источник, эффект и выбор; выбор пишет любой поток, читает графика. */
struct Filter {
	obs_source_t *source = nullptr;
	gs_effect_t *effect = nullptr;
	gs_eparam_t *strength_param = nullptr;
	gs_eparam_t *elapsed_param = nullptr;
	gs_eparam_t *texel_param = nullptr;
	std::atomic<int> technique{0};
	std::atomic<float> strength{0.0f};
	float elapsed = 0.0f; // только поток графики
};

const char *filter_name(void *)
{
	return obs_module_text("LookCamera.Name");
}

void filter_update(void *data, obs_data_t *settings)
{
	Filter *filter = static_cast<Filter *>(data);
	int index = effect_index(obs_data_get_string(settings, "effect"));
	double strength = obs_data_get_double(settings, "strength");

	filter->technique = index < 0 ? 0 : index;
	filter->strength = static_cast<float>(std::clamp(strength, 0.0, STRENGTH_LIMIT));
}

/* load_effect — эффект из `data/`; не собрался — строка в журнал один раз за запуск OBS. */
gs_effect_t *load_effect()
{
	char *path = obs_module_file("effects/overlay-look.effect");

	obs_enter_graphics();

	gs_effect_t *effect = path != nullptr ? gs_effect_create_from_file(path, nullptr) : nullptr;

	obs_leave_graphics();
	bfree(path);

	EffectState was = effect_state.exchange(effect != nullptr ? EffectState::Works : EffectState::Failed);

	if (effect == nullptr && was != EffectState::Failed) {
		obs_log(LOG_WARNING, "the look camera effect did not load: the camera stays as it is");
	}

	return effect;
}

void *filter_create(obs_data_t *settings, obs_source_t *source)
{
	Filter *filter = new Filter();

	filter->source = source;
	filter->effect = load_effect();

	if (filter->effect != nullptr) {
		filter->strength_param = gs_effect_get_param_by_name(filter->effect, "strength");
		filter->elapsed_param = gs_effect_get_param_by_name(filter->effect, "elapsed");
		filter->texel_param = gs_effect_get_param_by_name(filter->effect, "texel");
	}

	filter_update(filter, settings);

	return filter;
}

void filter_destroy(void *data)
{
	Filter *filter = static_cast<Filter *>(data);

	obs_enter_graphics();
	gs_effect_destroy(filter->effect);
	obs_leave_graphics();

	delete filter;
}

void filter_tick(void *data, float seconds)
{
	Filter *filter = static_cast<Filter *>(data);

	// часы шума: остаток от часа, чтобы точность `float` не ушла за долгий эфир
	filter->elapsed = filter->elapsed + seconds > 3600.0f ? 0.0f : filter->elapsed + seconds;
}

/* source_space — пространство цвета камеры из тех, что фильтр понимает; HDR (`GS_CS_709_EXTENDED`) он пропускает. */
gs_color_space source_space(Filter *filter)
{
	const gs_color_space spaces[] = {GS_CS_SRGB, GS_CS_SRGB_16F, GS_CS_709_EXTENDED};

	return obs_source_get_color_space(obs_filter_get_target(filter->source), OBS_COUNTOF(spaces), spaces);
}

/*
 * filter_render — эффект по кадру камеры в его пространстве цвета, смешение премножённой альфы, как у фильтров OBS.
 *
 * Заметки:
 * - Шейдер получает линейный цвет (`OBS_SOURCE_SRGB`), сам переводит его в sRGB для эффекта и обратно.
 */
void filter_render(void *data, gs_effect_t *)
{
	Filter *filter = static_cast<Filter *>(data);
	obs_source_t *target = obs_filter_get_target(filter->source);
	uint32_t width = target != nullptr ? obs_source_get_base_width(target) : 0;
	uint32_t height = target != nullptr ? obs_source_get_base_height(target) : 0;
	float strength = filter->strength;
	gs_color_space space = source_space(filter);
	bool idle = filter->effect == nullptr || strength <= 0.0f || width == 0 || height == 0;

	if (idle || space == GS_CS_709_EXTENDED) {
		obs_source_skip_video_filter(filter->source);

		return;
	}

	if (!obs_source_process_filter_begin_with_color_space(filter->source, gs_get_format_from_space(space), space,
							      OBS_ALLOW_DIRECT_RENDERING)) {
		return;
	}

	vec2 texel;

	vec2_set(&texel, 1.0f / static_cast<float>(width), 1.0f / static_cast<float>(height));
	gs_effect_set_float(filter->strength_param, strength);
	gs_effect_set_float(filter->elapsed_param, filter->elapsed);
	gs_effect_set_vec2(filter->texel_param, &texel);
	gs_blend_state_push();
	gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
	obs_source_process_filter_tech_end(filter->source, filter->effect, 0, 0, TECHNIQUES[filter->technique.load()]);
	gs_blend_state_pop();
}

gs_color_space filter_space(void *data, size_t, const gs_color_space *)
{
	return source_space(static_cast<Filter *>(data));
}

void filter_defaults(obs_data_t *settings)
{
	obs_data_set_default_string(settings, "effect", effect_names().front().c_str());
	obs_data_set_default_double(settings, "strength", 0.0);
}

} // namespace

/*
 * register_filter — вид фильтра; `OBS_SOURCE_CAP_DISABLED` убирает его из меню «+» фильтров OBS
 * (`frontend/dialogs/OBSBasicFilters.cpp:470` в OBS 32.0.4), а создание по API остаётся (так libobs создаёт свой
 * скрытый источник звука, `libobs/obs.c:1215`).
 */
void register_filter()
{
	obs_source_info info = {};

	info.id = FILTER_KIND;
	info.type = OBS_SOURCE_TYPE_FILTER;
	info.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_SRGB | OBS_SOURCE_CAP_DISABLED;
	info.get_name = filter_name;
	info.create = filter_create;
	info.destroy = filter_destroy;
	info.update = filter_update;
	info.get_defaults = filter_defaults;
	info.video_tick = filter_tick;
	info.video_render = filter_render;
	info.video_get_color_space = filter_space;

	obs_register_source(&info);
}

bool effect_works()
{
	return effect_state != EffectState::Failed;
}

} // namespace overlay::look
