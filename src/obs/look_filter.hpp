/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

namespace overlay::look {

/*
 * Фильтр камеры оформления `overlay_look_camera`: эффект из `data/effects/overlay-look.effect` (`grade`, `vhs`,
 * `night`, `scan`) с одной силой `strength`, прямо в кадре камеры.
 *
 * Заметки:
 * - Регистрация вида — при загрузке модуля: libobs это позволяет, а интерфейса OBS она не спрашивает.
 * - Версия 1 рисует эффект прямо по кадру камеры, без удержанного кадра: он нужен меткам на лице, а их в этой
 *   версии нет.
 * - Эффект не собрался (старая видеокарта, ошибка шейдера) — фильтр пропускает кадр как есть, а ответ камеры —
 *   `failed`.
 */

/* register_filter — вид фильтра в libobs, скрытый из меню фильтров OBS; из `obs_module_load`. */
void register_filter();

/* effect_works — собрался ли эффект фильтра в этом OBS; ещё не пробовали — да. */
bool effect_works();

} // namespace overlay::look
