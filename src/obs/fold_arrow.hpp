/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <QIcon>

class QToolButton;

namespace overlay {

/*
 * Стрелка сворачивания секции, нарисованная плагином: треугольник цвета текста темы, ⅔ высоты строки.
 *
 * Заметки:
 * - `setArrowType` рисует стиль темы OBS, и он не слушает `iconSize`: стрелка выходила крупной и в залитом
 *   квадрате. Своя картинка и плоская кнопка без рамки и фона дают малую стрелку при прежнем месте нажатия.
 * - Картинка — в пикселях экрана (`devicePixelRatioF`): на HiDPI она не размыта.
 */

/* fold_icon — стрелка вниз (раскрыта) или вправо (свёрнута) цвета текста виджета. */
QIcon fold_icon(const QWidget *widget, bool open);

/* style_fold_button — кнопка стрелки: плоская, без рамки и фона, прежний размер места нажатия. */
void style_fold_button(QToolButton *button);

/* set_fold — показать стрелку раскрытой или свёрнутой секции. */
void set_fold(QToolButton *button, bool open);

} // namespace overlay
