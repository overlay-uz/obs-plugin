/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <chrono>
#include <optional>
#include <string>
#include <vector>

#include "backoff.hpp"
#include "cover.hpp"

namespace overlay::cover {

/* STATE_EVENT — своё событие плагина: какие наши страницы закрыты картинкой игры целиком. */
const char *const STATE_EVENT = "OverlayCovered";

const Clock::duration REST_AFTER = std::chrono::seconds(1); // столько закрыто подряд — страница отдыхает

/* state_data — данные события: `{"inputs": [...]}`. */
std::string state_data(const Names &inputs);

/* clean_state — данные события только из имён; кривые — пусто. */
std::string clean_state(const std::string &data);

/*
 * Steady — что из закрытого сказать серверу: открылось — сразу, закрылось — после `REST_AFTER` подряд.
 *
 * Заметки:
 * - Мигающий элемент не будит и не усыпляет фон по очереди: каждое открытие начинает счёт заново.
 */
class Steady {
public:
	/* look — закрытое сейчас → список к отправке; прежний список — пусто. */
	std::optional<Names> look(const Names &covered, Clock::time_point now);

	/* said — последний список: он же уходит после каждого hello. */
	const Names &said() const;

private:
	struct Since {
		std::string name;
		Clock::time_point at;
	};

	std::vector<Since> held;
	Names told;
};

/* Moment — событие интерфейса OBS, важное слежке. */
enum class Moment { Loaded, Cleanup, Collected, Exiting, Other };

/*
 * Gate — когда слежка смеет смотреть на сцены: от конца загрузки до выхода, кроме смены коллекции.
 */
class Gate {
public:
	void take(Moment moment);
	bool open() const;

private:
	bool loaded = false;
	bool clearing = false;
	bool exiting = false;
};

} // namespace overlay::cover
