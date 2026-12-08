/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "safe_zones.hpp"

#include <cmath>

namespace overlay::zones {

namespace {

const double FRAME_WIDTH = 1080; // кадр, в пикселях которого площадки дают свои шаблоны
const double FRAME_HEIGHT = 1920;
const uint32_t FILL_ALPHA = 0x33u << 24; // 20 %: картинка под зоной видна
const uint32_t LINE_ALPHA = 0xCCu << 24; // 80 %
const uint32_t TIKTOK_TINT = 0xFCD34Du;  // янтарный: свои цвета, не цвета площадок
const uint32_t SHORTS_TINT = 0x38BDF8u;  // голубой
const uint32_t REELS_TINT = 0xE879F9u;   // фуксия

/* pixels — зона из пикселей шаблона 1080×1920. */
Zone pixels(Part part, Box box)
{
	Zone zone;

	zone.part = part;
	zone.share.left = box.left / FRAME_WIDTH;
	zone.share.top = box.top / FRAME_HEIGHT;
	zone.share.width = box.width / FRAME_WIDTH;
	zone.share.height = box.height / FRAME_HEIGHT;

	return zone;
}

const std::vector<Zone> TIKTOK = {
	pixels(Part::Top, {120, 0, 840, 160}),        // вкладки
	pixels(Part::Bottom, {120, 1440, 662, 480}),  // ник, подпись, звук
	pixels(Part::Actions, {782, 840, 178, 1080}), // кнопки
	pixels(Part::Side, {960, 0, 120, 1920}),      // край справа
	pixels(Part::Side, {0, 0, 120, 1920}),        // край слева
};

const std::vector<Zone> SHORTS = {
	pixels(Part::Top, {60, 0, 900, 240}),        // вкладки
	pixels(Part::Bottom, {60, 1540, 820, 380}),  // ник, подпись, звук
	pixels(Part::Actions, {880, 720, 80, 1200}), // кнопки
	pixels(Part::Side, {960, 0, 120, 1920}),     // край справа
	pixels(Part::Side, {0, 0, 60, 1920}),        // край слева
};

const std::vector<Zone> REELS = {
	pixels(Part::Top, {120, 0, 840, 250}),        // вкладки
	pixels(Part::Bottom, {120, 1600, 726, 320}),  // ник, подпись, звук
	pixels(Part::Actions, {846, 1132, 114, 788}), // кнопки
	pixels(Part::Side, {960, 0, 120, 1920}),      // край справа
	pixels(Part::Side, {0, 0, 120, 1920}),        // край слева
}; // замер по органическим шаблонам коротких видео, как `SAFE_ZONES`

const Platform PLATFORMS[] = {Platform::TikTok, Platform::Shorts, Platform::Reels};

uint32_t tint_of(Platform platform)
{
	if (platform == Platform::TikTok) {
		return TIKTOK_TINT;
	}

	return platform == Platform::Shorts ? SHORTS_TINT : REELS_TINT;
}

/* chosen — рисует ли выбор `pick` площадку `platform`. */
bool chosen(Pick pick, Platform platform)
{
	switch (pick) {
	case Pick::All:
		return true;
	case Pick::TikTok:
		return platform == Platform::TikTok;
	case Pick::Shorts:
		return platform == Platform::Shorts;
	case Pick::Reels:
		return platform == Platform::Reels;
	case Pick::Off:
		break;
	}

	return false;
}

/* edge — край доли кадра в пикселях картинки `side`. */
int edge(double share, uint32_t side)
{
	return static_cast<int>(std::lround(share * static_cast<double>(side)));
}

/* rect_of — зона в пикселях картинки: края округлены, так что соседние зоны сходятся без щели. */
preview::Rect rect_of(const Zone &zone, preview::Size picture)
{
	preview::Rect rect;
	int right = edge(zone.share.left + zone.share.width, picture.width);
	int bottom = edge(zone.share.top + zone.share.height, picture.height);

	rect.x = edge(zone.share.left, picture.width);
	rect.y = edge(zone.share.top, picture.height);
	rect.width = right - rect.x;
	rect.height = bottom - rect.y;

	return rect;
}

/* frame_of — рамка прямоугольника полосами толщины `line` внутрь; узкий — одна полоса во всю его площадь. */
void frame_of(const preview::Rect &rect, int line, uint32_t color, std::vector<Shape> &out)
{
	if (rect.width <= 2 * line || rect.height <= 2 * line) {
		out.push_back({rect, color});

		return;
	}

	int inner = rect.height - 2 * line;

	out.push_back({{rect.x, rect.y, rect.width, line}, color});
	out.push_back({{rect.x, rect.y + rect.height - line, rect.width, line}, color});
	out.push_back({{rect.x, rect.y + line, line, inner}, color});
	out.push_back({{rect.x + rect.width - line, rect.y + line, line, inner}, color});
}

/* platform_shapes — зоны одной площадки: с заливкой или только рамки. */
void platform_shapes(Platform platform, const ShapesInput &input, bool filled, std::vector<Shape> &out)
{
	uint32_t tint = tint_of(platform);

	for (const Zone &zone : zones_of(platform)) {
		preview::Rect rect = rect_of(zone, input.picture);

		if (rect.width <= 0 || rect.height <= 0) {
			continue;
		}

		if (filled) {
			out.push_back({rect, tint | FILL_ALPHA});
		}

		frame_of(rect, input.line, tint | LINE_ALPHA, out);
	}
}

} // namespace

const std::vector<Zone> &zones_of(Platform platform)
{
	if (platform == Platform::TikTok) {
		return TIKTOK;
	}

	return platform == Platform::Shorts ? SHORTS : REELS;
}

Pick read_pick(const std::string &word)
{
	for (Pick pick : {Pick::All, Pick::TikTok, Pick::Shorts, Pick::Reels}) {
		if (word == pick_word(pick)) {
			return pick;
		}
	}

	return Pick::Off;
}

std::string pick_word(Pick pick)
{
	switch (pick) {
	case Pick::All:
		return "all";
	case Pick::TikTok:
		return "tiktok";
	case Pick::Shorts:
		return "shorts";
	case Pick::Reels:
		return "reels";
	case Pick::Off:
		break;
	}

	return "";
}

int line_of(double ratio)
{
	bool usable = std::isfinite(ratio) && ratio > 1.0;

	return usable ? static_cast<int>(std::lround(ratio)) : 1;
}

std::vector<Shape> shapes(const ShapesInput &input)
{
	std::vector<Shape> out;
	bool empty = input.picture.width == 0 || input.picture.height == 0 || input.line <= 0;

	if (empty || input.pick == Pick::Off) {
		return out;
	}

	for (Platform platform : PLATFORMS) {
		if (chosen(input.pick, platform)) {
			platform_shapes(platform, input, input.pick != Pick::All, out);
		}
	}

	return out;
}

} // namespace overlay::zones
