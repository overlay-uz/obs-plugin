/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <obs.h>

namespace overlay {

/*
 * drawn_by — что рисует канал холста: у перехода — сцена его назначения, прочее — само; затемнение («Fade to
 * Black») — пусто. Забирает ссылку `output`, отдаёт новую.
 */
obs_source_t *drawn_by(obs_source_t *output);

/*
 * program_now — что показывает канал 0 основного холста; новая ссылка, пусто — чёрный кадр.
 *
 * Заметки:
 * - В студийном режиме это частная копия сцены, а `obs_frontend_get_current_scene` отдаёт оригинал — тот
 *   самый, который стример правит в превью.
 */
obs_source_t *program_now();

/* transitioning — идёт ли переход сейчас: его время между 0 и 1; не переход — нет. */
bool transitioning(obs_source_t *transition);

} // namespace overlay
