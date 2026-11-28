/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <string>

namespace overlay::dock {

/*
 * Свой стиль родного дока («наш стиль» веб-дока): таблица стилей Qt
 * поверх темы OBS, из цветов её палитры.
 *
 * Заметки:
 * - Фон, текст и кнопки берутся из палитры темы (Yami, Light и любой другой), свои — только синий, красный
 *   эфира и золото суммы: док читается и на тёмной теме, и на светлой.
 * - Таблица ставится на панель дока, а не на приложение: она ближе к виджетам, чем тема, и перебивает её
 *   только внутри наших доков.
 */

/* Rgb — цвет палитры темы. */
struct Rgb {
	int red = 0;
	int green = 0;
	int blue = 0;
};

/* StyleInput — что таблица берёт из темы: цвета палитры и базовый шрифт виджета. */
struct StyleInput {
	Rgb base;           // фон дока (`palette_base` темы: `bg_base` Yami)
	Rgb window;         // фон окна (`palette_window`): поле ввода
	Rgb text;           // текст
	Rgb button;         // кнопка
	double points = 10; // базовый шрифт виджета в пунктах
};

/* is_light — светлая ли тема: по яркости фона дока. */
bool is_light(Rgb color);

/* mix — смесь двух цветов: `percent` первого, остальное второго. */
Rgb mix(Rgb first, Rgb second, int percent);

/* hex — `#RRGGBB` для таблицы стилей. */
std::string hex(Rgb color);

/* gold — золото суммы доната: на светлой теме темнее, чтобы читалось. */
Rgb gold(bool light);

/* switch_track — дорожка переключателя: включён — наш синий, выключен — серый от темы. */
Rgb switch_track(const StyleInput &input, bool on);

/* ours_style — таблица стилей дока: прозрачный фон, подписи секций, пилюля LIVE, кнопки, карточка, поля. */
std::string ours_style(const StyleInput &input);

} // namespace overlay::dock
