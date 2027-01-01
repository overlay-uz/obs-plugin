/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <vector>

#include <obs.h>

#include "../core/cover.hpp"
#include "../core/url.hpp"

namespace overlay {

/* CoverFacts — всё, что сейчас рисуется, и источники со ссылками, чьи сигналы это меняют. */
struct CoverFacts {
	cover::Stage stage;
	std::vector<obs_source_t *> scenes;      // сцены и группы, что рисуются
	std::vector<obs_source_t *> captures;    // захваты игры и окна: они говорят, что игра нашлась или пропала
	std::vector<obs_source_t *> transitions; // переходы в каналах холстов
};

/*
 * cover_facts — факты для `cover::covered_inputs`: канал 0 основного холста, превью студийного режима и канал 0
 * каждого общего холста OBS.
 *
 * Заметки:
 * - Только из потока интерфейса и только за открытыми воротами: превью отдаёт фронтенд.
 * - Частный холст YouTube в списке общих не стоит: он — двойник программы с той же игрой.
 */
CoverFacts cover_facts(const AppOrigin &origin);

/* release_facts — отпустить ссылки. */
void release_facts(CoverFacts &facts);

} // namespace overlay
