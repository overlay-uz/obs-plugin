/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>

namespace overlay {

using Clock = std::chrono::steady_clock;
using Milliseconds = std::chrono::milliseconds;

const int CLOSE_NORMAL = 1000;     // стол привязки: срок кода вышел или всё сделано
const int CLOSE_GOING_AWAY = 1001; // сервер уходит
const int CLOSE_TRY_LATER = 1013;  // флаг `plugin` выключен или сервер занят
const int CLOSE_RESTARTING = 1012; // сервер перезапускается
const int CLOSE_TOKEN_GONE = 4002; // устройство отвязано: токена больше нет
const int CLOSE_REPLACED = 4004;   // тот же токен позвонил с другого сокета
const int NO_CLOSE_CODE = 0;       // связь оборвалась без кадра закрытия

/* Random — случайная длительность от 0 до `limit` включительно; тест подставляет свою. */
using Random = std::function<Milliseconds(Milliseconds limit)>;

/*
 * Backoff — задержка переподключения к серверу: 1 с, затем вдвое, не больше 30 с, как у
 * исходящих сокетов v2 (`kernel/backoff.go`).
 *
 * Заметки:
 * - К 1 с задержка возвращается, только когда связь продержалась 10 с: сервер, который
 *   принимает и сразу рвёт связь, не получает попытку каждую секунду.
 * - Время — по монотонным часам и приходит снаружи: тест двигает его сам.
 */
class Backoff {
public:
	/* next — верхняя граница ожидания перед следующей попыткой. */
	Milliseconds next(Clock::time_point now);

	/* opened — связь поднялась: продержится — задержка сбросится. */
	void opened(Clock::time_point now);

private:
	Milliseconds delay = BASE;
	bool up = false;
	Clock::time_point since;

	static constexpr Milliseconds BASE = Milliseconds(1000);
	static constexpr Milliseconds MAX = Milliseconds(30000);
	static constexpr Milliseconds STABLE = Milliseconds(10000);
};

/* Redial — что делать после конца связи. */
struct Redial {
	bool again = true;
	bool drop_token = false;
	Milliseconds wait = Milliseconds(0);
};

/* RedialInput — как кончилась связь и чем считать ожидание. */
struct RedialInput {
	int close_code = NO_CLOSE_CODE;
	Clock::time_point now;
	Random random;
};

/*
 * plan_redial — код закрытия → следующий шаг.
 *
 * Заметки:
 * - Только 4002 забирает токен и прекращает звонки; всё остальное, 503 при апгрейде и флаг тоже,
 *   токен оставляет.
 * - Разброс полный (0..задержка): тысячи плагинов после деплоя не приходят в одну секунду.
 *
 * Подробно: книга overlay.uz о плагине «Плагин»
 */
Redial plan_redial(const RedialInput &input, Backoff &backoff);

/* close_code_of — код из кадра закрытия WebSocket (первые два байта); нет кода — `NO_CLOSE_CODE`. */
int close_code_of(const char *payload, size_t size);

} // namespace overlay
