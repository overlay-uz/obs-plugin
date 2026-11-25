/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "meter.hpp"

#include <algorithm>
#include <cmath>

#include <plugin-support.h>

#include "../core/backoff.hpp"
#include "../core/frame.hpp"
#include "websocket.hpp"

namespace overlay {

namespace {

const Clock::duration ATTACH_PERIOD = std::chrono::seconds(2); // как часто искать пропавший вход
const Clock::duration REPORT_PERIOD = std::chrono::seconds(1);
const char *const PAGE_EVENT = "overlay-mic";

} // namespace

void Meter::start(MeterOptions given)
{
	options = std::move(given);
	volmeter = obs_volmeter_create(OBS_FADER_LOG);

	obs_volmeter_add_callback(volmeter, on_levels, this);

	running = true;
	thread = std::thread(&Meter::run, this);
}

void Meter::retarget(const MicTarget &target)
{
	std::lock_guard<std::mutex> lock(mutex);

	next_target = target;
	retarget_waiting = true;
}

float Meter::level() const
{
	return shown.load();
}

void Meter::stop()
{
	{
		std::lock_guard<std::mutex> lock(mutex);

		running = false;
	}

	wake.notify_all();

	if (thread.joinable()) {
		thread.join();
	}

	if (volmeter != nullptr) {
		obs_volmeter_remove_callback(volmeter, on_levels, this);
		obs_volmeter_destroy(volmeter);
		volmeter = nullptr;
	}

	obs_weak_source_release(source);
	source = nullptr;
}

/*
 * run — поток уровня: такт раз в 40 мс по монотонным часам.
 *
 * Заметки:
 * - Такты считаются от расписания, а не от конца прошлого: работа такта не растягивает
 *   период. После долгой остановки расписание догоняет часы, а не отрабатывает пропущенное.
 * - Исключение не выходит из потока: оно в журнал, такт пропускается.
 */
void Meter::run()
{
	Clock::time_point tick = Clock::now();
	Clock::time_point next_attach = tick;
	Clock::time_point next_report = tick + REPORT_PERIOD;

	while (running) {
		tick = std::max(tick + LEVEL_PERIOD, Clock::now() - std::chrono::seconds(1));

		{
			std::unique_lock<std::mutex> lock(mutex);

			wake.wait_until(lock, tick, [this] { return !running; });
		}

		if (!running || exiting()) {
			continue;
		}

		try {
			Clock::time_point now = Clock::now();

			take_retarget();
			detach_if_gone();

			MicTick state;

			state.off = options.mic.off;
			state.attached = source != nullptr;
			state.attach_due = now >= next_attach;

			MicStep step = mic_step(state);

			if (step == MicStep::Detach) {
				detach();
			}

			if (step == MicStep::Attach) {
				attach();
				next_attach = source == nullptr ? now + ATTACH_PERIOD : now;
			}

			if (source != nullptr) {
				send_level(hold.take());
			} else {
				shown = 0.0f;
			}

			if (now >= next_report) {
				report_rate();
				next_report = now + REPORT_PERIOD;
			}
		} catch (...) {
			obs_log(LOG_ERROR, "mic level tick failed");
		}
	}
}

void Meter::attach()
{
	const MicTarget &target = options.mic;
	obs_source_t *found = target.uuid.empty() ? obs_get_output_source(static_cast<uint32_t>(target.channel))
						  : obs_get_source_by_uuid(target.uuid.c_str());

	if (found == nullptr) {
		return;
	}

	obs_volmeter_attach_source(volmeter, found);
	source = obs_source_get_weak_source(found);

	obs_log(LOG_INFO, "listening to the mic input");
	obs_source_release(found);
}

void Meter::detach_if_gone()
{
	if (source == nullptr) {
		return;
	}

	obs_source_t *strong = obs_weak_source_get_source(source);
	bool gone = strong == nullptr || obs_source_removed(strong);

	obs_source_release(strong);

	if (!gone) {
		return;
	}

	detach();

	obs_log(LOG_INFO, "the mic input is gone, looking for it again");
}

void Meter::detach()
{
	obs_volmeter_detach_source(volmeter);
	obs_weak_source_release(source);
	source = nullptr;
}

/* take_retarget — новый вход из `retarget`: старый отпускается, новый ищется на этом же такте; `off` — никакой. */
void Meter::take_retarget()
{
	std::lock_guard<std::mutex> lock(mutex);

	if (!retarget_waiting) {
		return;
	}

	retarget_waiting = false;
	options.mic = next_target;

	if (source != nullptr) {
		detach();
	}
}

void Meter::send_level(float peak_db)
{
	second_peak_db = std::max(second_peak_db, peak_db);

	float shown_db = std::isfinite(peak_db) ? std::max(peak_db, QUIETEST_DB) : QUIETEST_DB;
	obs_data_t *data = obs_data_create();

	sequence++;
	shown = level_of(peak_db);

	obs_data_set_double(data, "level", static_cast<double>(shown.load()));
	obs_data_set_double(data, "db", static_cast<double>(shown_db));
	obs_data_set_int(data, "seq", sequence);

	int code = emit_to_pages(PAGE_EVENT, data);

	obs_data_release(data);

	if (code == SUCCESS_CODE) {
		sent++;
	} else {
		failed++;
	}

	if (code != last_code) {
		obs_log(code == SUCCESS_CODE ? LOG_INFO : LOG_WARNING, "mic level to the pages: obs-websocket code %d",
			code);
		last_code = code;
	}
}

void Meter::report_rate()
{
	MeterCounts counts;

	counts.sent = sent;
	counts.failed = failed;
	counts.code = last_code;
	counts.listening = source != nullptr;
	counts.peak_db = second_peak_db;

	sent = 0;
	failed = 0;
	second_peak_db = NOTHING_DB;

	if (options.report) {
		options.report(event_frame("PluginMeter", meter_data(counts)));
	}
}

/*
 * on_levels — такт измерителя из звукового потока OBS: громкий пик по каналам входа — в `hold`.
 *
 * Заметки:
 * - Уровни — в дБ после громкости и выключения звука входа: выключенный микрофон — тишина.
 */
void Meter::on_levels(void *param, const float[MAX_AUDIO_CHANNELS], const float peak[MAX_AUDIO_CHANNELS],
		      const float[MAX_AUDIO_CHANNELS])
{
	Meter *meter = static_cast<Meter *>(param);
	int channels = std::min(obs_volmeter_get_nr_channels(meter->volmeter), MAX_AUDIO_CHANNELS);
	float loudest = -INFINITY;

	for (int i = 0; i < channels; i++) {
		loudest = std::max(loudest, peak[i]);
	}

	meter->hold.hear(loudest);
}

} // namespace overlay
