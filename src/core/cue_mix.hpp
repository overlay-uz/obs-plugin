/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "backoff.hpp"

namespace overlay::cue {

const size_t VOICE_LIMIT = 4;               // столько сигналов звучит разом; пятый вытесняет самый старый
const size_t CHUNK_FRAMES = 480;            // кусок, который уходит в OBS: 10 мс на 48 кГц
const Milliseconds LEAD = Milliseconds(60); // на столько звук опережает устройство

/*
 * Mixer — сигналы, что звучат сейчас, сведённые в один поток моно.
 *
 * Заметки:
 * - Второй `dock-hub`, пока звучит первый, ложится поверх, а не обрывает его: так играет и движок
 *   страницы.
 * - Сумма ограничена -1..1: два сигнала на полной не дают перегруза.
 *
 * Подробно: книга overlay.uz о плагине «Сигналы дока»
 */
class Mixer {
public:
	/* start — начать сигнал `samples` с громкостью `volume`. */
	void start(std::shared_ptr<const std::vector<float>> samples, float volume);

	/* idle — ничего не звучит. */
	bool idle() const;

	/* next — следующие `frames` кадров смеси; кончившиеся сигналы уходят. */
	std::vector<float> next(size_t frames);

private:
	/* Voice — один звучащий сигнал. */
	struct Voice {
		std::shared_ptr<const std::vector<float>> samples;
		size_t at = 0;
		float volume = 1.0F;
	};

	std::vector<Voice> voices;
};

/*
 * Pace — сколько кадров отдать сейчас, чтобы звук шёл вровень с часами.
 *
 * Заметки:
 * - Монитор OBS пишет кадры в устройство сразу, и буфер его — секунда: весь сигнал разом переполнил
 *   бы его. Поэтому кадры уходят по часам, на `LEAD` впереди, кусками по `CHUNK_FRAMES`.
 * - Часы монотонные и приходят снаружи: тест ведёт их сам.
 */
class Pace {
public:
	explicit Pace(int rate);

	/* begin — звук начался после тишины в `now`. */
	void begin(Clock::time_point now);

	/* due — сколько кадров положено отдать в `now`. */
	size_t due(Clock::time_point now) const;

	/* sent — отдано `frames` кадров. */
	void sent(size_t frames);

	/* offset_ns — где от начала звука стоит следующий кадр, в нс: метка времени куска. */
	uint64_t offset_ns() const;

private:
	int rate;
	Clock::time_point start;
	uint64_t frames_sent = 0;
};

} // namespace overlay::cue
