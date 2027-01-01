/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "scene_hold.hpp"

#include <utility>

namespace overlay {

namespace {

hold::Moment moment_of(enum obs_frontend_event event)
{
	switch (event) {
	case OBS_FRONTEND_EVENT_FINISHED_LOADING:
		return hold::Moment::Loaded;
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGING:
	case OBS_FRONTEND_EVENT_SCRIPTING_SHUTDOWN:
		return hold::Moment::Clearing;
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CLEANUP:
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGED:
		return hold::Moment::Cleared;
	case OBS_FRONTEND_EVENT_EXIT:
		return hold::Moment::Exiting;
	default:
		return hold::Moment::Other;
	}
}

bool add_canvas(void *param, obs_canvas_t *canvas)
{
	obs_canvas_t *kept = obs_canvas_get_ref(canvas);

	if (kept != nullptr) {
		static_cast<std::vector<obs_canvas_t *> *>(param)->push_back(kept);
	}

	return true;
}

bool add_scene(void *param, obs_source_t *scene)
{
	obs_source_t *kept = obs_source_get_ref(scene);

	if (kept != nullptr) {
		static_cast<std::vector<obs_source_t *> *>(param)->push_back(kept);
	}

	return true;
}

/* every_scene — сцены всех холстов, основного тоже; читаются уже без замка списка холстов. */
std::vector<obs_source_t *> every_scene()
{
	std::vector<obs_canvas_t *> canvases;
	std::vector<obs_source_t *> found;

	obs_enum_canvases(add_canvas, &canvases);

	for (obs_canvas_t *canvas : canvases) {
		obs_canvas_enum_scenes(canvas, add_scene, &found);
		obs_canvas_release(canvas);
	}

	return found;
}

} // namespace

void SceneHold::on_frontend_event(enum obs_frontend_event event)
{
	switch (plan.take(moment_of(event))) {
	case hold::Step::Take:
		take();
		break;
	case hold::Step::GiveBack:
		give_back();
		break;
	case hold::Step::Nothing:
		break;
	}
}

/* take — взять все сцены; прежние ссылки, если они ещё здесь, возвращаются. */
void SceneHold::take()
{
	std::vector<obs_source_t *> fresh = every_scene();

	give_back();
	scenes = std::move(fresh);
}

void SceneHold::give_back()
{
	for (obs_source_t *scene : scenes) {
		obs_source_release(scene);
	}

	scenes.clear();
}

} // namespace overlay
