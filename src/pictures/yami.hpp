/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <QString>

namespace overlay::pictures {

/*
 * yami_style — таблица стилей, похожая на тему Yami из OBS 32: цвета и размеры Yami при обычных
 * настройках OBS (шрифт 10, отступ 4), расписанные руками, без переменных темы.
 *
 * Заметки:
 * - Это картинка, а не OBS: у настоящей темы свои значки (галочка, стрелки), которых здесь нет.
 * - Классы `.text-danger` и прочие, что ставит `set_class`, здесь выбираются как `[class~="…"]`.
 */
QString yami_style();

} // namespace overlay::pictures
