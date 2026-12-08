/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <cstdint>

namespace overlay::preview {

/*
 * Место картинки холста в доке «overlay.uz · Вертикаль»: размер экрана в пикселях и прямоугольник 9:16
 * в нём.
 *
 * Заметки:
 * - Экран OBS меряется в пикселях экрана, а виджет Qt — в логических: на 150 % масштаба Windows без
 *   коэффициента картинка вышла бы мутной и меньше дока.
 * - Картинка вписывается целиком и стоит по центру, лишнее по краям — полосы фона.
 */

/* Size — ширина и высота в пикселях. */
struct Size {
	uint32_t width = 0;
	uint32_t height = 0;
};

/* Rect — прямоугольник в пикселях экрана: левый верхний угол и размер. */
struct Rect {
	int x = 0;
	int y = 0;
	int width = 0;
	int height = 0;
};

/* LogicalSize — размер виджета Qt в логических точках и коэффициент пикселей его экрана. */
struct LogicalSize {
	int width = 0;
	int height = 0;
	double ratio = 1.0;
};

/* pixel_size — размер экрана в пикселях: логический размер на коэффициент, с округлением; кривое — ноль. */
Size pixel_size(const LogicalSize &logical);

/* fit — холст целиком по центру области с сохранением пропорций; пустой холст или область — пусто. */
Rect fit(Size canvas, Size area);

} // namespace overlay::preview
