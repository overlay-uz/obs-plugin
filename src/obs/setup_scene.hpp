/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include "../core/dispatch.hpp"
#include "../core/setup.hpp"

namespace overlay {

/*
 * setup_scene — `OverlaySetupScene` в OBS: «Фон» внизу и «Оверлей» вверху названной сцены, во весь
 * холст; адреса уже проверены в `src/core`.
 *
 * Заметки:
 * - Оба источника проверяются до первой правки: чужой источник под нашим именем — отказ 601, и в
 *   OBS не меняется ничего.
 * - В журнал не идёт ни адрес, ни имя сцены: в адресе ключ оверлея. Итог пишет поток запросов.
 */
Answer setup_scene(const setup::Ask &ask, const AppOrigin &origin);

} // namespace overlay
