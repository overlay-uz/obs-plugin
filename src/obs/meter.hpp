/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <atomic>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <string>
#include <thread>

#include <obs.h>

#include "../core/level.hpp"
#include "../core/overlay.hpp"

namespace overlay {

/* MeterOptions — какой вход слушать и куда раз в секунду отдавать счёт серверу. */
struct MeterOptions {
	MicTarget mic;
	std::function<void(const std::string &frame)> report;
};

/*
 * Meter — уровень микрофона странице в браузерном источнике OBS, без поездки по сети.
 *
 * Заметки:
 * - Вход ищется по uuid или каналу вывода, не по имени: имя общего входа OBS переводит. Входа нет —
 *   поток ищет его снова раз в 2 с.
 * - Звуковой поток OBS только кладёт пик (`PeakHold`); вызов obs-websocket идёт из своего потока.
 * - Странице — `overlay-mic` каждые 40 мс, серверу — `PluginMeter` раз в секунду с пиком секунды.
 *   Цель `off` отпускает вход: событий странице нет, `PluginMeter` идёт с `listening: false`.
 *
 * Подробно: книга overlay.uz о плагине «Плагин»
 */
class Meter {
public:
	/* start — начать слушать. */
	void start(MeterOptions options);

	/* stop — остановить поток и отпустить вход. */
	void stop();

	/* retarget — слушать другой вход, из любого потока. */
	void retarget(const MicTarget &target);

	/* level — уровень последнего отрезка от 0 до 1, из любого потока: его рисует `meter` родного дока. */
	float level() const;

private:
	void run();
	void attach();
	void detach();
	void detach_if_gone();
	void take_retarget();
	void send_level(float peak_db);
	void report_rate();

	static void on_levels(void *param, const float magnitude[MAX_AUDIO_CHANNELS],
			      const float peak[MAX_AUDIO_CHANNELS], const float input_peak[MAX_AUDIO_CHANNELS]);

	MeterOptions options;
	std::thread thread;
	std::mutex mutex;
	std::condition_variable wake;
	std::atomic<bool> running{false};
	bool retarget_waiting = false;
	MicTarget next_target;
	obs_volmeter_t *volmeter = nullptr;
	obs_weak_source_t *source = nullptr;
	PeakHold hold;
	std::atomic<float> shown{0.0f}; // уровень последнего отрезка; входа нет — 0
	long long sequence = 0;
	int sent = 0;
	int failed = 0;
	int last_code = -1;
	float second_peak_db = NOTHING_DB;
};

} // namespace overlay
