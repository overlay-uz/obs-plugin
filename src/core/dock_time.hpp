/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <optional>
#include <string>

#include "backoff.hpp"
#include "dock_view.hpp"

namespace overlay::dock {

const Milliseconds LINK_ALARM_AFTER = Milliseconds(10000); // «Нет связи с сервером» — после стольких без сокета

/*
 * ServerClock — часы сервера в доке: `at` вида и монотонные часы OBS от его прихода.
 *
 * Заметки:
 * - Часы стены OBS не участвуют: у машины OBS своё время (CLAUDE.md «Bus», `bus.now()`).
 * - Нового вида нет — часы идут дальше от последнего, и таймеры не замирают.
 *
 * Подробно: книга overlay.uz о плагине «Родной док»
 */
class ServerClock {
public:
	/* anchor — пришёл вид, построенный сервером в `at`. */
	void anchor(long long at, Clock::time_point received);

	/* now — время сервера, мс, в монотонный момент `moment`; якоря нет — 0. */
	long long now(Clock::time_point moment) const;

private:
	long long at = 0;
	Clock::time_point received;
	bool set = false;
};

/* line_text — строка с `{t}`: мм:сс до `until` или от `since` по часам сервера `server_now`. */
std::string line_text(const Line &line, long long server_now);

/* uptime_text — сколько идёт эфир: ч:мм:сс. */
std::string uptime_text(long long since, long long server_now);

/*
 * LinkWatch — своя тревога плагина: сокета нет дольше 10 с.
 *
 * Заметки:
 * - Пока она стоит, доки запирают кнопки и пишут время своих данных (CLAUDE.md «Server link»).
 */
class LinkWatch {
public:
	/* lost — сокет пропал; повтор не сдвигает начало. */
	void lost(Clock::time_point now);

	/* found — сокет снова есть. */
	void found();

	/* standing — тревога стоит. */
	bool standing(Clock::time_point now) const;

	/* due — когда тревога встанет; сокет есть — пусто. */
	std::optional<Clock::time_point> due() const;

private:
	std::optional<Clock::time_point> since;
};

} // namespace overlay::dock
