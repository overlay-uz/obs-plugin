/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <cstddef>
#include <functional>
#include <string>

#include "backoff.hpp"

namespace overlay {

/*
 * Answer — что ответил obs-websocket на запрос.
 *
 * Заметки:
 * - `ready` ложно, когда ответа нет вовсе: obs-websocket не установлен или OBS ещё не
 *   загрузился (`obs_websocket_call_request` вернул NULL).
 */
struct Answer {
	bool ready = false;
	int code = 0;
	std::string comment;
	std::string data;
};

/* Runner — выполнить запрос obs-websocket: тип и данные (текст JSON или пусто). */
using Runner = std::function<Answer(const std::string &type, const std::string &data)>;

class Limits;
struct Request;

/*
 * Handlers — кто выполняет кадр: obs-websocket, лимиты и свои запросы плагина.
 *
 * Заметки:
 * - `limits` может быть пуст: тогда запрос из белого списка идёт без них (только в тестах).
 */
struct Handlers {
	Runner run;
	Limits *limits = nullptr;
	Runner own;
};

/*
 * Handled — кадр сервера обработан.
 *
 * Заметки:
 * - `reply` пуст — отвечать некому (в кадре нет id).
 * - `type` и `code` — для строки журнала: данных запроса и ответа в журнале нет никогда, в них
 *   может оказаться секрет.
 */
struct Handled {
	std::string reply;
	std::string type;
	int code = 0;
	bool refused = false;
};

/*
 * handle_frame — кадр сервера → ответ плагина: свой запрос, иначе белый список, лимиты, OBS.
 *
 * Заметки:
 * - Запрос не из белого списка и не свой не доходит до OBS: отказ 900. Так же и старый плагин
 *   отвечает на запрос, которого ещё не знает.
 * - Лимит отказал — 903, данных в ответе нет; кривой кадр с id — 902, без id — пустой `reply`.
 */
Handled handle_frame(const std::string &text, const Handlers &handlers);

/* frame_type — тип запроса в кадре; кадр кривой — пусто. */
std::string frame_type(const std::string &text);

/* printable — текст для строки журнала: не длиннее `limit`, управляющие символы заменены на `?`. */
std::string printable(const std::string &text, size_t limit);

} // namespace overlay
