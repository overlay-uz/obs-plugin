/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <vector>

namespace overlay::dock {

/*
 * Как содержимое дока ложится в узкую колонку: сколько колонок у сетки кнопок и как связи статуса
 * переносятся на следующую строку. Считает ядро, раскладки Qt только ставят виджеты по ответу.
 *
 * Заметки:
 * - Док не бывает шире своей колонки: сетка теряет колонки, строка переносится, а подпись, которой
 *   не хватает и одной колонки, сокращается с подсказкой (это делает Qt).
 */

/* FitInput — ширина места, колонки вида, ширина самой широкой кнопки, зазор (px) и число кнопок. */
struct FitInput {
	int width = 0;
	int declared = 1;
	int widest = 0;
	int gap = 0;
	int count = 0; // 0 — не выравнивать строки
};

/*
 * fit_columns — сколько колонок помещается: от 1 до `declared`, все одной ширины.
 *
 * Заметки:
 * - Строки выравниваются: четыре кнопки, которым хватает трёх колонок, ложатся 2 + 2, а не 3 + 1 —
 *   строк столько же, а последняя не торчит одной кнопкой.
 */
int fit_columns(const FitInput &input);

/* rows_for — сколько строк займут `count` кнопок в `columns` колонках. */
int rows_for(int count, int columns);

/* FlowInput — ширины частей строки, ширина места и зазор, px. */
struct FlowInput {
	std::vector<int> widths;
	int width = 0;
	int gap = 0;
};

/* flow_lines — номер строки каждой части: часть, которой не хватает места, начинает новую строку. */
std::vector<int> flow_lines(const FlowInput &input);

} // namespace overlay::dock
