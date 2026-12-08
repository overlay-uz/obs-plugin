/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "preview_fit.hpp"

namespace overlay::zones {

/*
 * Зоны площадок над картинкой дока «Вертикаль»: где TikTok, YouTube Shorts и Instagram Reels кладут
 * поверх кадра 9:16 свой интерфейс, и прямоугольники, которыми док их рисует.
 *
 * Заметки:
 * - Цифры — копия `SAFE_ZONES` панели в том же виде (пиксели шаблона 1080×1920), и тест правил
 *   репозитория сверяет их с ней: правятся они там и здесь в одном коммите.
 * - Одна площадка — заливка с рамкой, все три — только рамки трёх цветов, как в редакторе раскладок.
 */

/* Platform — площадка, чей интерфейс лежит над кадром. */
enum class Platform { TikTok, Shorts, Reels };

/* Part — чем занята зона: вкладки сверху, ник и подпись снизу, кнопки справа или край у боков. */
enum class Part { Top, Bottom, Actions, Side };

/* Box — прямоугольник как его пишет площадка: левый верх и размер. */
struct Box {
	double left = 0;
	double top = 0;
	double width = 0;
	double height = 0;
};

/* Zone — зона в долях кадра: 0 — левый или верхний край, 1 — правый или нижний. */
struct Zone {
	Part part = Part::Top;
	Box share;
};

/* Pick — что рисовать: ничего, все три площадки или одну. */
enum class Pick { Off, All, TikTok, Shorts, Reels };

/* Shape — прямоугольник в пикселях экрана и его цвет `0xAARRGGBB`. */
struct Shape {
	preview::Rect rect;
	uint32_t color = 0;
};

/* zones_of — зоны площадки, в порядке `SAFE_ZONES`. */
const std::vector<Zone> &zones_of(Platform platform);

/* read_pick — выбор из `config.json`: незнакомое слово — ничего. */
Pick read_pick(const std::string &word);

/* pick_word — слово выбора для `config.json`; ничего — пустая строка. */
std::string pick_word(Pick pick);

/* line_of — толщина рамки в пикселях экрана: точка Qt на коэффициент, не меньше пикселя. */
int line_of(double ratio);

/* ShapesInput — что рисовать, размер картинки в пикселях экрана и толщина рамки. */
struct ShapesInput {
	Pick pick = Pick::Off;
	preview::Size picture; // картинка в экране (`preview::fit`), её левый верх — начало координат
	int line = 1;
};

/* shapes — прямоугольники зон в пикселях картинки, по порядку отрисовки; ничего или пустая картинка — пусто. */
std::vector<Shape> shapes(const ShapesInput &input);

} // namespace overlay::zones
