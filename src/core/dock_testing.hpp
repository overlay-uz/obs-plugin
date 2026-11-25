/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <string>

namespace overlay::dock::testing {

/*
 * Образцы видов для тестов ядра: написаны по контракту native-dock.md §1, пока общие типы D-1 не
 * пришли в shared.
 *
 * Заметки:
 * - В сборку плагина не входят, их собирает только `test.sh`, как и `testing.cpp`.
 */

/* full_view — вид со всеми семью доками и всеми видами элементов. */
std::string full_view();

/* small_view — вид одного дока `live`: статус, кнопки и строка с `{t}`; `rev` задаёт тест. */
std::string small_view(long long rev);

} // namespace overlay::dock::testing
