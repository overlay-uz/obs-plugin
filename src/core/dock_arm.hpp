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
 * Arming — кнопки со второго нажатия, как `confirm-button.tsx` и `ui/live-guard.ts` веб-дока.
 *
 * Заметки:
 * - Взведена одна кнопка на все доки: нажатие другой взводит её, а прежняя гаснет.
 * - Время — монотонные часы, которые даёт вызывающий: это отрезки, а не моменты.
 *
 * Подробно: книга overlay.uz о плагине «Родной док»
 */
class Arming {
public:
	/* press — нажатие кнопки `id` в момент `now`. */
	Press press(const std::string &id, Clock::time_point now);

	/* armed — кнопка `id` ждёт второго нажатия. */
	bool armed(const std::string &id, Clock::time_point now) const;

	/* ends — когда взвод погаснет сам; его нет — пусто. */
	std::optional<Clock::time_point> ends() const;

	/* clear — погасить взвод: связь пропала или кнопку убрали. */
	void clear();

private:
	std::string id;
	Clock::time_point at;
	bool on = false;
};

} // namespace overlay::dock
