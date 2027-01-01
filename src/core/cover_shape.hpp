/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <vector>

namespace overlay::cover {

/* Size — ширина и высота в пикселях. */
struct Size {
	double width = 0;
	double height = 0;
};

/* Point — точка холста. */
struct Point {
	double x = 0;
	double y = 0;
};

/*
 * Affine — куда элемент кладёт свою картинку: строки `matrix4` libobs без глубины,
 * `x' = x·xx + y·yx + dx`, `y' = x·xy + y·yy + dy`.
 */
struct Affine {
	double xx = 1;
	double xy = 0;
	double yx = 0;
	double yy = 1;
	double dx = 0;
	double dy = 0;
};

/* Shape — выпуклый многоугольник; пустой — ничего не видно. */
using Shape = std::vector<Point>;

/* box — прямоугольник от начала координат. */
Shape box(const Size &size);

/* moved — фигура на новом месте. */
Shape moved(const Shape &shape, const Affine &place);

/* clipped — часть фигуры внутри прямоугольника от начала координат. */
Shape clipped(const Shape &shape, const Size &size);

/* holds — `outer` содержит каждую вершину `inner`, с допуском `slack` пикселей. */
bool holds(const Shape &outer, const Shape &inner, double slack);

} // namespace overlay::cover
