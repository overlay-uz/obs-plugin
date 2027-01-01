/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <cstddef>
#include <string>

#include <nlohmann/json.hpp>

namespace overlay {

/*
 * Кадры провода плагина: текст JSON, одно сообщение в кадре. Это не шина v3.
 *
 * Заметки:
 * - Запрос сервера — `{id, type, data}`, ответ плагина — `{id, status, data}`, событие OBS —
 *   `{type, data}`.
 * - `status` повторяет `requestStatus` obs-websocket: `{result, code, comment}`, — клиент OBS
 *   на сервере судит действие по нему. Свои отказы плагин метит кодами от 900.
 * - `data` — объект JSON как есть; его нет — `null`. Текст `data`, который не разбирается,
 *   тоже становится `null`: кривой ответ не роняет кадр.
 */

const int SUCCESS_CODE = 100;   // obs-websocket: запрос выполнен
const int REFUSED_CODE = 900;   // запроса нет в белом списке
const int NOT_READY_CODE = 901; // obs-websocket нет, OBS ещё не загрузился или очередь запросов полна
const int BAD_FRAME_CODE = 902; // кадр не разобрался
const int LIMIT_CODE = 903;     // аргументы запроса вне лимита

/* Status — итог запроса, как его пишет obs-websocket. */
struct Status {
	bool result = false;
	int code = 0;
	std::string comment;
};

/* Request — запрос сервера: id ответа, тип запроса obs-websocket и его данные (текст JSON или пусто). */
struct Request {
	std::string id;
	std::string type;
	std::string data;
};

/*
 * Parsed — разобранный кадр сервера.
 *
 * Заметки:
 * - `error` не пуст — кадр кривой. Если `request.id` всё же есть, плагин отвечает отказом,
 *   иначе отвечать некому и кадр только отбрасывается.
 */
struct Parsed {
	Request request;
	std::string error;
};

/* parse_request — текст кадра сервера → запрос или слова о том, чем он плох. */
Parsed parse_request(const std::string &text);

/* response_frame — ответ на запрос `id`. */
std::string response_frame(const std::string &id, const Status &status, const std::string &data);

/* event_frame — событие OBS `type` с данными `data` (текст JSON). */
std::string event_frame(const std::string &type, const std::string &data);

/* busy_frame — ответ 901 на кадр, для которого нет места в очереди; нет id — пусто. */
std::string busy_frame(const std::string &text);

const size_t DEPTH_LIMIT = 16; // вложенность кадра сервера: вид дока — 13, запросы OBS — меньше

/*
 * json_depth — наибольшая вложенность `{` и `[` в тексте JSON, без рекурсии.
 *
 * Заметки:
 * - `dump` у nlohmann рекурсивен: кадр, вложенный на тысячи уровней, переполнил бы стек потока
 *   запросов и уронил OBS. Поэтому вложенность меряется по тексту до всякого обхода.
 */
size_t json_depth(const std::string &text);

/* parsed_object — текст JSON как объект; не разобрался или не объект — пустой. */
nlohmann::json parsed_object(const std::string &text);

/* json_text — строковое поле объекта; его нет или оно не строка — пусто. */
std::string json_text(const nlohmann::json &object, const char *name);

} // namespace overlay
