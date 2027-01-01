/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "cover_facts.hpp"

#include <algorithm>
#include <string>

#include <obs-frontend-api.h>
#include <graphics/matrix4.h>

#include "../core/feed_walk.hpp"
#include "../core/setup.hpp"
#include "on_air.hpp"

namespace overlay {

namespace {

const char *const SPEAKING_CAPTURES[] = {"game_capture", "window_capture"}; // у них есть `hooked` и `unhooked`

/* Walk — обход одной сцены: что собрано и какие сцены на пути. */
struct Walk {
	const AppOrigin &origin;
	CoverFacts &facts;
	std::vector<std::string> path;
	std::vector<cover::Item> items;
};

std::string word(const char *text)
{
	return text != nullptr ? text : "";
}

/* ours — браузер с адресом на нашем хосте, а не с файлом. */
bool ours(obs_source_t *source, const AppOrigin &origin)
{
	if (word(obs_source_get_unversioned_id(source)) != setup::BROWSER_KIND) {
		return false;
	}

	obs_data_t *settings = obs_source_get_settings(source);
	bool found = !obs_data_get_bool(settings, "is_local_file") &&
		     is_ours(word(obs_data_get_string(settings, "url")), origin);

	obs_data_release(settings);

	return found;
}

cover::Traits traits_of(obs_source_t *source)
{
	obs_data_t *settings = obs_source_get_settings(source);
	cover::Traits traits;

	traits.allow_transparency = obs_data_get_bool(settings, "allow_transparency");
	traits.method = static_cast<int>(obs_data_get_int(settings, "method"));
	traits.res_type = static_cast<int>(obs_data_get_int(settings, "res_type"));
	traits.video_format = static_cast<int>(obs_data_get_int(settings, "video_format"));
	obs_data_release(settings);

	return traits;
}

void add_filter(obs_source_t *, obs_source_t *filter, void *param)
{
	obs_data_t *settings = obs_source_get_settings(filter);
	cover::Filter fact;

	fact.id = word(obs_source_get_id(filter));
	fact.enabled = obs_source_enabled(filter);
	fact.video = (obs_source_get_output_flags(filter) & OBS_SOURCE_VIDEO) != 0;
	fact.opacity = obs_data_get_double(settings, "opacity");
	obs_data_release(settings);
	static_cast<std::vector<cover::Filter> *>(param)->push_back(std::move(fact));
}

/* fading — идёт ли переход показа элемента; скрытый элемент уже невидим сам. */
bool fading(obs_sceneitem_t *item)
{
	return transitioning(obs_sceneitem_get_transition(item, true)) ||
	       transitioning(obs_sceneitem_get_transition(item, false));
}

cover::Affine place_of(obs_sceneitem_t *item)
{
	matrix4 matrix = {};
	cover::Affine place;

	obs_sceneitem_get_draw_transform(item, &matrix);
	place.xx = matrix.x.x;
	place.xy = matrix.x.y;
	place.yx = matrix.y.x;
	place.yy = matrix.y.y;
	place.dx = matrix.t.x;
	place.dy = matrix.t.y;

	return place;
}

cover::Size size_of(obs_source_t *source)
{
	return {static_cast<double>(obs_source_get_width(source)), static_cast<double>(obs_source_get_height(source))};
}

/* fact_of — видимый элемент без того, что внутри него. */
cover::Item fact_of(obs_sceneitem_t *item, const AppOrigin &origin)
{
	obs_source_t *source = obs_sceneitem_get_source(item);
	obs_blending_type blend = obs_sceneitem_get_blending_mode(item);
	obs_sceneitem_crop crop = {};
	cover::Item fact;

	obs_sceneitem_get_crop(item, &crop);
	fact.name = word(obs_source_get_name(source));
	fact.kind = word(obs_source_get_unversioned_id(source));
	fact.ours = ours(source, origin);
	fact.fading = fading(item);
	fact.plain_blend = blend == OBS_BLEND_NORMAL;
	fact.cuts_alpha = blend == OBS_BLEND_SUBTRACT || blend == OBS_BLEND_DARKEN;
	fact.bounds_crop = obs_sceneitem_get_bounds_type(item) != OBS_BOUNDS_NONE &&
			   obs_sceneitem_get_bounds_crop(item);
	fact.crop = {crop.left, crop.top, crop.right, crop.bottom};
	fact.size = size_of(source);
	fact.place = place_of(item);
	fact.traits = traits_of(source);
	obs_source_enum_filters(source, add_filter, &fact.filters);

	return fact;
}

bool add_item(obs_scene_t *, obs_sceneitem_t *item, void *param);

/* open_holder — элементы группы или вложенной сцены; на пути уже или глубже предела — внутрь не заглянуть. */
void open_holder(obs_scene_t *inner, cover::Item &fact, Walk &walk)
{
	obs_source_t *source = obs_scene_get_source(inner);
	std::string uuid = word(obs_source_get_uuid(source));

	fact.cut_off = walk.path.size() >= vertical::WALK_DEPTH ||
		       std::find(walk.path.begin(), walk.path.end(), uuid) != walk.path.end();

	if (fact.cut_off) {
		return;
	}

	Walk below = {walk.origin, walk.facts, walk.path, {}};

	below.path.push_back(uuid);
	walk.facts.scenes.push_back(obs_source_get_ref(source));
	obs_scene_enum_items(inner, add_item, &below);
	fact.children = std::move(below.items);
}

bool add_item(obs_scene_t *, obs_sceneitem_t *item, void *param)
{
	Walk &walk = *static_cast<Walk *>(param);
	obs_source_t *source = obs_sceneitem_get_source(item);

	if (!obs_sceneitem_visible(item) || !obs_source_enabled(source)) {
		return true;
	}

	cover::Item fact = fact_of(item, walk.origin);
	obs_scene_t *group = obs_sceneitem_is_group(item) ? obs_sceneitem_group_get_scene(item) : nullptr;
	obs_scene_t *inner = group != nullptr ? group : obs_scene_from_source(source);

	if (inner != nullptr) {
		fact.holder = group != nullptr ? cover::Holder::Group : cover::Holder::Scene;
		open_holder(inner, fact, walk);
	}

	for (const char *kind : SPEAKING_CAPTURES) {
		if (fact.kind == kind) {
			walk.facts.captures.push_back(obs_source_get_ref(source));
		}
	}

	walk.items.push_back(std::move(fact));

	return true;
}

/*
 * scene_of — сцена, что рисует холст размера `canvas`; забирает ссылку `drawn`.
 *
 * Заметки:
 * - В канале чужого холста может стоять и сам источник, без сцены: он — один элемент во весь холст, и наша
 *   страница там видна.
 */
cover::Scene scene_of(obs_source_t *drawn, cover::Size canvas, Walk walk)
{
	cover::Scene scene;
	obs_scene_t *inner = drawn != nullptr ? obs_scene_from_source(drawn) : nullptr;

	scene.canvas = canvas;

	if (inner != nullptr) {
		walk.path.push_back(word(obs_source_get_uuid(drawn)));
		walk.facts.scenes.push_back(obs_source_get_ref(drawn));
		obs_scene_enum_items(inner, add_item, &walk);
	} else if (drawn != nullptr) {
		cover::Item alone;

		alone.name = word(obs_source_get_name(drawn));
		alone.ours = ours(drawn, walk.origin);
		alone.size = size_of(drawn);
		walk.items.push_back(std::move(alone));
	}

	obs_source_release(drawn);
	scene.items = std::move(walk.items);

	return scene;
}

/* channel_scene — сцена канала 0; его переход идёт в список слушаемых. Забирает ссылку `output`. */
cover::Scene channel_scene(obs_source_t *output, cover::Size canvas, const Walk &walk)
{
	if (output != nullptr && obs_source_get_type(output) == OBS_SOURCE_TYPE_TRANSITION) {
		walk.facts.stage.transition = walk.facts.stage.transition || transitioning(output);
		walk.facts.transitions.push_back(obs_source_get_ref(output));
	}

	return scene_of(drawn_by(output), canvas, walk);
}

bool collect(void *param, obs_canvas_t *canvas)
{
	bool main = (obs_canvas_get_flags(canvas) & MAIN) != 0;
	obs_canvas_t *kept = main || obs_canvas_removed(canvas) ? nullptr : obs_canvas_get_ref(canvas);

	if (kept != nullptr) {
		static_cast<std::vector<obs_canvas_t *> *>(param)->push_back(kept);
	}

	return true;
}

/* add_canvases — прочие общие холсты: сцены читаются уже без замка списка холстов. */
void add_canvases(const Walk &walk)
{
	std::vector<obs_canvas_t *> canvases;

	obs_enum_canvases(collect, &canvases);

	for (obs_canvas_t *canvas : canvases) {
		obs_video_info video = {};
		bool sized = obs_canvas_get_video_info(canvas, &video);
		obs_source_t *output = sized ? obs_canvas_get_channel(canvas, 0) : nullptr;

		if (output != nullptr) {
			cover::Size size = {static_cast<double>(video.base_width),
					    static_cast<double>(video.base_height)};

			walk.facts.stage.others.push_back(channel_scene(output, size, walk));
		}

		obs_canvas_release(canvas);
	}
}

} // namespace

CoverFacts cover_facts(const AppOrigin &origin)
{
	CoverFacts facts;
	Walk walk = {origin, facts, {}, {}};
	obs_video_info video = {};

	if (!obs_get_video_info(&video)) {
		return facts;
	}

	cover::Size main = {static_cast<double>(video.base_width), static_cast<double>(video.base_height)};
	obs_source_t *output = obs_get_output_source(0);

	facts.stage.air = channel_scene(output, main, walk);

	if (obs_frontend_preview_program_mode_active()) {
		facts.stage.others.push_back(scene_of(obs_frontend_get_current_preview_scene(), main, walk));
	}

	add_canvases(walk);

	return facts;
}

void release_facts(CoverFacts &facts)
{
	for (std::vector<obs_source_t *> *list : {&facts.scenes, &facts.captures, &facts.transitions}) {
		for (obs_source_t *source : *list) {
			obs_source_release(source);
		}

		list->clear();
	}
}

} // namespace overlay
