/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <string>
#include <vector>

namespace overlay::dock {

/*
 * Классы текста тем OBS 32.0.4 (`frontend/data/themes/Yami.obt` и `System.obt`): размер и жирность,
 * списанные с файлов тем; варианты Yami (`Yami_*.ovt`) этих классов не трогают.
 *
 * Заметки:
 * - Док ставит только класс, что ни в одной теме не меняет размер (`keeps_base_size`): `text-heading`
 *   в Yami — 2,5 базового шрифта, в System — 36px, и заголовки секций выходили вдвое крупнее OBS.
 * - Картинки дока берут размеры Yami отсюда же (`yami_text_rules`): картинка не расходится с темой.
 *
 * Подробно: книга overlay.uz о плагине «Шрифты дока»
 */

/* ThemeText — класс темы: множитель шрифта в Yami (в десятых, 0 — не задан), размер в System
 * (пусто — не задан) и жирный ли он в Yami. */
struct ThemeText {
	std::string name;
	int yami_scale_tenths;
	std::string system_size;
	bool bold;
};

/* YAMI_FONT_SCALE — «Размер шрифта» OBS по умолчанию (`FontScale` в `OBSApp.cpp`): база Yami — 10pt. */
const int YAMI_FONT_SCALE = 10;

/* theme_texts — классы тем OBS 32.0.4, что может поставить док, с их размерами. */
const std::vector<ThemeText> &theme_texts();

/* keeps_base_size — известен ли класс и рисуется ли он базовым шрифтом во всех темах. */
bool keeps_base_size(const std::string &name);

/* yami_text_rules — правила таблицы стилей с размерами классов Yami при шрифте OBS по умолчанию. */
std::string yami_text_rules();

} // namespace overlay::dock
