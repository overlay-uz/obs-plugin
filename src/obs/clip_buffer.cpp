/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "clip_buffer.hpp"

#include <algorithm>
#include <utility>

#include <QCoreApplication>

#include "../core/clip_disk.hpp"
#include "../core/clip_index.hpp"
#include "../core/clip_shelf.hpp"
#include "frontend_gate.hpp"

namespace overlay {

namespace {

const char *const OUTPUT_KIND = "replay_buffer";
const int BUFFER_SEC = 120;

/* Encoders — кодировщики эфира своими ссылками. */
struct Encoders {
	obs_encoder_t *video = nullptr;
	obs_encoder_t *audio = nullptr;
};

Encoders stream_encoders()
{
	Encoders encoders;
	obs_output_t *streaming = streaming_output();

	if (streaming != nullptr) {
		encoders.video = obs_encoder_get_ref(obs_output_get_video_encoder2(streaming, 0));
		encoders.audio = obs_encoder_get_ref(obs_output_get_audio_encoder(streaming, 0));
	}

	obs_output_release(streaming);

	return encoders;
}

void release(const Encoders &encoders)
{
	obs_encoder_release(encoders.video);
	obs_encoder_release(encoders.audio);
}

obs_data_t *buffer_settings(const std::string &folder)
{
	obs_data_t *settings = obs_data_create();

	obs_data_set_int(settings, "max_time_sec", BUFFER_SEC);
	obs_data_set_int(settings, "max_size_mb", clip::BUFFER_MB);
	obs_data_set_string(settings, "directory", folder.c_str());
	obs_data_set_string(settings, "extension", "mp4");
	obs_data_set_bool(settings, "allow_spaces", true);

	return settings;
}

/* HotkeyHunt — чьи горячие клавиши искать и что нашлось. */
struct HotkeyHunt {
	obs_output_t *output = nullptr;
	std::vector<obs_hotkey_id> found;
};

bool is_of_output(void *param, obs_hotkey_id id, obs_hotkey_t *hotkey)
{
	HotkeyHunt *hunt = static_cast<HotkeyHunt *>(param);

	if (obs_hotkey_get_registerer_type(hotkey) == OBS_HOTKEY_REGISTERER_OUTPUT) {
		obs_weak_output_t *weak = static_cast<obs_weak_output_t *>(obs_hotkey_get_registerer(hotkey));

		if (obs_weak_output_references_output(weak, hunt->output)) {
			hunt->found.push_back(id);
		}
	}

	return true;
}

/* drop_hotkey — OBS 32 заводит выходу строку «Сохранить повтор»: рядом с такой же строкой стримера она лишняя. */
void drop_hotkey(obs_output_t *output)
{
	HotkeyHunt hunt;

	hunt.output = output;
	obs_enum_hotkeys(is_of_output, &hunt);

	for (obs_hotkey_id id : hunt.found) {
		obs_hotkey_unregister(id);
	}
}

/* last_file — последний файл выхода; пусто — выход ещё пишет (`muxing`). Пустой текст — не писал ни разу. */
std::optional<std::string> last_file(obs_output_t *output)
{
	calldata_t data = {};
	const char *text = nullptr;
	std::optional<std::string> file;

	proc_handler_call(obs_output_get_proc_handler(output), "get_last_replay", &data);

	if (calldata_get_string(&data, "path", &text)) {
		file = text != nullptr ? text : "";
	}

	calldata_free(&data);

	return file;
}

bool muxing(obs_output_t *output)
{
	return !last_file(output).has_value();
}

} // namespace

ClipBuffer::ClipBuffer(ClipBufferEvents given) : events(std::move(given)) {}

ClipBuffer::~ClipBuffer()
{
	*alive = false;
	close();
}

std::optional<clip::Failure> ClipBuffer::start(const std::string &folder)
{
	if (obs_get_output_flags(OUTPUT_KIND) == 0) {
		return clip::Failure::Output;
	}

	Encoders encoders = stream_encoders();

	if (encoders.video == nullptr || encoders.audio == nullptr) {
		release(encoders);

		return clip::Failure::Encoder;
	}

	obs_data_t *settings = buffer_settings(folder);
	std::unique_ptr<Held> held = std::make_unique<Held>();

	held->owner = this;
	held->output = obs_output_create("replay_buffer", "overlay-uz clips", settings, nullptr);
	obs_data_release(settings);

	if (held->output == nullptr) {
		release(encoders);

		return clip::Failure::Output;
	}

	drop_hotkey(held->output);
	obs_output_set_video_encoder(held->output, encoders.video);
	obs_output_set_audio_encoder(held->output, encoders.audio, 0);
	release(encoders);
	hook(held.get(), true);

	if (!obs_output_start(held->output)) {
		let_go(*held);

		return clip::Failure::Start;
	}

	current = std::move(held);

	return std::nullopt;
}

/*
 * save — имя файла ставится настройкой `format`: выход читает её, когда берётся за запись.
 *
 * Заметки:
 * - Имя узнаётся потом по самому файлу (`on_saved`): так опоздавшая запись не примет чужой id.
 */
void ClipBuffer::save(const std::string &raw)
{
	if (current == nullptr) {
		return;
	}

	std::string stem = clip::path_of(clip::raw_file(raw)).stem().u8string();
	obs_data_t *settings = obs_output_get_settings(current->output);
	calldata_t nothing = {};

	obs_data_set_string(settings, "format", stem.c_str());
	obs_data_release(settings);

	current->raw = raw;
	proc_handler_call(obs_output_get_proc_handler(current->output), "save", &nothing);
	calldata_free(&nothing);
}

void ClipBuffer::forget(const std::string &raw)
{
	if (current != nullptr && current->raw == raw) {
		current->raw.clear();
	}

	for (std::unique_ptr<Held> &held : retired) {
		if (held->raw == raw) {
			held->raw.clear();
		}
	}
}

void ClipBuffer::stop()
{
	if (current == nullptr) {
		return;
	}

	obs_output_stop(current->output);
	retired.push_back(std::move(current));
}

bool ClipBuffer::fell()
{
	if (current == nullptr || obs_output_active(current->output)) {
		return false;
	}

	retired.push_back(std::move(current));

	return true;
}

bool ClipBuffer::ending() const
{
	return std::any_of(retired.begin(), retired.end(),
			   [](const std::unique_ptr<Held> &held) { return obs_output_active(held->output); });
}

/*
 * tidy — отпускает погашенные выходы, прежде отцепив их от кодировщиков.
 *
 * Заметки:
 * - Отцепить — значит дождаться замка кодировщика (`outputs_mutex`). Отказавший кодировщик гасит выход под ним: выход
 *   уже не активен, а OBS ещё миллисекунды освобождает пакеты буфера, и наш поток освободил бы их второй раз.
 * - Не в `let_go`: её зовёт и `close`, где выход ещё активен (OBS откажет и напишет в журнал) или пишет файл, а
 *   заголовки файла берутся у кодировщиков.
 */
void ClipBuffer::tidy()
{
	auto first = std::stable_partition(retired.begin(), retired.end(),
					   [](const std::unique_ptr<Held> &held) { return !may_go(*held); });

	std::for_each(first, retired.end(), [](const std::unique_ptr<Held> &held) {
		obs_output_set_video_encoder(held->output, nullptr);
		obs_output_set_audio_encoder(held->output, nullptr, 0);
		let_go(*held);
	});
	retired.erase(first, retired.end());
}

bool ClipBuffer::idle() const
{
	return current == nullptr && retired.empty();
}

void ClipBuffer::close()
{
	stop();

	for (std::unique_ptr<Held> &held : retired) {
		let_go(*held);
	}

	retired.clear();
}

/* on_saved — файл дописан: чей он, говорит его имя; из потока записи OBS. */
void ClipBuffer::on_saved(void *param, calldata_t *)
{
	Held *held = static_cast<Held *>(param);
	std::string file = last_file(held->output).value_or("");
	std::string raw = clip::raw_id(clip::path_of(file).filename().u8string());
	ClipBuffer *owner = held->owner;

	owner->later([owner, raw] { owner->events.saved(raw); });
}

/* on_stop — выход погас; из любого потока OBS. */
void ClipBuffer::on_stop(void *param, calldata_t *)
{
	ClipBuffer *owner = static_cast<Held *>(param)->owner;

	owner->later([owner] { owner->events.stopped(); });
}

void ClipBuffer::hook(Held *held, bool on)
{
	signal_handler_t *handler = obs_output_get_signal_handler(held->output);
	auto turn = on ? signal_handler_connect : signal_handler_disconnect;

	turn(handler, "saved", on_saved, held);
	turn(handler, "stop", on_stop, held);
}

void ClipBuffer::let_go(Held &held)
{
	hook(&held, false);
	obs_output_release(held.output);
}

/* may_go — погас, записи не ждут и она не идёт: `obs_output_release` вернётся сразу. */
bool ClipBuffer::may_go(const Held &held)
{
	return held.raw.empty() && !obs_output_active(held.output) && !muxing(held.output);
}

void ClipBuffer::later(std::function<void()> work)
{
	std::shared_ptr<std::atomic<bool>> living = alive;

	QMetaObject::invokeMethod(
		qApp,
		[living, work] {
			if (*living) {
				work();
			}
		},
		Qt::QueuedConnection);
}

} // namespace overlay
