/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <string>
#include <vector>

#include "cover_shape.hpp"
#include "vertical.hpp"

namespace overlay::cover {

/*
 * Что из наших страниц в эфире закрыто картинкой игры целиком: правило без OBS, по фактам сцен.
 *
 * Заметки:
 * - Неизвестное не закрывает: незнакомый вид, фильтр, обрезка или смешивание на пути к картинке, элемент глубже
 *   предела — страница движется. Лишний ход стоит процессора, а застывший видимый фон стример видит в эфире.
 * - Закрывает одна картинка, а не сумма двух: щель между ними стример увидел бы.
 */

/* Names — имена входов OBS по алфавиту, без повторов. */
using Names = std::vector<std::string>;

/* Filter — фильтр источника: полный id с версией (у версий свои единицы), включён ли, рисует ли он картинку. */
struct Filter {
	std::string id;
	bool enabled = true;
	bool video = true;
	double opacity = 0; // настройка `opacity`, как её отдаёт OBS: у версии 1 — проценты, у версии 2 — доля
};

/* Traits — настройки захвата, от которых зависит, непрозрачна ли его картинка. */
struct Traits {
	bool allow_transparency = false; // `allow_transparency` захвата игры
	int method = 0;                  // `method` захвата окна
	int res_type = 0;                // `res_type` устройства захвата: 0 — как у устройства, 1 — своё
	int video_format = 0;            // `video_format` устройства захвата
};

/* Holder — держит ли элемент другие: группа рисует детей как есть, вложенная сцена режет их по своему размеру. */
enum class Holder { None, Group, Scene };

/* Item — элемент сцены, как его рисует OBS; `children` — снизу вверх. */
struct Item {
	std::string name;
	std::string kind;  // вид источника без версии
	bool ours = false; // браузерный источник на нашем хосте
	bool visible = true;
	bool fading = false; // идёт переход показа или скрытия элемента
	bool plain_blend = true;
	bool cuts_alpha = false;  // «Вычитание» или «Затемнение»: внутри набора они дырявят то, что под ними
	bool bounds_crop = false; // «обрезать по рамке»: сколько срезано, OBS не говорит
	vertical::Crop crop;
	Size size;    // источника вместе с его фильтрами; 0 — картинки нет
	Affine place; // от картинки после обрезки к холсту сцены, где стоит элемент
	std::vector<Filter> filters;
	Traits traits;
	Holder holder = Holder::None;
	bool cut_off = false; // глубже предела обхода: что внутри, неизвестно
	std::vector<Item> children;
};

/* Scene — сцена: её холст и элементы снизу вверх. */
struct Scene {
	Size canvas;
	std::vector<Item> items;
};

/*
 * Stage — всё, что сейчас рисуется: сцена в эфире и `others` — превью студийного режима и то, что стоит на других
 * холстах OBS (вертикаль, холст чужого плагина).
 */
struct Stage {
	bool transition = false; // на каком-то из холстов идёт переход
	Scene air;
	std::vector<Scene> others;
};

/*
 * covered_inputs — имена наших браузерных источников, что стоят в эфире видимыми и закрыты целиком везде, где
 * стоят: и в эфире, и на `others`.
 */
Names covered_inputs(const Stage &stage);

} // namespace overlay::cover
