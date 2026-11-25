/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include "dock_view.hpp"

namespace overlay::dock {

/*
 * Как выглядит кнопка дока: обычная, горящая (`active`) или опасная (`danger` и взведённая).
 *
 * Заметки:
 * - Запертая или выключенная кнопка всегда обычная: её рисует правило темы OBS для выключенной
 *   кнопки (тусклая, без заливки). Иначе BREACH без связи горел бы красным среди погасших кнопок.
 *
 * Подробно: книга overlay.uz о плагине «Родной док»
 */

/* Look — вид кнопки; Qt переводит его в класс темы OBS. */
enum class Look { Plain, Primary, Danger };

/* ButtonState — что решает вид: оттенок вида, горит ли, взведена ли и можно ли её нажать. */
struct ButtonState {
	Tone tone = Tone::Plain;
	bool active = false;
	bool armed = false;
	bool enabled = true;
};

/* button_look — вид кнопки в этом состоянии. */
Look button_look(const ButtonState &state);

} // namespace overlay::dock
