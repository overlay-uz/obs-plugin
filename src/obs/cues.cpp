/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "cues.hpp"

#include <cstdio>
#include <optional>
#include <utility>

#include <obs-module.h>
#include <plugin-support.h>
#include <util/platform.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif

#include "../core/cue_monitor.hpp"
#include "../core/cue_wav.hpp"

namespace overlay {

namespace {

const int RATE = 48000; // частота файлов `data/sounds/`
const size_t FILE_LIMIT = 1024 * 1024;
const Milliseconds IDLE_TICK = Milliseconds(10);
const char *const NAMES[] = {"dock-hub", "dock-health"};

/* read_file — байты файла по пути в UTF-8; не прочесть или больше `FILE_LIMIT` — пусто. */
std::optional<std::string> read_file(const char *path)
{
	FILE *file = os_fopen(path, "rb");

	if (file == nullptr) {
		return std::nullopt;
	}

	std::string bytes(FILE_LIMIT + 1, '\0');
	size_t size = fread(bytes.data(), 1, bytes.size(), file);

	fclose(file);

	if (size > FILE_LIMIT) {
		return std::nullopt;
	}

	bytes.resize(size);

	return bytes;
}

/* libobs_symbol — функция libobs по имени во время работы; нет такой — nullptr. */
void *libobs_symbol(const char *name)
{
#ifdef _WIN32
	HMODULE libobs = GetModuleHandleW(L"obs.dll");

	return libobs == nullptr ? nullptr : reinterpret_cast<void *>(GetProcAddress(libobs, name));
#else
	return dlsym(RTLD_DEFAULT, name);
#endif
}

/*
 * turn_monitor_on — монитор у источника сигналов: новый вызов OBS 33, если он есть, иначе старый.
 *
 * Заметки:
 * - Стрим и запись сигнал не слышат при любом вызове: у источника нет дорожек микшера, и его нет
 *   ни в одной сцене.
 */
void turn_monitor_on(obs_source_t *source)
{
	using SetEnabled = void (*)(obs_source_t *, bool);

	void *enabled = libobs_symbol("obs_source_set_monitoring_enabled");

	if (cue::pick_monitor(enabled) == cue::MonitorCall::Enabled) {
		reinterpret_cast<SetEnabled>(enabled)(source, true);

		return;
	}

	obs_source_set_monitoring_type(source, OBS_MONITORING_TYPE_MONITOR_ONLY);
}

} // namespace

void Cues::start()
{
	for (const char *name : NAMES) {
		load(name);
	}

	source = obs_source_create_private("audio_line", "overlay.uz cues", nullptr);

	if (source == nullptr) {
		obs_log(LOG_WARNING, "no source for the dock cues: they stay silent");

		return;
	}

	obs_source_set_audio_mixers(source, 0);
	turn_monitor_on(source);
	obs_source_inc_active(source);

	running = true;
	thread = std::thread(&Cues::run, this);
}

/*
 * load — файл сигнала `name` из `data/sounds/` плагина.
 *
 * Заметки:
 * - Файл другой частоты не берётся: поток ведёт часы на одной частоте для всех сигналов.
 */
void Cues::load(const char *name)
{
	std::string file = std::string("sounds/") + name + ".wav";
	char *path = obs_module_file(file.c_str());
	std::optional<std::string> bytes = path == nullptr ? std::nullopt : read_file(path);
	std::optional<cue::Sound> sound = bytes.has_value() ? cue::read_wav(*bytes) : std::nullopt;

	bfree(path);

	if (!sound.has_value() || sound->rate != RATE) {
		obs_log(LOG_WARNING, "the dock cue %s is unusable: it stays silent", name);

		return;
	}

	sounds[name] = std::make_shared<const std::vector<float>>(std::move(sound->samples));
}

void Cues::play(const std::string &name, float volume)
{
	auto found = sounds.find(name);

	if (found == sounds.end() || !running) {
		return;
	}

	{
		std::lock_guard<std::mutex> lock(mutex);

		if (mixer.idle()) {
			pace.begin(Clock::now());
			started_ns = os_gettime_ns();
		}

		mixer.start(found->second, volume);
		played++;
	}

	wake.notify_all();
}

/*
 * run — поток сигналов: спит, пока тихо; пока звучит — отдаёт куски по часам (`cue::Pace`).
 *
 * Заметки:
 * - Куски считаются под замком, а уходят в OBS без него: `play` из потока интерфейса не ждёт
 *   устройство.
 * - Исключение не выходит из потока: оно в журнал, а смесь сбрасывается.
 */
void Cues::run()
{
	std::unique_lock<std::mutex> lock(mutex);

	while (running) {
		wake.wait_for(lock, IDLE_TICK, [this] { return !running; });

		std::vector<std::pair<std::vector<float>, uint64_t>> chunks;

		try {
			while (running && !mixer.idle() && pace.due(Clock::now()) >= cue::CHUNK_FRAMES) {
				chunks.emplace_back(mixer.next(cue::CHUNK_FRAMES), started_ns + pace.offset_ns());
				pace.sent(cue::CHUNK_FRAMES);
			}

			lock.unlock();

			for (const auto &[chunk, timestamp] : chunks) {
				push(chunk, timestamp);
			}

			lock.lock();
		} catch (...) {
			obs_log(LOG_ERROR, "a dock cue failed to play");

			if (!lock.owns_lock()) {
				lock.lock();
			}

			mixer = cue::Mixer();
		}

		wake.wait(lock, [this] { return !running || !mixer.idle(); });
	}
}

void Cues::push(const std::vector<float> &chunk, uint64_t timestamp)
{
	obs_source_audio audio = {};

	audio.data[0] = reinterpret_cast<const uint8_t *>(chunk.data());
	audio.frames = static_cast<uint32_t>(chunk.size());
	audio.speakers = SPEAKERS_MONO;
	audio.format = AUDIO_FORMAT_FLOAT;
	audio.samples_per_sec = RATE;
	audio.timestamp = timestamp;

	obs_source_output_audio(source, &audio);
}

void Cues::stop()
{
	{
		std::lock_guard<std::mutex> lock(mutex);

		running = false;
	}

	wake.notify_all();

	if (thread.joinable()) {
		thread.join();
	}

	if (source != nullptr) {
		obs_source_dec_active(source);
		obs_source_release(source);
		source = nullptr;
	}

	if (played > 0) {
		obs_log(LOG_INFO, "played %lld dock cues", played);
		played = 0;
	}
}

} // namespace overlay
