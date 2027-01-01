/* SPDX-License-Identifier: GPL-2.0-or-later */

#include <cstring>

#include <curl/curl.h>
#include <obs-frontend-api.h>
#include <obs-module.h>
#include <plugin-support.h>

#include "obs/app.hpp"
#include "obs/run_mark.hpp"
#include "obs/safe_start.hpp"

/*
 * Плагин overlay.uz для OBS: привязка кодом, связь с сервером, белый список запросов, док и уровень
 * микрофона. Здесь только точки входа модуля, всё остальное — в `overlay::App`.
 *
 * Заметки:
 * - Связь и измеритель стартуют не раньше `obs_module_post_load`: к этому времени obs-websocket и
 *   obs-browser уже загружены.
 * - Журнал — через `blog` с приставкой `[overlay-uz]`: ни данных запросов, ни токена в нём нет.
 * - Вторая копия модуля (OBS 32 нашёл и ручную копию в папке программы) не загружается: два плагина
 *   звонили бы серверу одним токеном и сменяли бы друг друга кодом 4004.
 */

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE(PLUGIN_NAME, "en-US")

namespace {

overlay::App app;
overlay::RunMark run;

/* Twin — поиск другой загруженной копии этого модуля: имя его файла и найдена ли она. */
struct Twin {
	const char *file;
	bool found;
};

void look_for_twin(void *param, obs_module_t *module)
{
	Twin *twin = static_cast<Twin *>(param);
	const char *file = obs_get_module_file_name(module);

	if (module != obs_current_module() && file != nullptr && twin->file != nullptr &&
	    std::strcmp(file, twin->file) == 0) {
		twin->found = true;
	}
}

/* try_again — кнопка безопасного запуска: следующий запуск обычный. */
void try_again()
{
	run.try_again();
}

bool has_twin()
{
	Twin twin = {obs_get_module_file_name(obs_current_module()), false};

	obs_enum_modules(look_for_twin, &twin);

	return twin.found;
}

} // namespace

bool obs_module_load(void)
{
	if (has_twin()) {
		obs_log(LOG_ERROR, "another copy of the plugin is already loaded: this one stays off");

		return false;
	}

	run.begin();

	if (run.safe()) {
		return true;
	}

	curl_global_init(CURL_GLOBAL_DEFAULT);

	app.load();

	return true;
}

void obs_module_post_load(void)
{
	run.reach(overlay::run::Stage::PostLoad);

	if (run.safe()) {
		overlay::add_safe_dock(try_again);

		return;
	}

	app.post_load();
}

void obs_module_unload(void)
{
	if (!run.safe()) {
		app.unload();
		curl_global_cleanup();
	}

	run.end();
}
