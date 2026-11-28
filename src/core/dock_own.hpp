/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <optional>
#include <string>
#include <vector>

#include "dock_diff.hpp"
#include "dock_view.hpp"

namespace overlay::dock {

/*
 * Своя секция плагина в доке «Здоровье»: «Мультистрим и вертикаль» из его собственных выходов, тем же
 * видом, что секции сервера.
 *
 * Заметки:
 * - Её рисует плагин, а не сервер: сервер не может спрятать или переписать, куда уходит видео.
 * - Вне эфира и при закрытом флаге `multistream` секции нет вовсе: настройки площадок — кнопкой в доке
 *   OBS «Управление» и пунктом «Сервис».
 */

const char *const OWN_DOCK = "health";            // док своей секции
const char *const OWN_AFTER = "health.telemetry"; // секция сервера, под которой она стоит
const char *const OWN_SECTION = "plugin.streams"; // id своей секции: ни одна секция сервера его не берёт

/* OwnLine — строка выхода словами плагина и беда ли это. */
struct OwnLine {
	std::string text;
	bool trouble = false;
};

/* streams_section — своя секция из строк выходов; строк нет — секции нет. */
std::optional<Section> streams_section(const std::string &title, const std::vector<OwnLine> &lines);

/* own_plan — план своей секции: в первый раз — `Add` (умолчание свёрнутости), дальше — `Update`. */
SectionPlan own_plan(const Section &section, bool first);

} // namespace overlay::dock
