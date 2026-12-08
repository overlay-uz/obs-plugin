/* SPDX-License-Identifier: GPL-2.0-only */

#pragma once

#include "../core/safe_zones.hpp"

namespace overlay {

/*
 * draw_zones — полупрозрачные прямоугольники зон площадок поверх картинки; в потоке графики OBS, внутри
 * вида картинки, где единица — пиксель экрана, а начало — её левый верх.
 *
 * Заметки:
 * - Эффект `OBS_EFFECT_SOLID` после текстуры холста, вне его линейного sRGB, — по образцу рамок
 *   безопасной зоны Aitum Vertical (`display-helpers.hpp`), только заливками вместо линий.
 * - Каждый прямоугольник — спрайт своего размера: своих вершин у дока нет, и уходить им некуда.
 */
void draw_zones(const zones::ShapesInput &input);

} // namespace overlay
