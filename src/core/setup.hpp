/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <string>
#include <vector>

#include "url.hpp"

namespace overlay::setup {

/*
 * Автонастройка сцены (`OverlaySetupScene`): плагин ставит «Фон» и «Оверлей» в названную сцену.
 *
 * Заметки:
 * - Имена закреплены здесь, адрес — только наш хост и путь своей страницы: сломанный сервер не
 *   поставит в OBS ни чужой источник, ни чужую страницу.
 * - Источник с таким именем уже есть — обновляется он сам, второго не бывает: одинаковые имена
 *   роняли OBS.
 */

const char *const REQUEST = "OverlaySetupScene";
const char *const BACKGROUND_NAME = "Overlay · Фон";
const char *const OVERLAY_NAME = "Overlay · Оверлей";
const char *const BACKGROUND_PATH = "/widgets/background/";
const char *const OVERLAY_PATH = "/scene/";
const char *const BROWSER_KIND = "browser_source";
const int WIDTH = 1920;
const int HEIGHT = 1080;
const int SCENE_NOT_FOUND = 600; // obs-websocket: ResourceNotFound
const int NAME_TAKEN = 601;      // obs-websocket: ResourceAlreadyExists — имя занято чужим источником

/* Ask — что просит сервер: сцена и адреса двух страниц с ключом. */
struct Ask {
	std::string scene;
	std::string background;
	std::string overlay;
};

/* Parsed — разобранный запрос или слова отказа (код 903). */
struct Parsed {
	Ask ask;
	std::string refusal;
};

/* parse — данные `{sceneName, backgroundUrl, overlayUrl}` → просьба; адрес не наш — отказ. */
Parsed parse(const std::string &data, const AppOrigin &origin);

/* Found — источник OBS с нашим именем: есть ли, какого вида, какой адрес. */
struct Found {
	bool exists = false;
	std::string kind;
	std::string url;
};

/* Step — что делать с источником. */
enum class Step { Create, Update, Refuse };

/*
 * step_for — создать, обновить или отказать.
 *
 * Заметки:
 * - Свой — только браузер на нашем хосте; иначе это источник стримера, и его не трогают.
 */
Step step_for(const Found &found, const AppOrigin &origin);

/* Source — наш источник: имя, адрес, звук через OBS и место — внизу сцены или вверху. */
struct Source {
	std::string name;
	std::string url;
	bool audio = false;
	bool bottom = false;
};

/* sources_of — два источника просьбы: «Фон» первым. */
std::vector<Source> sources_of(const Ask &ask);

/* browser_settings — настройки браузера текстом JSON: только адрес, размер и флаги. */
std::string browser_settings(const Source &source);

/* answer_data — ответ: что сделано с каждым источником, `created` или `updated`. */
std::string answer_data(const std::vector<Step> &steps);

} // namespace overlay::setup
