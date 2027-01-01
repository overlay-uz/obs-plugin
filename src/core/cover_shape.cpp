/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "cover_shape.hpp"

#include <cmath>

namespace overlay::cover {

namespace {

const double VISIBLE_AREA = 0.5; // квадратных пикселей; меньше — полоска на краю, которой на экране нет

/* Border — прямая `x·a + y·b <= limit`, с одной стороны которой фигура остаётся. */
struct Border {
	double a;
	double b;
	double limit;
};

double beyond(const Point &point, const Border &border)
{
	return point.x * border.a + point.y * border.b - border.limit;
}

/* crossing — где отрезок пересекает прямую; концы по разные её стороны. */
Point crossing(const Point &from, const Point &to, const Border &border)
{
	const double start = beyond(from, border);
	const double part = start / (start - beyond(to, border));

	return {from.x + (to.x - from.x) * part, from.y + (to.y - from.y) * part};
}

/* cut — фигура по одну сторону прямой (шаг Сазерленда — Ходжмана). */
Shape cut(const Shape &shape, const Border &border)
{
	Shape kept;

	for (size_t i = 0; i < shape.size(); i++) {
		const Point &from = shape[i];
		const Point &to = shape[(i + 1) % shape.size()];
		const bool inside = beyond(from, border) <= 0;

		if (inside) {
			kept.push_back(from);
		}

		if (inside != (beyond(to, border) <= 0)) {
			kept.push_back(crossing(from, to, border));
		}
	}

	return kept;
}

/* turn_area — площадь со знаком обхода: у отражённой фигуры он обратный. */
double turn_area(const Shape &shape)
{
	double doubled = 0;

	for (size_t i = 0; i < shape.size(); i++) {
		const Point &from = shape[i];
		const Point &to = shape[(i + 1) % shape.size()];

		doubled += from.x * to.y - to.x * from.y;
	}

	return doubled / 2;
}

} // namespace

Shape box(const Size &size)
{
	return {{0, 0}, {size.width, 0}, {size.width, size.height}, {0, size.height}};
}

Shape moved(const Shape &shape, const Affine &place)
{
	Shape made;

	for (const Point &point : shape) {
		made.push_back({point.x * place.xx + point.y * place.yx + place.dx,
				point.x * place.xy + point.y * place.yy + place.dy});
	}

	return made;
}

Shape clipped(const Shape &shape, const Size &size)
{
	Shape left = shape;

	for (const Border &border :
	     {Border{-1, 0, 0}, Border{1, 0, size.width}, Border{0, -1, 0}, Border{0, 1, size.height}}) {
		left = cut(left, border);
	}

	return std::abs(turn_area(left)) < VISIBLE_AREA ? Shape() : left;
}

bool holds(const Shape &outer, const Shape &inner, double slack)
{
	const double turn = turn_area(outer) < 0 ? -1 : 1;

	if (std::abs(turn_area(outer)) < VISIBLE_AREA) {
		return false;
	}

	for (size_t i = 0; i < outer.size(); i++) {
		const Point &from = outer[i];
		const Point &to = outer[(i + 1) % outer.size()];
		const double length = std::hypot(to.x - from.x, to.y - from.y);

		// ребро нулевой длины направления не имеет: его концы держат соседние рёбра
		if (length == 0) {
			continue;
		}

		for (const Point &point : inner) {
			const double cross =
				(to.x - from.x) * (point.y - from.y) - (to.y - from.y) * (point.x - from.x);

			if (cross * turn / length < -slack) {
				return false;
			}
		}
	}

	return true;
}

} // namespace overlay::cover
