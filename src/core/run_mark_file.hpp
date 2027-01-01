/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include "file_door.hpp"
#include "run_mark.hpp"

namespace overlay::run {

/*
 * MarkFile — метка этапа на диске (`run.json`): прошлая прочитана в начале, своя пишется при смене этапа.
 *
 * Заметки:
 * - Метка есть, но не прочиталась — запуск обычный, а прежний счёт обрывов цел: поверх него ничего не пишется. Она
 *   читается ещё раз перед следующей записью, и счёт идёт с неё, как шёл бы с начала.
 * - Безопасным запуск посреди сеанса не становится: что загружено, решено в начале.
 * - Запуск без метки, дошедший до `ready`, пишет поверх: он сбросил бы любой прежний счёт.
 */
class MarkFile {
public:
	/* begin — `obs_module_load`: прочесть прошлую метку, с короткими повторами, и записать `load`. */
	SaveWord begin(FileDoor given, const Facts &facts);

	/* reach — новый этап; тот же этап не пишется. */
	SaveWord reach(Stage stage);

	/* try_again — «Попробовать снова»: следующий запуск обычный. */
	SaveWord try_again();

	/* mark — метка этого запуска. */
	const Mark &mark() const { return now; }

	/* is_unread — прошлая метка есть, но не прочитана: прежний счёт лежит на диске. */
	bool is_unread() const { return unread; }

private:
	void read_late();
	SaveWord save();

	FileDoor door;
	Mark now;
	bool unread = false;
};

} // namespace overlay::run
