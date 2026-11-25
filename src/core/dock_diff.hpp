/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <string>
#include <vector>

#include "dock_view.hpp"

namespace overlay::dock {

/*
 * Разница двух видов по id: что док делает со своими виджетами, когда пришёл новый вид.
 *
 * Заметки:
 * - Виджет элемента, который вид не изменил (`Keep`), не трогается вовсе: так анимация, фокус и
 *   правка в поле переживают новый вид.
 * - Тот же id другого вида — `Replace`: виджет одного вида другим не обновить.
 *
 * Подробно: книга overlay.uz о плагине «Родной док»
 */

/* Change — что сделать с виджетом. */
enum class Change { Keep, Add, Update, Replace };

/* ElementPlan — элемент нового вида и что с ним делать. */
struct ElementPlan {
	std::string id;
	Change change = Change::Keep;
};

/*
 * SectionPlan — секция нового вида: её элементы по порядку и что убрать.
 *
 * Заметки:
 * - `reorder` — порядок оставшихся элементов сменился: док переставляет их, не пересоздавая.
 */
struct SectionPlan {
	std::string id;
	Change change = Change::Keep; // Keep — заголовок и сводка те же; Update — сменились
	std::vector<ElementPlan> head;
	std::vector<ElementPlan> body;
	std::vector<std::string> removed;
	bool reorder = false;
};

/* DockPlan — док нового вида: его секции и что убрать. */
struct DockPlan {
	std::string id;
	Change change = Change::Keep; // Update — сменился заголовок
	std::vector<SectionPlan> sections;
	std::vector<std::string> removed;
	bool reorder = false;
};

/* ViewPlan — весь вид: доки нового вида и доки, ушедшие из него. */
struct ViewPlan {
	std::vector<DockPlan> docks;
	std::vector<std::string> removed;
};

/* diff_views — что поменять в доках, нарисованных по `before`, чтобы они показали `after`. */
ViewPlan diff_views(const View &before, const View &after);

/*
 * widget_change — что сделать с виджетом элемента на деле: плана мало, важно, есть ли виджет.
 *
 * Заметки:
 * - Виджета нет — только `Add`, что бы ни сказал план: обновлять или оставлять нечего. Виджет
 *   есть, а план велит `Add` — `Replace`: старый виджет иначе остался бы в доке навсегда.
 */
Change widget_change(Change planned, bool has_widget);

} // namespace overlay::dock
