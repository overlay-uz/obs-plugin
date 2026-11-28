/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <functional>
#include <string>

#include <obs.h>

namespace overlay {

/*
 * SceneMoves — сдвиг элементов сцены в эфире: сигнал libobs `item_transform` → `OverlaySceneItemMoved`
 * со сценой и номером элемента; как часто оно уходит, решает `EventFilter`.
 *
 * Заметки:
 * - obs-websocket рождает `SceneItemTransformChanged`, только пока на него подписан его клиент;
 *   сигнал libobs идёт всегда, поэтому сдвиг камеры плагин узнаёт сам.
 * - Сцена держится по ссылке до `drop`: отпустить её надо до очистки коллекции сцен.
 * - Куда уходит сдвиг, задаётся один раз при создании: сигнал libobs зовёт `sink` из потока графики,
 *   а `follow` — поток интерфейса, и замена функции между ними была бы гонкой.
 */
class SceneMoves {
public:
	explicit SceneMoves(std::function<void(const std::string &data)> sink);

	/* follow — слушать сцену в эфире; звать из потока интерфейса при смене сцены. */
	void follow();

	/* drop — перестать слушать и отпустить сцену. */
	void drop();

private:
	static void on_transform(void *param, calldata_t *data);

	obs_source_t *scene = nullptr;
	const std::function<void(const std::string &data)> sink;
};

} // namespace overlay
