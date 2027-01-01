/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include "backoff.hpp"
#include "dock_time.hpp"

namespace overlay::dock {

/* CUE_PAUSES — паузы сигнала стоящей тревоги (`CUE_PAUSES_MS` веб-дока): 0, 30 и 60 с, дальше — последняя. */
const std::array<Milliseconds, 3> CUE_PAUSES = {Milliseconds(30000), Milliseconds(30000), Milliseconds(300000)};

const Milliseconds RESTART_WINDOW = Milliseconds(300000); // столько помнится жизнь, с которой сервер встал заново
const size_t RESTART_ALARM_COUNT = 3;                     // столько в окне — сервер падает по кругу

/*
 * CueGate — решает, звучать ли сейчас сигналу о бедах, что стоят (`repeatingCue` веб-дока).
 *
 * Заметки:
 * - Беда, которой только что не было, начинает паузы заново; ушедшая — ничего.
 */
class CueGate {
public:
	/* open — звучать ли сейчас, при бедах `troubles`; пусто — тревоги нет. */
	bool open(const std::vector<std::string> &troubles, Clock::time_point now);

	/* due — когда сигнал прозвучит снова; тревоги нет — пусто. */
	std::optional<Clock::time_point> due() const;

private:
	std::vector<std::string> known;
	size_t times = 0; // сколько раз стоящая тревога уже прозвучала
	Clock::time_point played;
};

/*
 * ServerAlarm — беды сервера, что плагин видит сам, и когда о них звучать: сокета нет дольше 10 с или
 * комната встаёт заново третий раз за пять минут. Сервер, которого нет, о себе не скажет.
 *
 * Заметки:
 * - О пропаже звучит только связь, что в этом запуске OBS уже была и принесла вид: сервер, которого не было
 *   с начала, — не новость, и сделать со своим OBS стример ничего не может. Строка стоит в обоих случаях.
 * - Новая жизнь — вид с другой `life`. Сон комнаты сюда не попадает: пока сокет плагина есть, комната не
 *   спит, а трёх снов в окно не вместить.
 */
class ServerAlarm {
public:
	/* lost — сокет пропал; повтор не сдвигает начало. */
	void lost(Clock::time_point now);

	/* found — сокет снова есть. */
	void found();

	/* seen — пришёл вид жизни `life`. */
	void seen(const std::string &life, Clock::time_point now);

	/* forget — устройство отвязано: прежний сервер больше не наш. */
	void forget();

	/* down — сокета нет дольше 10 с: строка тревоги и запертые кнопки. */
	bool down(Clock::time_point now) const;

	/* looping — сервер падает по кругу. */
	bool looping(Clock::time_point now) const;

	/* ring — звучать ли сигналу сейчас. */
	bool ring(Clock::time_point now);

	/* due — ближайший миг, когда тревога встанет или прозвучит снова; ждать нечего — пусто. */
	std::optional<Clock::time_point> due(Clock::time_point now) const;

private:
	/* met — сервер в этом запуске OBS уже был: пришёл хоть один вид. */
	bool met() const;

	LinkWatch link;
	CueGate cue;
	std::string life; // жизнь последнего вида; пусто — видов ещё не было
	std::vector<Clock::time_point> restarts;
};

} // namespace overlay::dock
