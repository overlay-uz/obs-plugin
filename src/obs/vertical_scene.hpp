/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <vector>

#include <obs.h>

#include "../core/feed_walk.hpp"
#include "../core/setup.hpp"
#include "../core/vertical.hpp"

namespace overlay {

/* ScenePlan — наши два источника вертикали: что стоит под их именами и что с каждым делать. */
struct ScenePlan {
	std::vector<setup::Source> wanted;
	std::vector<obs_source_t *> existing;
	std::vector<setup::Step> steps;
	bool parent_cut = false; // 604 оттого, что родитель входа режет картинку: слова отказа говорят это
};

/*
 * plan_scene — проверка до первой правки: под нашим именем не чужой источник (иначе 601), каждый вход
 * из `feeds` есть, он вход основного холста (иначе 600) и показан в эфире — видим он и всё на пути к
 * нему в сцене программы (иначе 604). Ответ 0 — можно ставить.
 *
 * Заметки:
 * - Ссылки `existing` отпускает `release_plan`, что бы ни вышло.
 */
int plan_scene(const vertical::Setup &setup, const AppOrigin &origin, ScenePlan &plan);

/* release_plan — отпустить ссылки плана. */
void release_plan(ScenePlan &plan);

/*
 * build_scene — сцена вертикали в холсте: «Фон» внизу, игра, камера, «Оверлей» вверху; элементы
 * других входов из сцены убираются, сами входы остаются. Ответ — сцена со ссылкой или пусто.
 *
 * Заметки:
 * - Наши браузеры без дорожек микшера: звук эфира один, из основного холста, и алерт не звучит дважды.
 * - Входы стримера — элементы его входов по uuid, новых входов плагин не создаёт.
 */
obs_scene_t *build_scene(obs_canvas_t *canvas, const vertical::Setup &setup, const ScenePlan &plan);

/*
 * show_feeds — входы вертикали по тому, что показывает эфир: видим вход в эфире — видим и здесь, с
 * обрезкой не меньше эфирной; спрятан — прячется и здесь, не уходя из сцены.
 *
 * Заметки:
 * - Элемент прячется, а не убирается: «Игра → Перерыв → Игра» возвращает его без новой настройки.
 */
void show_feeds(obs_scene_t *scene, const std::vector<vertical::Feed> &feeds, const vertical::ProgramTree &program);

/*
 * feeds_in — входы, что уже стоят в сцене вертикали, с их нынешней обрезкой: после перезапуска OBS
 * плагин не знает настройки сервера, но прятать по эфиру их должен сразу.
 */
std::vector<vertical::Feed> feeds_in(obs_scene_t *scene);

/*
 * quiet_ours — уже стоящие наши браузеры вертикали: без дорожек и спрятаны из микшера; на каждой загрузке
 * коллекции. Чужой источник под нашим именем не трогается.
 */
void quiet_ours(const AppOrigin &origin);

/* our_scene — сцена с нашим именем в холсте, со ссылкой; нет — пусто. */
obs_scene_t *our_scene(obs_canvas_t *canvas);

} // namespace overlay
