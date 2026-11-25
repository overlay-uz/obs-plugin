/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <functional>
#include <string>

#include <obs.h>

#include "../core/dispatch.hpp"

namespace overlay {

/*
 * obs-websocket изнутри OBS: его API для других плагинов (`obs-websocket-api.h`, версия 3).
 *
 * Заметки:
 * - API работает и при выключенном сервере WebSocket в настройках OBS: сервер запускается
 *   отдельно, а API obs-websocket поднимает при загрузке всегда. До конца загрузки OBS
 *   запрос не выполняется — ответа нет (`Answer::ready` ложно).
 * - События приходят все, без подписок; частые (`InputVolumeMeters` и другие) obs-websocket
 *   рождает, только пока на них подписан клиент его сервера.
 * - После `ExitStarted` плагин больше не зовёт obs-websocket: тот выгружается следом, а его
 *   события после этого уже не приходят.
 * - Только этот файл включает `obs-websocket-api.h`: в заголовке своё состояние на файл.
 */

/* EventSink — получатель событий obs-websocket: тип и данные (текст JSON). */
using EventSink = std::function<void(const char *type, const char *data)>;

/* run_request — выполнить запрос obs-websocket. */
Answer run_request(const std::string &type, const std::string &data);

/* listen_events — слушать события obs-websocket; ложь — obs-websocket нет. */
bool listen_events(EventSink sink);

/* stop_listening — перестать слушать (если obs-websocket ещё жив). */
void stop_listening();

/* exiting — OBS закрывается: obs-websocket прислал `ExitStarted`. */
bool exiting();

/* api_version — версия API obs-websocket; 0 — obs-websocket нет. */
unsigned int api_version();

/*
 * emit_to_pages — событие `name` с данными всем браузерным источникам OBS, через запрос
 * `emit_event` браузерного плагина (obs-browser) и `CallVendorRequest`.
 *
 * Заметки:
 * - Белый список это не стережёт: это вызов самого плагина, а не запрос сервера.
 * - Возвращает код итога obs-websocket; 0 — ответа нет.
 */
int emit_to_pages(const char *name, obs_data_t *data);

} // namespace overlay
