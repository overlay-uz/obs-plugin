/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <string>
#include <vector>

#include "vertical.hpp"

namespace overlay::vertical {

/*
 * Что из входов стримера уже идёт в основной эфир: обход сцены программы без OBS, по дереву фактов.
 *
 * Заметки:
 * - Вход показан, только если видим его элемент и каждый элемент на пути к нему: группа, вложенная
 *   сцена. Спрятанное в эфире не попадёт и в вертикаль.
 * - Вертикаль не показывает больше, чем основной эфир: обрезка каждой стороны — большая из эфирной и
 *   раскладки, а вход под группой или вложенной сценой, что режут картинку, не показан вовсе: обрезку
 *   родителя в пиксели входа не перевести.
 * - Обход ограничен глубиной 8 и не входит в сцену, что уже стоит на пути: петля сцен OBS его не
 *   повесит.
 */

const size_t WALK_DEPTH = 8; // уровней вложенных сцен и групп под сценой программы

/*
 * FactItem — элемент сцены: чей источник, видим ли, его обрезка, режет ли он картинку (обрезка, обрезка
 * по рамке) и, у сцены или группы, её элементы.
 */
struct FactItem {
	std::string source_uuid;
	bool visible = true;
	Crop crop;
	bool cuts = false;
	std::vector<FactItem> children;
};

/* Exposure — показан ли вход в эфире и с какой обрезкой; `parent_cut` — виден только под режущим родителем. */
struct Exposure {
	bool shown = false;
	Crop crop;
	bool parent_cut = false;
};

/* ProgramTree — сцена программы: её uuid и элементы. */
struct ProgramTree {
	std::string scene_uuid;
	std::vector<FactItem> items;
};

/*
 * exposure_of — вход `uuid` в сцене программы: показан ли и с какой обрезкой.
 *
 * Заметки:
 * - Вход стоит в эфире в нескольких местах — обрезка каждой стороны берётся наибольшая: так вертикаль
 *   не откроет ничего, чего не показывает хоть одно из них.
 */
Exposure exposure_of(const ProgramTree &program, const std::string &uuid);

/* shown_crop — обрезка вертикали: по каждой стороне большая из обрезки эфира и обрезки раскладки. */
Crop shown_crop(const Crop &on_air, const Crop &requested);

} // namespace overlay::vertical
