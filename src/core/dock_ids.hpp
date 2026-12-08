/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <functional>
#include <string>
#include <vector>

#include "dock_view.hpp"

namespace overlay::dock {

/*
 * Какие доки OBS плагин заводит при загрузке и какие из них показать в первый раз.
 *
 * Заметки:
 * - Док заводится в `post_load`, до того как OBS вернёт раскладку стримера: OBS возвращает место
 *   и видимость только доку, который уже есть. Поэтому два дока вшиты, а доки, которые сервер
 *   добавит позже, плагин помнит в `config.json` и заводит при следующем запуске.
 * - Пять доков 0.5 (`is_retired`) не запоминаются никогда: сервер прошлой сборки ещё шлёт их в
 *   виде.
 * - Показать по умолчанию плагин решает один раз на док (`placed`): дальше раскладка — дело OBS.
 */

const char *const LIVE_DOCK = "live";

/* DockInfo — док OBS: id вида, его заголовок (пусто — из слов плагина) и видимость по умолчанию. */
struct DockInfo {
	std::string id;
	std::string title;
	bool show = false;

	bool operator==(const DockInfo &other) const
	{
		return id == other.id && title == other.title && show == other.show;
	}
};

/* builtin_docks — два дока каталога, по порядку: `live` и `health`. */
const std::vector<DockInfo> &builtin_docks();

/* is_retired — один ли это из пяти доков плагина 0.5, которых больше нет. */
bool is_retired(const std::string &id);

/* obs_dock_id — id дока в OBS: `live` — прежний `overlay-uz`, другие — `overlay-uz-<id>`. */
std::string obs_dock_id(const std::string &id);

/* known_docks — вшитые доки и запомненные после них, без повторов и не больше 12. */
std::vector<DockInfo> known_docks(const std::vector<DockInfo> &remembered);

/* remember_docks — что запомнить после вида: прежние и новые доки вида не из вшитых, всего не больше 12. */
std::vector<DockInfo> remember_docks(const std::vector<DockInfo> &remembered, const View &view);

/* Placement — первый показ: какие доки поставить справа вкладками и новый список `placed`. */
struct Placement {
	std::vector<std::string> show;
	std::vector<std::string> placed;
};

/* PlacementInput — заведённые доки, уже поставленные и вопрос «OBS вернул его из своей раскладки?». */
struct PlacementInput {
	std::vector<DockInfo> docks;
	std::vector<std::string> placed;
	std::function<bool(const std::string &id)> restored;
};

/*
 * plan_placement — каждый ещё не поставленный док: показанный по умолчанию — справа вкладкой.
 *
 * Заметки:
 * - Док, который OBS вернул из своей раскладки (док `overlay-uz` версии 0.3), не двигается: это
 *   место выбрал стример.
 */
Placement plan_placement(const PlacementInput &input);

/*
 * forget_placement — `placed` без дока, который убран: вернувшись, он будет поставлен снова.
 *
 * Заметки:
 * - OBS заводит док заново плавающим и скрытым: без этого он не нашёлся бы, пока стример не откроет меню.
 */
std::vector<std::string> forget_placement(const std::vector<std::string> &placed, const std::string &id);

} // namespace overlay::dock
