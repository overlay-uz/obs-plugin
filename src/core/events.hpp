/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <map>
#include <string>
#include <vector>

#include "backoff.hpp"
#include "url.hpp"

namespace overlay {

/* MOVED_EVENT — своё событие плагина: элемент сцены сдвинули (сигнал libobs `item_transform`). */
const char *const MOVED_EVENT = "OverlaySceneItemMoved";

/* is_forwarded — идёт ли событие OBS с этим именем на сервер. */
bool is_forwarded(const std::string &type);

/*
 * clean_event_data — данные события без того, что нельзя выносить из OBS.
 *
 * Заметки:
 * - У `InputCreated` и `InputSettingsChanged` настройки входа остаются только у браузерного
 *   источника на нашем хосте и только `url`: настройки чужого виджета несут его токен.
 */
std::string clean_event_data(const std::string &type, const std::string &data, const AppOrigin &origin);

/*
 * EventFilter — фильтр событий на пути к серверу: что идёт, в каком виде и как часто.
 *
 * Заметки:
 * - `SceneItemTransformChanged` (10 раз в секунду на элемент) и `OverlaySceneItemMoved` (4 раза):
 *   первое уходит сразу, дальше копится последнее и уходит по `due`; конец перетаскивания не теряется.
 * - Любое другое событие сначала выпускает накопленное: сервер не увидит положение элемента
 *   после его удаления.
 * - Не потокобезопасен: замок держит тот, кто зовёт.
 *
 * Подробно: книга overlay.uz о плагине «Плагин»
 */
class EventFilter {
public:
	explicit EventFilter(AppOrigin origin);

	/* take — событие OBS → кадры, которые пора отправить. */
	std::vector<std::string> take(const std::string &type, const std::string &data, Clock::time_point now);

	/* due — накопленные кадры, чьё время пришло; звать часто. */
	std::vector<std::string> due(Clock::time_point now);

private:
	struct Item {
		Clock::time_point last_sent;
		std::string waiting;
		Clock::duration period{};
	};

	std::vector<std::string> take_held(const std::string &type, const std::string &data, Clock::time_point now);
	void release_all(std::vector<std::string> &frames);

	AppOrigin origin;
	std::map<std::string, Item> items;
};

} // namespace overlay
