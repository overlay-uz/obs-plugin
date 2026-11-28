/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "vertical_scene.hpp"

#include "program_facts.hpp"

#include <algorithm>
#include <string>

#include <graphics/vec2.h>

namespace overlay {

namespace {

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

/* feed_code — вход по uuid: есть, вход основного холста (иначе 600) и показан в эфире (иначе 604). */
int feed_code(const std::string &uuid, const vertical::ProgramTree &program, bool &parent_cut)
{
	obs_source_t *source = obs_get_source_by_uuid(uuid.c_str());

	if (source == nullptr) {
		return vertical::NOT_FOUND;
	}

	obs_canvas_t *owner = obs_source_get_canvas(source);
	obs_canvas_t *main_canvas = obs_get_main_canvas();
	bool input = obs_source_get_type(source) == OBS_SOURCE_TYPE_INPUT;
	bool of_main = owner == nullptr || owner == main_canvas;
	vertical::Exposure exposure = vertical::exposure_of(program, uuid);
	bool on_program = exposure.shown;

	parent_cut = !exposure.shown && exposure.parent_cut;

	obs_canvas_release(owner);
	obs_canvas_release(main_canvas);
	obs_source_release(source);

	if (!input || !of_main) {
		return vertical::NOT_FOUND;
	}

	return on_program ? 0 : vertical::NOT_ON_PROGRAM;
}

/* collect_feed — элемент сцены вертикали, кроме наших браузеров, как вход с его обрезкой. */
bool collect_feed(obs_scene_t *, obs_sceneitem_t *item, void *param)
{
	std::vector<vertical::Feed> *found = static_cast<std::vector<vertical::Feed> *>(param);
	obs_source_t *source = obs_sceneitem_get_source(item);
	std::string name = obs_source_get_name(source);
	obs_sceneitem_crop crop = {};
	vertical::Feed feed;

	if (name == vertical::BACKGROUND_NAME || name == vertical::OVERLAY_NAME) {
		return true;
	}

	obs_sceneitem_get_crop(item, &crop);
	feed.source_uuid = obs_source_get_uuid(source);
	feed.crop.left = static_cast<int>(crop.left);
	feed.crop.top = static_cast<int>(crop.top);
	feed.crop.right = static_cast<int>(crop.right);
	feed.crop.bottom = static_cast<int>(crop.bottom);
	found->push_back(feed);

	return true;
}

/*
 * quiet — наш браузер вертикали без дорожек микшера и спрятан из микшера OBS (`mixer_hidden` в его частных
 * настройках, как кнопка «Скрыть» микшера в OBS 32 и 33).
 */
void quiet(obs_source_t *source)
{
	obs_source_set_audio_mixers(source, 0);

	if (!vertical::hidden_in_mixer(obs_source_get_name(source))) {
		return;
	}

	obs_data_t *private_settings = obs_source_get_private_settings(source);

	obs_data_set_bool(private_settings, "mixer_hidden", true);
	obs_data_release(private_settings);
}

/* written — наш браузер создан или обновлён, без дорожек микшера; пусто — OBS его не создал. */
obs_source_t *written(const setup::Source &wanted, obs_source_t *existing)
{
	obs_data_t *settings = obs_data_create_from_json(vertical::browser_settings(wanted).c_str());
	obs_source_t *source = existing;

	if (existing != nullptr) {
		obs_source_update(existing, settings);
		obs_source_get_ref(existing);
	} else {
		source = obs_source_create(setup::BROWSER_KIND, wanted.name.c_str(), settings, nullptr);
	}

	obs_data_release(settings);

	if (source != nullptr) {
		quiet(source);
	}

	return source;
}

/* item_of — элемент источника в сцене: найденный по имени или новый. */
obs_sceneitem_t *item_of(obs_scene_t *scene, obs_source_t *source)
{
	obs_sceneitem_t *item = obs_scene_find_source(scene, obs_source_get_name(source));

	return item != nullptr ? item : obs_scene_add(scene, source);
}

/* fill — элемент нашего браузера во весь холст 1080×1920. */
void fill(obs_sceneitem_t *item)
{
	vec2 position = {};
	vec2 bounds = {};

	bounds.x = static_cast<float>(vertical::WIDTH);
	bounds.y = static_cast<float>(vertical::HEIGHT);
	obs_sceneitem_defer_update_begin(item);
	obs_sceneitem_set_pos(item, &position);
	obs_sceneitem_set_alignment(item, OBS_ALIGN_LEFT | OBS_ALIGN_TOP);
	obs_sceneitem_set_bounds_type(item, OBS_BOUNDS_STRETCH);
	obs_sceneitem_set_bounds(item, &bounds);
	obs_sceneitem_defer_update_end(item);
	obs_sceneitem_set_visible(item, true);
}

/* fit — элемент входа по месту раскладки: заполняет рамку, лишнее обрезается её краями. */
void fit(obs_sceneitem_t *item, const vertical::Feed &feed)
{
	vertical::Placement placement = vertical::place(feed);
	obs_sceneitem_crop crop = {};
	vec2 position = {};
	vec2 bounds = {};

	crop.left = static_cast<int>(placement.crop.left);
	crop.top = static_cast<int>(placement.crop.top);
	crop.right = static_cast<int>(placement.crop.right);
	crop.bottom = static_cast<int>(placement.crop.bottom);
	position.x = static_cast<float>(placement.x);
	position.y = static_cast<float>(placement.y);
	bounds.x = static_cast<float>(placement.width);
	bounds.y = static_cast<float>(placement.height);
	obs_sceneitem_defer_update_begin(item);
	obs_sceneitem_set_crop(item, &crop);
	obs_sceneitem_set_pos(item, &position);
	obs_sceneitem_set_alignment(item, OBS_ALIGN_LEFT | OBS_ALIGN_TOP);
	obs_sceneitem_set_bounds_type(item, OBS_BOUNDS_SCALE_OUTER);
	obs_sceneitem_set_bounds_alignment(item, OBS_ALIGN_CENTER);
	obs_sceneitem_set_bounds_crop(item, true);
	obs_sceneitem_set_bounds(item, &bounds);
	obs_sceneitem_defer_update_end(item);
}

/* Keep — какие источники остаются в сцене вертикали. */
struct Keep {
	std::vector<std::string> uuids;
	std::vector<obs_sceneitem_t *> gone;
};

bool collect_gone(obs_scene_t *, obs_sceneitem_t *item, void *param)
{
	Keep *keep = static_cast<Keep *>(param);
	std::string uuid = obs_source_get_uuid(obs_sceneitem_get_source(item));

	if (std::find(keep->uuids.begin(), keep->uuids.end(), uuid) == keep->uuids.end()) {
		obs_sceneitem_addref(item);
		keep->gone.push_back(item);
	}

	return true;
}

/* remove_others — убрать элементы, которых нет в просьбе: входы стримера остаются в OBS. */
void remove_others(obs_scene_t *scene, Keep &keep)
{
	obs_scene_enum_items(scene, collect_gone, &keep);

	for (obs_sceneitem_t *item : keep.gone) {
		obs_sceneitem_remove(item);
		obs_sceneitem_release(item);
	}
}

/* place_feeds — игра, затем камера поверх неё; uuid каждого — в `keep`. */
void place_feeds(obs_scene_t *scene, const vertical::Setup &setup, Keep &keep)
{
	for (vertical::Role role : {vertical::Role::Game, vertical::Role::Camera}) {
		for (const vertical::Feed &feed : setup.feeds) {
			obs_source_t *source = feed.role == role ? obs_get_source_by_uuid(feed.source_uuid.c_str())
								 : nullptr;
			obs_sceneitem_t *item = source != nullptr ? item_of(scene, source) : nullptr;

			if (item != nullptr) {
				fit(item, feed);
				obs_sceneitem_set_order(item, OBS_ORDER_MOVE_TOP);
				keep.uuids.push_back(feed.source_uuid);
			}

			obs_source_release(source);
		}
	}
}

} // namespace

int plan_scene(const vertical::Setup &setup, const AppOrigin &origin, ScenePlan &plan)
{
	plan.wanted = vertical::sources_of(setup);

	for (const setup::Source &source : plan.wanted) {
		plan.existing.push_back(obs_get_source_by_name(source.name.c_str()));
		plan.steps.push_back(setup::step_for(found_of(plan.existing.back()), origin));

		if (plan.steps.back() == setup::Step::Refuse) {
			return vertical::NAME_TAKEN;
		}
	}

	ProgramFacts facts = program_facts();
	int code = 0;

	for (const vertical::Feed &feed : setup.feeds) {
		code = code != 0 ? code : feed_code(feed.source_uuid, facts.tree, plan.parent_cut);
	}

	release_facts(facts);

	return code;
}

void release_plan(ScenePlan &plan)
{
	for (obs_source_t *source : plan.existing) {
		obs_source_release(source);
	}

	plan.existing.clear();
}

obs_scene_t *build_scene(obs_canvas_t *canvas, const vertical::Setup &setup, const ScenePlan &plan)
{
	obs_scene_t *scene = our_scene(canvas);

	if (scene == nullptr) {
		scene = obs_canvas_scene_create(canvas, vertical::SCENE_NAME);
	}

	if (scene == nullptr) {
		return nullptr;
	}

	Keep keep;
	std::vector<obs_sceneitem_t *> ours;

	for (size_t i = 0; i < plan.wanted.size(); i++) {
		obs_source_t *source = written(plan.wanted[i], plan.existing[i]);
		obs_sceneitem_t *item = source != nullptr ? item_of(scene, source) : nullptr;

		if (item != nullptr) {
			fill(item);
			ours.push_back(item);
			keep.uuids.push_back(obs_source_get_uuid(source));
		}

		obs_source_release(source);
	}

	place_feeds(scene, setup, keep);
	remove_others(scene, keep);

	if (ours.size() == 2) {
		obs_sceneitem_set_order(ours[1], OBS_ORDER_MOVE_TOP);
		obs_sceneitem_set_order(ours[0], OBS_ORDER_MOVE_BOTTOM);
	}

	return scene;
}

void show_feeds(obs_scene_t *scene, const std::vector<vertical::Feed> &feeds, const vertical::ProgramTree &program)
{
	for (const vertical::Feed &feed : feeds) {
		obs_source_t *source = obs_get_source_by_uuid(feed.source_uuid.c_str());
		obs_sceneitem_t *item = source != nullptr ? obs_scene_find_source(scene, obs_source_get_name(source))
							  : nullptr;

		if (item != nullptr) {
			vertical::Exposure exposure = vertical::exposure_of(program, feed.source_uuid);
			vertical::Crop shown = vertical::shown_crop(exposure.crop, feed.crop);
			obs_sceneitem_crop crop = {};

			crop.left = shown.left;
			crop.top = shown.top;
			crop.right = shown.right;
			crop.bottom = shown.bottom;
			obs_sceneitem_set_crop(item, &crop);
			obs_sceneitem_set_visible(item, vertical::keeps_item(false, exposure.shown));
		}

		obs_source_release(source);
	}
}

std::vector<vertical::Feed> feeds_in(obs_scene_t *scene)
{
	std::vector<vertical::Feed> found;

	obs_scene_enum_items(scene, collect_feed, &found);

	return found;
}

void quiet_ours(const AppOrigin &origin)
{
	for (const char *name : {vertical::BACKGROUND_NAME, vertical::OVERLAY_NAME}) {
		obs_source_t *source = obs_get_source_by_name(name);

		if (source != nullptr && setup::step_for(found_of(source), origin) == setup::Step::Update) {
			quiet(source);
		}

		obs_source_release(source);
	}
}

obs_scene_t *our_scene(obs_canvas_t *canvas)
{
	return canvas != nullptr ? obs_canvas_get_scene_by_name(canvas, vertical::SCENE_NAME) : nullptr;
}

} // namespace overlay
