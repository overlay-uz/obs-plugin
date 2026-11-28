/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <string>

#include "backoff.hpp"

namespace overlay {

/* RefusalLine — строка журнала об отказах: сколько их было и каким был последний. */
struct RefusalLine {
	int count = 0;
	std::string type;
	int code = 0;
};

/*
 * RefusalTally — отказы запросам сервера в журнал OBS не чаще строки в минуту, с их числом.
 *
 * Заметки:
 * - Сломанный или взломанный сервер шлёт отказные запросы сколько хочет: строка на каждый залила бы
 *   журнал OBS. Первый отказ минуты пишется сразу, остальные — числом в первой строке следующей.
 * - Только поток запросов зовёт его, поэтому замка нет.
 */
class RefusalTally {
public:
	/* note — отказ `type` с кодом `code`; истина — пора писать строку `line`. */
	bool note(const std::string &type, int code, Clock::time_point now);

	/* line — что писать: число отказов с прошлой строки и последний из них. */
	const RefusalLine &line() const { return written; }

private:
	RefusalLine waiting;
	RefusalLine written;
	Clock::time_point last_written;
	bool ever = false;
};

} // namespace overlay
