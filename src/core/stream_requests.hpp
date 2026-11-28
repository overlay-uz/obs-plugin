/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <functional>
#include <string>
#include <vector>

#include "dispatch.hpp"
#include "stream_target.hpp"

namespace overlay::stream {

/*
 * Свои запросы мультистрима: `OverlayMultistreamConfirm`, `…Start`, `…Stop` и `…Forget`.
 *
 * Заметки:
 * - Поток запросов только разбирает и проверяет; выходы и окно трогает обработчик плагина.
 * - Кривые данные — 903 со словами о поле, без самих данных: в них ключ площадки.
 */

/* StreamHandlers — что плагин делает по запросам; цели уже разобраны и проверены. */
struct StreamHandlers {
	std::function<Answer(const Target &target)> confirm;
	std::function<Answer(const std::vector<Target> &targets)> start;
	std::function<Answer(const Stop &stop)> stop;
	std::function<Answer(const Target &target)> forget;
};

/* request_names — имена запросов мультистрима для `PluginHello`. */
const std::vector<std::string> &request_names();

/* is_stream_request — запрос мультистрима. */
bool is_stream_request(const std::string &type);

/* StreamRequest — запрос мультистрима: тип и данные (текст JSON). */
struct StreamRequest {
	std::string type;
	std::string data;
};

/* handle_request — запрос мультистрима → ответ; кривые данные — 903. */
Answer handle_request(const StreamRequest &request, const StreamHandlers &handlers);

} // namespace overlay::stream
