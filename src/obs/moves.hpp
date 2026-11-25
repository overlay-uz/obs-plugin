/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <functional>
#include <string>

#include <obs.h>

namespace overlay {

/*
 * SceneMoves — сдвиг элементов сцены в эфире: сигнал libobs `item_transform` → `OverlaySceneItemMoved`.
 *
 * Заметки:
 * - obs-websocket рождает `SceneItemTransformChanged`, только пока на него подписан его клиент;
 *   сигнал libobs идёт всегда, поэтому сдвиг камеры плагин узнаёт сам.
 * - Событие несёт только сцену и номер элемента; как часто оно уходит, решает `EventFilter`.
 * - Сцена держится по ссылке до `drop`: отпустить её надо до очистки коллекции сцен.
 *
 * Подробно: книга overlay.uz о плагине «Плагин»
 */
class SceneMoves {
public:
	/* follow — слушать сцену в эфире; звать из потока интерфейса при смене сцены. */
	void follow(std::function<void(const std::string &data)> sink);

	/* drop — перестать слушать и отпустить сцену. */
	void drop();

private:
	static void on_transform(void *param, calldata_t *data);

	obs_source_t *scene = nullptr;
	std::function<void(const std::string &data)> sink;
};

} // namespace overlay
