/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <obs-frontend-api.h>

#include "../core/run_mark_file.hpp"

namespace overlay {

/*
 * RunMark — файл метки этапа `run.json` в папке настроек плагина: читается на старте, пишется при смене этапа.
 *
 * Заметки:
 * - `ready` пишется очередным вызовом Qt после `FINISHED_LOADING`: к нему окно OBS уже работает, а сбой в
 *   чьей-то работе конца загрузки остаётся обрывом загрузки, в каком бы порядке OBS ни звал плагины.
 * - Все шаги идут в потоке интерфейса OBS: замок не нужен.
 */
class RunMark {
public:
	/* begin — `obs_module_load`: прочесть прошлую метку, записать `load` и слушать события интерфейса. */
	void begin();

	/* safe — этот запуск безопасный: только док привязки. */
	bool safe() const;

	/* reach — новый этап; тот же этап не пишется. */
	void reach(run::Stage stage);

	/* try_again — «Попробовать снова»: следующий запуск обычный. */
	void try_again();

	/* end — `obs_module_unload`: перестать слушать и записать `clean`. */
	void end();

private:
	static void on_frontend_event(enum obs_frontend_event event, void *param);

	run::MarkFile file;
};

} // namespace overlay
