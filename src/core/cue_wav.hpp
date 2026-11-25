/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <optional>
#include <string>
#include <vector>

namespace overlay::cue {

const int RATE_MIN = 8000;
const int RATE_MAX = 192000;
const int SECONDS_LIMIT = 5; // длиннее сигнал оператора не бывает: больший файл — чужой

/* Sound — сигнал в памяти: частота и сэмплы моно в -1..1. */
struct Sound {
	int rate = 0;
	std::vector<float> samples;
};

/*
 * read_wav — файл сигнала (`data/sounds/`) → звук; не наш формат — пусто.
 *
 * Заметки:
 * - Читается только то, что пишет `pnpm dock-cues`: RIFF/WAVE, PCM 16 бит, моно. Прочие чанки
 *   пропускаются (выровнены по слову), обрезанный чанк — испорченный файл, а не звук короче.
 *
 * Подробно: книга overlay.uz о плагине «Сигналы дока»
 */
std::optional<Sound> read_wav(const std::string &bytes);

} // namespace overlay::cue
