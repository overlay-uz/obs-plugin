/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <functional>
#include <string>
#include <vector>

#include "dispatch.hpp"
#include "dock_actions.hpp"
#include "dock_view.hpp"

namespace overlay::dock {

/*
 * Свои запросы родного дока: `OverlayDockView`, `OverlayDockAck` и `OverlayDockCue`.
 *
 * Заметки:
 * - Вид за пределом получает 903 со словами о пределе: док держит последний хороший, а сервер
 *   видит отказ и пишет его в журнал.
 * - Поток запросов только разбирает и проверяет; рисует док в потоке интерфейса.
 *
 * Подробно: книга overlay.uz о плагине «Родной док»
 */

/* DockHandlers — что плагин делает с видом, ответом и сигналом; данные уже проверены. */
struct DockHandlers {
	std::function<void(const View &view)> view;
	std::function<void(const Ack &ack)> ack;
	std::function<void(const Cue &cue)> cue;
};

/* request_names — имена запросов родного дока для `PluginHello`. */
const std::vector<std::string> &request_names();

/* is_dock_request — запрос родного дока. */
bool is_dock_request(const std::string &type);

/* DockRequest — запрос родного дока: тип и данные (текст JSON). */
struct DockRequest {
	std::string type;
	std::string data;
};

/* handle_request — запрос родного дока → ответ; кривые данные — 903. */
Answer handle_request(const DockRequest &request, const DockHandlers &handlers);

} // namespace overlay::dock
