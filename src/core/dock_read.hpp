/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <cstddef>
#include <optional>
#include <string>

#include <nlohmann/json.hpp>

#include "dock_view.hpp"

namespace overlay::dock {

/*
 * Чтение вида по полям: общие читатели и элемент каждого вида. Это кухня `parse_view`, другим
 * модулям она не нужна.
 *
 * Заметки:
 * - Слова беды — только наши и без значений из вида: строка идёт в журнал OBS.
 * - `print` элемента — его текст JSON: `parse_view` пускает сюда только вид, вложенный не глубже
 *   `DEPTH_LIMIT`, поэтому рекурсивный `dump` не уронит стек.
 *
 * Подробно: книга overlay.uz о плагине «Родной док»
 */

/* Reader — разбор вида: первая беда запоминается, остальное дочитывается без толку. */
struct Reader {
	std::string problem;

	/* fail — запомнить беду, если она первая. */
	void fail(const std::string &words);
};

/* Field — поле объекта для чтения: объект, имя поля и предел длины. */
struct Field {
	const nlohmann::json &object;
	const char *name;
	size_t limit;
};

/* read_text — строка поля без управляющих знаков, в пределе длины; нет поля — пусто. */
std::string read_text(const Field &field, Reader &reader);

/* read_id — `id` объекта по правилу `[a-z0-9.-]{1,64}`. */
std::string read_id(const nlohmann::json &object, Reader &reader);

/* read_whole — целое поле; нет или `null` — пусто. */
std::optional<long long> read_whole(const nlohmann::json &object, const char *name, Reader &reader);

/* read_flag — поле-флаг; не флаг — ложь. */
bool read_flag(const nlohmann::json &object, const char *name);

/* read_list — поле-список; нет — пустой список. */
const nlohmann::json &read_list(const nlohmann::json &object, const char *name, Reader &reader);

/* read_element — элемент вида; незнакомый вид — пусто. */
std::optional<Element> read_element(const nlohmann::json &item, Reader &reader);

} // namespace overlay::dock
