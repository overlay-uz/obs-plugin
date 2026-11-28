/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "program_facts.hpp"

#include <algorithm>
#include <string>

#include <obs-frontend-api.h>

namespace overlay {

namespace {

const char *const SIGNALS[] = {"item_add", "item_remove", "item_visible"};

/* Builder — дерево одного уровня: сцены на пути и все сцены, что попались. */
struct Builder {
	std::vector<std::string> path;
	std::vector<obs_source_t *> &scenes;
	std::vector<vertical::FactItem> items;
};

void build_level(obs_scene_t *scene, Builder &builder);

/* inner_scene — сцена внутри элемента: группа или вложенная сцена; другое — пусто. */
obs_scene_t *inner_scene(obs_sceneitem_t *item)
{
	if (obs_sceneitem_is_group(item)) {
		return obs_sceneitem_group_get_scene(item);
	}

	obs_source_t *source = obs_sceneitem_get_source(item);

	return obs_source_is_scene(source) ? obs_scene_from_source(source) : nullptr;
}

bool add_item(obs_scene_t *, obs_sceneitem_t *item, void *param)
{
	Builder *builder = static_cast<Builder *>(param);
	obs_source_t *source = obs_sceneitem_get_source(item);
	obs_sceneitem_crop crop = {};
	vertical::FactItem fact;

	obs_sceneitem_get_crop(item, &crop);
	fact.source_uuid = obs_source_get_uuid(source);
	fact.visible = obs_sceneitem_visible(item);
	fact.crop.left = static_cast<int>(crop.left);
	fact.crop.top = static_cast<int>(crop.top);
	fact.crop.right = static_cast<int>(crop.right);
	fact.crop.bottom = static_cast<int>(crop.bottom);

	bool cropped = crop.left != 0 || crop.top != 0 || crop.right != 0 || crop.bottom != 0;
	bool bounds_cut = obs_sceneitem_get_bounds_type(item) != OBS_BOUNDS_NONE && obs_sceneitem_get_bounds_crop(item);

	fact.cuts = cropped || bounds_cut;

	obs_scene_t *inner = inner_scene(item);
	bool on_path = std::find(builder->path.begin(), builder->path.end(), fact.source_uuid) != builder->path.end();

	if (inner != nullptr && !on_path && builder->path.size() < vertical::WALK_DEPTH) {
		Builder child = {builder->path, builder->scenes, {}};

		child.path.push_back(fact.source_uuid);
		builder->scenes.push_back(obs_source_get_ref(obs_scene_get_source(inner)));
		build_level(inner, child);
		fact.children = std::move(child.items);
	}

	builder->items.push_back(std::move(fact));

	return true;
}

void build_level(obs_scene_t *scene, Builder &builder)
{
	obs_scene_enum_items(scene, add_item, &builder);
}

void on_signal(void *param, calldata_t *)
{
	static_cast<ProgramWatch *>(param)->on_changed();
}

} // namespace

ProgramFacts program_facts()
{
	ProgramFacts facts;
	obs_source_t *program_source = obs_frontend_get_current_scene();
	obs_scene_t *program = program_source != nullptr ? obs_scene_from_source(program_source) : nullptr;

	if (program == nullptr) {
		obs_source_release(program_source);

		return facts;
	}

	Builder builder = {{obs_source_get_uuid(program_source)}, facts.scenes, {}};

	facts.tree.scene_uuid = obs_source_get_uuid(program_source);
	facts.scenes.push_back(program_source);
	build_level(program, builder);
	facts.tree.items = std::move(builder.items);

	return facts;
}

void release_facts(ProgramFacts &facts)
{
	for (obs_source_t *scene : facts.scenes) {
		obs_source_release(scene);
	}

	facts.scenes.clear();
}

ProgramWatch::~ProgramWatch()
{
	unwatch();
}

void ProgramWatch::watch(const std::vector<obs_source_t *> &scenes, std::function<void()> given)
{
	unwatch();
	changed = std::move(given);

	for (obs_source_t *scene : scenes) {
		signal_handler_t *handler = obs_source_get_signal_handler(scene);

		for (const char *name : SIGNALS) {
			signal_handler_connect(handler, name, on_signal, this);
		}

		watched.push_back(obs_source_get_ref(scene));
	}
}

void ProgramWatch::unwatch()
{
	for (obs_source_t *scene : watched) {
		signal_handler_t *handler = obs_source_get_signal_handler(scene);

		for (const char *name : SIGNALS) {
			signal_handler_disconnect(handler, name, on_signal, this);
		}

		obs_source_release(scene);
	}

	watched.clear();
}

void ProgramWatch::on_changed()
{
	if (changed) {
		changed();
	}
}

} // namespace overlay
