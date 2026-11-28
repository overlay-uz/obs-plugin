/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <functional>
#include <vector>

#include <obs.h>

#include "../core/feed_walk.hpp"

namespace overlay {

/* ProgramFacts — дерево фактов сцены программы и её сцены и группы со ссылками: их сигналы слушают. */
struct ProgramFacts {
	vertical::ProgramTree tree;
	std::vector<obs_source_t *> scenes;
};

/*
 * program_facts — сцена программы основного холста как дерево фактов для `vertical::exposure_of`.
 *
 * Заметки:
 * - Только из потока интерфейса. Строится не глубже `WALK_DEPTH` и без входа в сцену, что уже на пути:
 *   петля вложенных сцен OBS не повесит и здесь.
 * - Ссылки `scenes` отпускает `release_facts`.
 */
ProgramFacts program_facts();

/* release_facts — отпустить ссылки на сцены. */
void release_facts(ProgramFacts &facts);

/*
 * ProgramWatch — сигналы `item_add`, `item_remove` и `item_visible` сцены программы и вложенных в неё:
 * на каждый — `changed` из любого потока.
 *
 * Заметки:
 * - `watch` сначала снимает прежние подписки; ссылки на сцены держатся, пока подписка жива.
 */
class ProgramWatch {
public:
	~ProgramWatch();

	/* watch — слушать эти сцены; `changed` зовётся из потока libobs. */
	void watch(const std::vector<obs_source_t *> &scenes, std::function<void()> changed);

	/* unwatch — снять все подписки и отпустить сцены. */
	void unwatch();

	/* on_changed — сигнал сцены. */
	void on_changed();

private:
	std::vector<obs_source_t *> watched;
	std::function<void()> changed;
};

} // namespace overlay
