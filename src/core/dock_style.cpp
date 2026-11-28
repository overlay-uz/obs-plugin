/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "dock_style.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>

namespace overlay::dock {

namespace {

const Rgb BLUE = {37, 99, 235};   // #2563EB: горящая кнопка и включённый переключатель
const Rgb RED = {220, 38, 38};    // #DC2626: пилюля LIVE и опасная кнопка
const int LIGHT_LUMA = 140;       // яркость фона, с которой тема считается светлой
const double TITLE_SCALE = 0.85;  // подпись секции капсом — мельче текста
const double SMALLEST_POINTS = 7; // мельче подпись не становится
const int LINE_PERCENT = 18;      // доля текста в цвете разделителя
const int CARD_PERCENT = 5;       // доля текста в фоне карточки
const int MUTED_PERCENT = 60;     // доля текста в цвете подписи секции
const int TRACK_PERCENT = 35;     // доля текста в дорожке выключенного переключателя

/*
 * RULES — таблица с подстановками `@имя@`; цвета и размеры — из `values_of`.
 *
 * Заметки:
 * - Фона самой панели таблица не трогает: панель дока «Здоровье» — сам виджет дока, и его фон `bg_base` красит тема
 *   OBS (`OBSDock > QWidget`); прозрачная панель показала бы под собой тёмный фон окна.
 */
const char *const RULES = R"(
QWidget#dock-content, QScrollArea#dock-scroll, QScrollArea#dock-scroll > QWidget {
    background: transparent;
}
QWidget#dock-section { background: transparent; border: none; border-top: 1px solid @line@; }
QLabel#dock-section-title { color: @muted@; font-size: @title@pt; font-weight: 600; }
QLabel#dock-live[class~="text-danger"] {
    background-color: @red@;
    color: #FFFFFF;
    font-weight: bold;
    border-radius: @pill@px;
    padding: 1px @pill@px;
}
QPushButton {
    background-color: @button@;
    color: @text@;
    border: 1px solid @line@;
    border-radius: 6px;
    padding: 4px 8px;
}
QPushButton:hover { border-color: @muted@; }
QPushButton[class~="button-primary"] { background-color: @blue@; color: #FFFFFF; border-color: @blue@; }
QPushButton[class~="text-danger"] { background-color: @red@; color: #FFFFFF; border-color: @red@; }
QPushButton:disabled { color: @muted@; }
QPushButton#dock-more { background: transparent; border: none; color: @muted@; padding: 2px; }
QPushButton#dock-more:hover { color: @text@; }
QLineEdit#dock-number {
    background-color: @window@;
    border: 1px solid @line@;
    border-radius: 6px;
    padding: 2px 6px;
    max-width: 64px;
}
QFrame#dock-card { background-color: @card@; border: 1px solid @line@; border-radius: 8px; }
QLabel#dock-card-title { font-weight: bold; }
QLabel#dock-card-amount { color: @gold@; font-weight: bold; }
QSlider::sub-page:horizontal { background-color: @blue@; }
QCheckBox#dock-switch { spacing: 8px; }
QCheckBox#dock-switch::indicator,
QCheckBox#dock-switch::indicator:checked,
QCheckBox#dock-switch::indicator:unchecked,
QCheckBox#dock-switch::indicator:hover,
QCheckBox#dock-switch::indicator:checked:hover,
QCheckBox#dock-switch::indicator:unchecked:hover,
QCheckBox#dock-switch::indicator:disabled {
    width: 30px;
    height: 16px;
    border: none;
    background: transparent;
    image: none;
}
)";

std::string points_text(double points)
{
	char text[16];

	std::snprintf(text, sizeof(text), "%.1f", points);

	return text;
}

std::map<std::string, std::string> values_of(const StyleInput &input)
{
	bool light = is_light(input.base);
	double title = std::max(SMALLEST_POINTS, input.points * TITLE_SCALE);
	int pill = static_cast<int>(std::lround(input.points * 0.9));

	return {
		{"line", hex(mix(input.text, input.base, LINE_PERCENT))},
		{"muted", hex(mix(input.text, input.base, MUTED_PERCENT))},
		{"card", hex(mix(input.text, input.base, CARD_PERCENT))},
		{"text", hex(input.text)},
		{"button", hex(input.button)},
		{"window", hex(input.window)},
		{"blue", hex(BLUE)},
		{"red", hex(RED)},
		{"gold", hex(gold(light))},
		{"title", points_text(title)},
		{"pill", std::to_string(pill)},
	};
}

} // namespace

bool is_light(Rgb color)
{
	int luma = (color.red * 299 + color.green * 587 + color.blue * 114) / 1000;

	return luma >= LIGHT_LUMA;
}

Rgb mix(Rgb first, Rgb second, int percent)
{
	auto part = [percent](int a, int b) {
		return (a * percent + b * (100 - percent) + 50) / 100;
	};

	return {part(first.red, second.red), part(first.green, second.green), part(first.blue, second.blue)};
}

std::string hex(Rgb color)
{
	char text[8];

	std::snprintf(text, sizeof(text), "#%02X%02X%02X", std::clamp(color.red, 0, 255),
		      std::clamp(color.green, 0, 255), std::clamp(color.blue, 0, 255));

	return text;
}

Rgb gold(bool light)
{
	return light ? Rgb{161, 98, 7} : Rgb{234, 179, 8};
}

Rgb switch_track(const StyleInput &input, bool on)
{
	return on ? BLUE : mix(input.text, input.base, TRACK_PERCENT);
}

std::string ours_style(const StyleInput &input)
{
	std::string text = RULES;

	for (const auto &entry : values_of(input)) {
		std::string mark = "@" + entry.first + "@";

		for (size_t at = text.find(mark); at != std::string::npos; at = text.find(mark, at)) {
			text.replace(at, mark.size(), entry.second);
			at += entry.second.size();
		}
	}

	return text;
}

} // namespace overlay::dock
