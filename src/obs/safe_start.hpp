/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <functional>

namespace overlay {

/*
 * add_safe_dock — док безопасного запуска: строка о том, что было, и одна кнопка «Попробовать снова».
 *
 * Заметки:
 * - Тот же id дока, что у дока привязки (`overlay-uz`): он встаёт на место, где стример его держит. Скрытый
 *   показывается сам, а раскладка стримера этого показа не запоминает.
 * - Кнопка зовёт `try_again` и просит перезапустить OBS: сам плагин OBS не перезапускает.
 */
void add_safe_dock(std::function<void()> try_again);

} // namespace overlay
