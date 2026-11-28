/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "setup_scene.hpp"

#include <vector>

#include <graphics/vec2.h>
#include <obs.h>

#include "../core/frame.hpp"

namespace overlay {

namespace {

const int PROCESSING_FAILED = 702; // obs-websocket: RequestProcessingFailed

Answer failure(int code, const char *comment)
{
	Answer answer;

	answer.ready = true;
	answer.code = code;
	answer.comment = comment;

	return answer;
}

/* found_of — что стоит в OBS под этим именем: вид и адрес браузера. */
setup::Found found_of(obs_source_t *source)
{
	setup::Found found;

	if (source == nullptr) {
		return found;
	}

	found.exists = true;
	found.kind = obs_source_get_id(source);

	obs_data_t *settings = obs_source_get_settings(source);

	found.url = obs_data_get_string(settings, "url");
	obs_data_release(settings);

	return found;
}

/* placed — элемент источника во весь холст, сверху или снизу сцены, включён. */
void placed(obs_scene_t *scene, obs_source_t *source, bool bottom)
{
	obs_video_info video = {};
	obs_sceneitem_t *item = obs_scene_find_source(scene, obs_source_get_name(source));

	if (item == nullptr) {
		item = obs_scene_add(scene, source);
	}

	if (item == nullptr) {
		return;
	}

	obs_get_video_info(&video);

	vec2 position = {};
	vec2 bounds = {};

	bounds.x = static_cast<float>(video.base_width);
	bounds.y = static_cast<float>(video.base_height);
	obs_sceneitem_defer_update_begin(item);
	obs_sceneitem_set_rot(item, 0.0f);
	obs_sceneitem_set_pos(item, &position);
	obs_sceneitem_set_alignment(item, OBS_ALIGN_LEFT | OBS_ALIGN_TOP);
	obs_sceneitem_set_bounds_type(item, OBS_BOUNDS_STRETCH);
	obs_sceneitem_set_bounds_alignment(item, OBS_ALIGN_LEFT | OBS_ALIGN_TOP);
	obs_sceneitem_set_bounds(item, &bounds);
	obs_sceneitem_defer_update_end(item);
	obs_sceneitem_set_order(item, bottom ? OBS_ORDER_MOVE_BOTTOM : OBS_ORDER_MOVE_TOP);
	obs_sceneitem_set_visible(item, true);
}

/* written — источник создан или обновлён настройками ядра; пусто — OBS его не создал. */
obs_source_t *written(const setup::Source &wanted, obs_source_t *existing)
{
	obs_data_t *settings = obs_data_create_from_json(setup::browser_settings(wanted).c_str());
	obs_source_t *source = existing;

	if (existing != nullptr) {
		obs_source_update(existing, settings);
		obs_source_get_ref(existing);
	} else {
		source = obs_source_create(setup::BROWSER_KIND, wanted.name.c_str(), settings, nullptr);
	}

	obs_data_release(settings);

	return source;
}

void release_all(const std::vector<obs_source_t *> &sources)
{
	for (obs_source_t *source : sources) {
		obs_source_release(source);
	}
}

/* Plan — два источника: какими быть, что стоит под их именами, что с каждым делать. */
struct Plan {
	std::vector<setup::Source> wanted;
	std::vector<obs_source_t *> existing;
	std::vector<setup::Step> steps;
};

/* apply — источники по шагам и их элементы в сцене; шаги уже без отказов. */
Answer apply(obs_scene_t *scene, const Plan &plan)
{
	for (size_t i = 0; i < plan.wanted.size(); i++) {
		obs_source_t *source = written(plan.wanted[i], plan.existing[i]);

		if (source == nullptr) {
			return failure(PROCESSING_FAILED, "OBS did not create a browser source");
		}

		placed(scene, source, plan.wanted[i].bottom);
		obs_source_release(source);
	}

	Answer answer;

	answer.ready = true;
	answer.code = SUCCESS_CODE;
	answer.data = setup::answer_data(plan.steps);

	return answer;
}

} // namespace

Answer setup_scene(const setup::Ask &ask, const AppOrigin &origin)
{
	obs_source_t *scene_source = obs_get_source_by_name(ask.scene.c_str());
	obs_scene_t *scene = scene_source != nullptr ? obs_scene_from_source(scene_source) : nullptr;

	if (scene == nullptr) {
		obs_source_release(scene_source);

		return failure(setup::SCENE_NOT_FOUND, "no scene of that name");
	}

	Plan plan;

	plan.wanted = setup::sources_of(ask);

	for (const setup::Source &source : plan.wanted) {
		plan.existing.push_back(obs_get_source_by_name(source.name.c_str()));
		plan.steps.push_back(setup::step_for(found_of(plan.existing.back()), origin));
	}

	Answer answer = failure(setup::NAME_TAKEN, "a source of our name is not our browser page");

	if (plan.steps[0] != setup::Step::Refuse && plan.steps[1] != setup::Step::Refuse) {
		answer = apply(scene, plan);
	}

	release_all(plan.existing);
	obs_source_release(scene_source);

	return answer;
}

} // namespace overlay
