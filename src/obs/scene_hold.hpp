/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <vector>

#include <obs-frontend-api.h>
#include <obs.h>

#include "../core/scene_hold.hpp"

namespace overlay {

/*
 * SceneHold — ссылка на каждую сцену, пока OBS обходит их, чтобы убрать: на выходе и при смене коллекции,
 * о которой OBS предупредил (`SCENE_COLLECTION_CHANGING`).
 *
 * Заметки:
 * - Обход OBS (`obs_canvas_enum_scenes`) отпускает сцену и лишь потом читает из неё следующую. Сцену, которую больше
 *   никто не держит, поток удаления успевает стереть: обход обрывается, прочие сцены остаются, и OBS падает.
 * - Ссылки возвращаются на `SCENE_COLLECTION_CLEANUP`: сразу за ним OBS ждёт удалений и ищет, что не ушло.
 * - Только поток интерфейса.
 */
class SceneHold {
public:
	void on_frontend_event(enum obs_frontend_event event);

private:
	void take();
	void give_back();

	hold::Plan plan;
	std::vector<obs_source_t *> scenes;
};

} // namespace overlay
