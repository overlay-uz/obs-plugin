/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <atomic>
#include <condition_variable>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <obs.h>

#include "../core/cue_mix.hpp"

namespace overlay {

/*
 * Cues — сигналы родного дока (`dock-hub`, `dock-health`) в устройстве мониторинга OBS, мимо эфира.
 *
 * Заметки:
 * - Играет свой скрытый источник `audio_line` (тип самого libobs) с мониторингом «только монитор»:
 *   libobs не кладёт его звук в буфер микса, а в сценах и каналах вывода его нет, так что ни стрим,
 *   ни запись его не слышат. Микшер, список источников и коллекция сцен скрытого источника не видят.
 * - Монитор OBS играет только активный источник: источник держится активным, пока плагин загружен.
 * - Файлы — `data/sounds/` плагина; нет или кривой файл — этот сигнал молчит, строка в журнале.
 *
 * Подробно: книга overlay.uz о плагине «Сигналы дока»
 */
class Cues {
public:
	/* start — прочитать файлы, завести источник и поток. */
	void start();

	/* play — сыграть сигнал `name` с громкостью `volume`, из любого потока. */
	void play(const std::string &name, float volume);

	/* stop — остановить поток и отпустить источник. */
	void stop();

private:
	void load(const char *name);
	void run();
	void push(const std::vector<float> &chunk, uint64_t timestamp);

	std::map<std::string, std::shared_ptr<const std::vector<float>>> sounds;
	cue::Mixer mixer;
	cue::Pace pace{48000};
	int rate = 48000;
	obs_source_t *source = nullptr;
	std::thread thread;
	std::mutex mutex;
	std::condition_variable wake;
	std::atomic<bool> running{false};
	uint64_t started_ns = 0;
	long long played = 0;
};

} // namespace overlay
