/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <atomic>
#include <functional>
#include <string>
#include <thread>

#include <obs.h>

#include "../core/level.hpp"
#include "../core/overlay.hpp"

namespace overlay {

/* MeterOptions — куда раз в секунду отдавать счёт серверу. */
struct MeterOptions {
	std::function<void(const std::string &frame)> report;
};

/*
 * Meter — уровень микрофона странице в браузерном источнике OBS, без поездки по сети.
 *
 * Заметки:
 * - Вход ищется по uuid или каналу вывода, не по имени: имя общего входа OBS переводит. Входа нет —
 *   поток ищет его снова раз в 2 с. Цель `off` отпускает вход и усыпляет поток до следующей цели.
 * - Звуковой поток OBS только кладёт пик (`PeakHold`); вызов obs-websocket идёт из своего потока.
 * - Странице — `overlay-mic` каждые 40 мс, а в тишине раз в секунду (`PagePace`); серверу — `PluginMeter`
 *   раз в секунду с пиком секунды.
 *   На `off` событий странице нет, а `PluginMeter` уходит один раз с `listening: false`.
 */
class Meter {
public:
	/* start — поток измерителя; вход он ищет, только когда сервер назовёт цель. */
	void start(MeterOptions options);

	/* stop — остановить поток и отпустить вход. */
	void stop();

	/* retarget — слушать другой вход, из любого потока. */
	void retarget(const MicTarget &target);

	/* level — уровень последнего отрезка от 0 до 1, из любого потока: его рисует `meter` родного дока. */
	float level() const;

private:
	void run();
	void tick(Clock::time_point now);
	void attach();
	void detach();
	void detach_if_gone();
	void take_retarget(Clock::time_point now);
	void take_level(float peak_db, Clock::time_point now);
	void send_level(float peak_db);
	void report_rate();

	static void on_levels(void *param, const float magnitude[MAX_AUDIO_CHANNELS],
			      const float peak[MAX_AUDIO_CHANNELS], const float input_peak[MAX_AUDIO_CHANNELS]);

	MeterOptions options;
	MicAim aim;
	MicTarget mic;
	MeterRest rest;
	std::thread thread;
	obs_volmeter_t *volmeter = nullptr;
	obs_weak_source_t *source = nullptr;
	PeakHold hold;
	PagePace pace;
	std::atomic<float> shown{0.0f}; // уровень последнего отрезка; входа нет — 0
	long long sequence = 0;
	int sent = 0;
	int failed = 0;
	int last_code = -1;
	float second_peak_db = NOTHING_DB;
};

} // namespace overlay
