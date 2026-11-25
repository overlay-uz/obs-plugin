/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "facts.hpp"

#include <obs-frontend-api.h>
#include <obs.h>

namespace overlay {

namespace {

const int DEPTH_LIMIT = 16; // вложенность сцен; петлю сцен OBS не допускает, предел — на всякий случай

/* Walk — обход сцены программы в поисках `target`. */
struct Walk {
	const obs_source_t *target;
	int depth;
	bool found;
};

/* find_source — источник по uuid, иначе по имени; вызывающий отпускает его. */
obs_source_t *find_source(const SceneRef &ref)
{
	if (!ref.uuid.empty()) {
		return obs_get_source_by_uuid(ref.uuid.c_str());
	}

	return ref.name.empty() ? nullptr : obs_get_source_by_name(ref.name.c_str());
}

/* visit_item — элемент сцены: это искомая сцена или вложенная, где она ещё может быть. */
bool visit_item(obs_scene_t *, obs_sceneitem_t *item, void *param)
{
	Walk *walk = static_cast<Walk *>(param);
	obs_source_t *source = obs_sceneitem_get_source(item);

	if (source == walk->target) {
		walk->found = true;

		return false;
	}

	obs_scene_t *nested = obs_group_or_scene_from_source(source);

	if (nested != nullptr && walk->depth < DEPTH_LIMIT) {
		walk->depth++;
		obs_scene_enum_items(nested, visit_item, walk);
		walk->depth--;
	}

	return !walk->found;
}

/* within_program — сцена — это сцена программы или вложена в неё (сценой или группой). */
bool within_program(const SceneRef &ref)
{
	obs_source_t *target = find_source(ref);

	if (target == nullptr) {
		return false;
	}

	obs_source_t *program = obs_frontend_get_current_scene();
	bool is_scene_like = obs_group_or_scene_from_source(target) != nullptr;
	Walk walk = {target, 0, program == target};

	if (program != nullptr && is_scene_like && !walk.found) {
		obs_scene_t *scene = obs_group_or_scene_from_source(program);

		if (scene != nullptr) {
			obs_scene_enum_items(scene, visit_item, &walk);
		}
	}

	obs_source_release(program);
	obs_source_release(target);

	return is_scene_like && walk.found;
}

/* input_facts — вид входа и адрес из его настроек. */
InputFacts input_facts(const SceneRef &ref)
{
	InputFacts facts;
	obs_source_t *source = find_source(ref);

	if (source == nullptr) {
		return facts;
	}

	const char *kind = obs_source_get_unversioned_id(source);
	obs_data_t *settings = obs_source_get_settings(source);
	const char *url = settings == nullptr ? nullptr : obs_data_get_string(settings, "url");

	facts.found = true;
	facts.kind = kind == nullptr ? "" : kind;
	facts.url = url == nullptr ? "" : url;

	obs_data_release(settings);
	obs_source_release(source);

	return facts;
}

} // namespace

ObsFacts obs_facts()
{
	ObsFacts facts;

	facts.input = input_facts;
	facts.within_program = within_program;

	return facts;
}

} // namespace overlay
