/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <functional>
#include <string>
#include <vector>

#include "dispatch.hpp"
#include "url.hpp"
#include "vertical.hpp"

namespace overlay::vertical {

/*
 * Свои запросы вертикали: `OverlayVerticalSetup` и `OverlayVerticalDualFormat`.
 *
 * Заметки:
 * - Поток запросов только разбирает и проверяет; холст, сцену и профиль трогает обработчик плагина.
 */

/* VerticalHandlers — что плагин делает по запросам; данные уже разобраны и проверены. */
struct VerticalHandlers {
	std::function<Answer(const Setup &setup)> setup;
	std::function<Answer(bool on)> dual_format;
};

/* request_names — имена запросов вертикали для `PluginHello`. */
const std::vector<std::string> &request_names();

/* is_vertical_request — запрос вертикали. */
bool is_vertical_request(const std::string &type);

/* VerticalRequest — запрос вертикали: тип, данные (текст JSON) и чьи адреса считать нашими. */
struct VerticalRequest {
	std::string type;
	std::string data;
	AppOrigin origin;
};

/* handle_request — запрос вертикали → ответ; кривые данные — 903. */
Answer handle_request(const VerticalRequest &request, const VerticalHandlers &handlers);

} // namespace overlay::vertical
