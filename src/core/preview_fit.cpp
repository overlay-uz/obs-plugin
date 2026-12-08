/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "preview_fit.hpp"

#include <algorithm>
#include <cmath>

namespace overlay::preview {

namespace {

/* scaled — сторона в пикселях; отрицательная, нулевая или нечисловая — ноль. */
uint32_t scaled(int side, double ratio)
{
	double pixels = static_cast<double>(side) * ratio;

	if (!std::isfinite(pixels) || pixels <= 0.0) {
		return 0;
	}

	return static_cast<uint32_t>(std::lround(pixels));
}

} // namespace

Size pixel_size(const LogicalSize &logical)
{
	double ratio = logical.ratio > 0.0 ? logical.ratio : 1.0;
	Size size;

	size.width = scaled(logical.width, ratio);
	size.height = scaled(logical.height, ratio);

	return size;
}

Rect fit(Size canvas, Size area)
{
	Rect place;
	bool empty = canvas.width == 0 || canvas.height == 0 || area.width == 0 || area.height == 0;

	if (empty) {
		return place;
	}

	uint64_t wide = static_cast<uint64_t>(area.width) * canvas.height;
	uint64_t tall = static_cast<uint64_t>(area.height) * canvas.width;

	if (wide > tall) {
		place.height = static_cast<int>(area.height);
		place.width = static_cast<int>(std::lround(static_cast<double>(tall) / canvas.height));
	} else {
		place.width = static_cast<int>(area.width);
		place.height = static_cast<int>(std::lround(static_cast<double>(wide) / canvas.width));
	}

	place.x = (static_cast<int>(area.width) - place.width) / 2;
	place.y = (static_cast<int>(area.height) - place.height) / 2;

	return place;
}

int fitted_dock_width(const DockFit &dock)
{
	int picture_height = dock.panel_height - dock.above_height;
	bool empty = dock.canvas.width == 0 || dock.canvas.height == 0 || picture_height <= 0 || dock.dock_width <= 0;

	if (empty) {
		return dock.dock_width;
	}

	double picture_width = static_cast<double>(picture_height) * dock.canvas.width / dock.canvas.height;
	int frame = std::max(dock.dock_width - dock.panel_width, 0);

	return frame + static_cast<int>(std::lround(picture_width));
}

} // namespace overlay::preview
