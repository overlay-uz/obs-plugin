/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

namespace overlay::hold {

/* Moment — событие интерфейса OBS, важное удержанию сцен: перед обходом, после него, конец загрузки, выход. */
enum class Moment { Loaded, Clearing, Cleared, Exiting, Other };

/* Step — что сделать со ссылками: ничего, взять заново на все сцены или вернуть все. */
enum class Step { Nothing, Take, GiveBack };

/*
 * Plan — когда плагин держит сцены OBS: от события перед очисткой коллекции до события сразу после обхода.
 *
 * Заметки:
 * - До конца загрузки и после выхода сцены не берутся: вернуть их было бы некому.
 * - Возврат не ждёт одного `CLEANUP`: его делают и конец смены коллекции, и выход, а лишний возврат пуст.
 */
class Plan {
public:
	Step take(Moment moment);

private:
	bool loaded = false;
	bool exiting = false;
};

} // namespace overlay::hold
