/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <optional>
#include <string>

#include "backoff.hpp"

namespace overlay::dock {

const Milliseconds SLIDER_QUIET = Milliseconds(150); // ползунок шлёт после стольких тишины, как `ui/volume.ts`

/* NumberRange — пределы поля `number`. */
struct NumberRange {
	long long min = 0;
	long long max = 0;
};

/* NumberText — разобранный текст поля: годится ли он и какое число в нём (пусто — значение сервера). */
struct NumberText {
	bool fits = false;
	std::optional<long long> value;
};

/* read_number — текст поля → целое в пределах; пустой текст — значение сервера. */
NumberText read_number(const std::string &text, const NumberRange &range);

/*
 * NumberField — поле `number`: своя правка держится, пока её не отправит кнопка.
 *
 * Заметки:
 * - Новый вид не переписывает поле, которое стример правит: его значение ждёт до отправки.
 *
 * Подробно: книга overlay.uz о плагине «Родной док»
 */
class NumberField {
public:
	/* serve — значение из вида. */
	void serve(std::optional<long long> value);

	/* edit — стример набрал своё. */
	void edit(std::optional<long long> value);

	/* sent — кнопка отправила поле: дальше оно снова показывает сервер. */
	void sent();

	/* shown — что стоит в поле. */
	std::optional<long long> shown() const;

	/* edited — в поле своя правка. */
	bool edited() const { return editing; }

private:
	std::optional<long long> served;
	std::optional<long long> local;
	bool editing = false;
};

/*
 * SliderSend — ползунок: команда уходит после 150 мс тишины, а не на каждый шаг.
 *
 * Заметки:
 * - Пока значение ждёт отправки, новый вид ползунок не двигает (`waiting`).
 */
class SliderSend {
public:
	/* move — стример сдвинул ползунок. */
	void move(int value, Clock::time_point now);

	/* due — значение к отправке в момент `now`; ещё рано или нечего — пусто. */
	std::optional<int> due(Clock::time_point now);

	/* next — когда спросить `due` снова; ждать нечего — пусто. */
	std::optional<Clock::time_point> next() const;

	/* waiting — есть значение, которое ещё не ушло. */
	bool waiting() const { return pending.has_value(); }

private:
	std::optional<int> pending;
	Clock::time_point moved;
};

} // namespace overlay::dock
