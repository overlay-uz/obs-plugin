/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <optional>
#include <string>

#include "backoff.hpp"

namespace overlay::dock {

const Milliseconds CONFIRM_TIME = Milliseconds(3000); // взвод живёт столько, как `CONFIRM_MS` дока
const Milliseconds CONFIRM_GUARD = Milliseconds(300); // второй щелчок двойного — та же случайность

/* Press — что делает нажатие кнопки с `confirm: second`. */
enum class Press { Arm, Fire, Ignore };

/*
 * Arming — кнопки со второго нажатия, как у кнопок веб-дока.
 *
 * Заметки:
 * - Взведена одна кнопка на все доки: нажатие другой взводит её, а прежняя гаснет.
 * - Взвод держит кнопку вместе с её `arg`: сменилась карточка под SKIP — это уже другая кнопка, и её
 *   второе нажатие ещё не было первым.
 * - Время — монотонные часы, которые даёт вызывающий: это отрезки, а не моменты.
 */
class Arming {
public:
	/* press — нажатие кнопки `id` с аргументом `arg` в момент `now`. */
	Press press(const std::string &id, const std::string &arg, Clock::time_point now);

	/* armed — кнопка `id` с аргументом `arg` ждёт второго нажатия. */
	bool armed(const std::string &id, const std::string &arg, Clock::time_point now) const;

	/* ends — когда взвод погаснет сам; его нет — пусто. */
	std::optional<Clock::time_point> ends() const;

	/* clear — погасить взвод: связь пропала или кнопку убрали. */
	void clear();

private:
	std::string id;
	std::string arg;
	Clock::time_point at;
	bool on = false;
};

} // namespace overlay::dock
