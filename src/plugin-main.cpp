/* SPDX-License-Identifier: GPL-2.0-or-later */

#include <curl/curl.h>
#include <obs-frontend-api.h>
#include <obs-module.h>
#include <plugin-support.h>

#include "obs/app.hpp"

/*
 * Плагин overlay.uz для OBS: привязка кодом, связь с сервером, белый список запросов, док и уровень
 * микрофона. Здесь только точки входа модуля, всё остальное — в `overlay::App`.
 *
 * Заметки:
 * - Связь и измеритель стартуют не раньше `obs_module_post_load`: к этому времени obs-websocket и
 *   obs-browser уже загружены.
 * - Журнал — через `blog` с приставкой `[overlay-uz]`: ни данных запросов, ни токена в нём нет.
 *
 * Подробно: книга overlay.uz о плагине «Плагин»
 */

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE(PLUGIN_NAME, "en-US")

namespace {

overlay::App app;

} // namespace

bool obs_module_load(void)
{
	curl_global_init(CURL_GLOBAL_DEFAULT);

	app.load();

	return true;
}

void obs_module_post_load(void)
{
	app.post_load();
}

void obs_module_unload(void)
{
	app.unload();

	curl_global_cleanup();
}
