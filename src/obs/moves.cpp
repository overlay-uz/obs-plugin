/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "moves.hpp"

#include <obs-frontend-api.h>

#include <nlohmann/json.hpp>

namespace overlay {

namespace {

const char *const SIGNAL = "item_transform";

} // namespace

SceneMoves::SceneMoves(std::function<void(const std::string &data)> given_sink) : sink(std::move(given_sink)) {}

void SceneMoves::follow()
{
	drop();

	scene = obs_frontend_get_current_scene();

	if (scene == nullptr) {
		return;
	}

	signal_handler_connect(obs_source_get_signal_handler(scene), SIGNAL, on_transform, this);
}

void SceneMoves::drop()
{
	if (scene == nullptr) {
		return;
	}

	signal_handler_disconnect(obs_source_get_signal_handler(scene), SIGNAL, on_transform, this);
	obs_source_release(scene);
	scene = nullptr;
}

void SceneMoves::on_transform(void *param, calldata_t *data)
{
	SceneMoves *moves = static_cast<SceneMoves *>(param);
	obs_scene_t *owner = static_cast<obs_scene_t *>(calldata_ptr(data, "scene"));
	obs_sceneitem_t *item = static_cast<obs_sceneitem_t *>(calldata_ptr(data, "item"));

	if (owner == nullptr || item == nullptr) {
		return;
	}

	const char *name = obs_source_get_name(obs_scene_get_source(owner));
	nlohmann::json event = {
		{"sceneName", name != nullptr ? name : ""},
		{"sceneItemId", obs_sceneitem_get_id(item)},
	};

	moves->sink(event.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace));
}

} // namespace overlay
