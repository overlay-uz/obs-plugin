/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <obs-frontend-api.h>
#include <obs.h>

#include "../core/ready_gate.hpp"

namespace overlay {

/*
 * frontend_gate — ворота загрузки плагина: единственное место, что спрашивает у интерфейса OBS выход эфира и его
 * сервис. Только поток интерфейса.
 *
 * Заметки:
 * - Событие интерфейса идёт сюда первым (`App::on_frontend_event`): к `FINISHED_LOADING` остальных частей
 *   ворота уже открыты, к их `EXIT` — закрыты.
 */
const frontend::ReadyGate &frontend_gate();

/* take_frontend_event — событие интерфейса OBS воротам. */
void take_frontend_event(enum obs_frontend_event event);

/* streaming_output — выход эфира новой ссылкой; ворота закрыты или выхода нет — пусто. */
obs_output_t *streaming_output();

/* streaming_service — сервис эфира без своей ссылки; ворота закрыты — пусто. */
obs_service_t *streaming_service();

} // namespace overlay
