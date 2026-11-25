/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <map>
#include <string>
#include <vector>

namespace overlay::pictures {

/* Scene — одно состояние комнаты для картинок: имя файлов, подпись, доки и потерян ли сервер. */
struct Scene {
	std::string name;
	std::string caption;
	std::vector<std::string> docks;
	bool lost = false;
};

/* Languages — языки картинок по порядку страницы: русский первым, его читает владелец. */
const std::vector<std::string> &languages();

/* picture_name — имя файла картинки дока: `<сцена>.<язык>.<док>.png`. */
std::string picture_name(const Scene &scene, const std::string &lang, const std::string &dock);

/*
 * index_html — страница с картинками и подписями по-русски: сцена, под ней три языка рядами.
 *
 * Заметки:
 * - Картинка дока, что шире своего окна (`wide`: имя файла → px), помечена «шире дока на N px».
 * - Подписи сцен приходят от сервера (`scenes.json`), страница только расставляет их: HTML собран
 *   с экранированием, картинки лежат рядом с ней.
 */
std::string index_html(const std::vector<Scene> &scenes, const std::map<std::string, int> &wide);

} // namespace overlay::pictures
