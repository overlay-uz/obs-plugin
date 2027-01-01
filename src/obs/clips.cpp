/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "clips.hpp"

#include <optional>
#include <utility>

#include <QCoreApplication>
#include <QWidget>

#include <obs-module.h>
#include <plugin-support.h>

#include "../core/clip_disk.hpp"
#include "../core/clip_mp4.hpp"
#include "../core/clip_name.hpp"
#include "../core/file_door.hpp"

namespace overlay {

namespace {

const int WATCH_MS = 200;

/* air_of — миг основного эфира среди событий интерфейса; другое — пусто. */
std::optional<clip::AirMoment> air_of(enum obs_frontend_event event)
{
	switch (event) {
	case OBS_FRONTEND_EVENT_STREAMING_STARTING:
		return clip::AirMoment::Starting;
	case OBS_FRONTEND_EVENT_STREAMING_STARTED:
		return clip::AirMoment::Started;
	case OBS_FRONTEND_EVENT_STREAMING_STOPPING:
		return clip::AirMoment::Stopping;
	case OBS_FRONTEND_EVENT_STREAMING_STOPPED:
		return clip::AirMoment::Stopped;
	default:
		return std::nullopt;
	}
}

} // namespace

clip::Moment clips_now()
{
	std::chrono::system_clock::duration wall = std::chrono::system_clock::now().time_since_epoch();

	return {Clock::now(), std::chrono::duration_cast<std::chrono::milliseconds>(wall).count()};
}

Clips::Clips(Store &given_store, std::function<void(const std::string &data)> given_sink)
	: store(given_store),
	  sink(std::move(given_sink)),
	  buffer({
		  [this](const std::string &raw) { saved(raw); },
		  [this] { watch(); },
	  }),
	  files([this] { later([this] { apply(); }); })
{
}

Clips::~Clips()
{
	*alive = false;
	delete timer;
}

void Clips::start()
{
	raws_folder = clip::path_of(module_config_path("clips"));
}

/*
 * on_frontend_event — загрузка, эфир, выход.
 *
 * Заметки:
 * - Открытый флаг прошлого запуска читает полку сразу после загрузки: закрытый сервером, пока OBS не работал, он
 *   удалит сырые, что остались.
 */
void Clips::on_frontend_event(enum obs_frontend_event event)
{
	std::optional<clip::AirMoment> air = air_of(event);

	if (event == OBS_FRONTEND_EVENT_FINISHED_LOADING && store.config().room_flags.obs_clips) {
		opened = true;
		turn(true);
	}

	if (event == OBS_FRONTEND_EVENT_EXIT) {
		leave();
	}

	if (air.has_value() && !left) {
		act(plan.take_air(*air, Clock::now()));
		tell();
	}
}

void Clips::take_flag(bool open)
{
	opened = open;
	later([this, open] { turn(open); });
}

void Clips::turn(bool open)
{
	if (left) {
		return;
	}

	act(plan.take_flag(open));

	if (open) {
		open_shelf();
	} else if (shelf.loaded() || reads.unread()) {
		empty_shelf();
	}

	tell();
}

/* act — шаг плана на деле. */
void Clips::act(clip::Step step)
{
	switch (step) {
	case clip::Step::None:
		return;
	case clip::Step::Start:
		start_buffer();
		break;
	case clip::Step::WriteTail:
		open_shelf();
		files.run([this](const std::atomic<bool> &) {
			long long free_bytes = clip::free_bytes(raws_folder);

			return [this, free_bytes] {
				write_tail(free_bytes);
			};
		});
		break;
	case clip::Step::Stop:
		buffer.stop();
		break;
	}

	watch();
}

void Clips::start_buffer()
{
	std::optional<clip::Failure> failure = buffer.start(clip::text_of(raws_folder));

	if (failure.has_value()) {
		plan.failed(*failure);
		obs_log(LOG_WARNING, "clips: the buffer did not start: %s", plan.reason());

		return;
	}

	plan.started(Clock::now());
	obs_log(LOG_INFO, "clips: the buffer holds the stream");
}

/* write_tail — эфир кончился: последние две минуты на полку; места нет — буфер гаснет без хвоста. */
void Clips::write_tail(long long free_bytes)
{
	if (!plan.tailing()) {
		return;
	}

	std::string raw = shelf.take_tail(free_bytes, clips_now());

	if (raw.empty()) {
		act(plan.writing(false));
	} else {
		order(raw);
	}
}

/* order — сырой уже на полке: записать его и помнить о нём и после падения OBS. */
void Clips::order(const std::string &raw)
{
	act(plan.writing(true));
	buffer.save(raw);
	store_index();
	watch();
	tell();
}

/*
 * saved — OBS дописал файл: его длину читает поток файлов.
 *
 * Заметки:
 * - Итога нет — OBS выходит, а файл ещё держит другая программа: сырой остаётся в индексе неготовым.
 */
void Clips::saved(const std::string &raw)
{
	if (raw.empty()) {
		return;
	}

	if (raw == shelf.writing()) {
		landed = raw;
	}

	buffer.forget(raw);

	clip::RawAsk ask = {raws_folder / clip::raw_file(raw), clip::probe, rest_between_reads};

	files.run([this, raw, ask](const std::atomic<bool> &stop) -> clip::FileThread::Done {
		std::optional<clip::FileFacts> facts = clip::look_at_saved(ask, stop);

		if (!facts.has_value()) {
			return nullptr;
		}

		return [this, raw, facts = *facts] {
			settle(raw, facts);
		};
	});
}

/* settle — запись кончилась: сырой готов, а неудачный или брошенный уходит с диска. */
void Clips::settle(const std::string &raw, const clip::FileFacts &facts)
{
	if (shelf.put_raw(raw, facts)) {
		remove({raw});
	} else {
		store_index();
	}

	obs_log(LOG_INFO, "clips: a save ended: %s, %lld ms", facts.reason.empty() ? "ready" : facts.reason.c_str(),
		facts.ms);
	act(plan.writing(!shelf.writing().empty()));
	tell();
}

void Clips::make(const clip::CutAsk &ask, const std::filesystem::path &folder, long long start_wall_ms)
{
	clip::MakeAsk wanted;

	wanted.raw = {raws_folder / clip::raw_file(ask.raw), clip::probe, rest_between_reads};
	wanted.folder = folder;
	wanted.stem = clip::file_stem(start_wall_ms, ask.name);
	wanted.window = ask.window;
	wanted.unsaved = [this](const std::string &fault) {
		warn(unsaved.halves(fault));
	};

	files.run([this, id = ask.clip, wanted](const std::atomic<bool> &stop) {
		clip::FileFacts facts = clip::make_clip(wanted, clip::cut, stop);

		return [this, id, facts] {
			shelf.put_clip(id, facts);
			obs_log(LOG_INFO, "clips: a cut ended: %s",
				facts.reason.empty() ? "ready" : facts.reason.c_str());
			store_index();
			tell();
		};
	});
	tell();
}

/*
 * watch — то, что приходит само: выход встал, погас, срок хвоста или записи вышел.
 *
 * Заметки:
 * - Зовётся после каждого шага, по сигналу `stop` и таймером, который идёт, только пока есть чего ждать.
 */
void Clips::watch()
{
	if (left) {
		return;
	}

	std::string overdue = shelf.overdue(clips_now());

	if (buffer.fell()) {
		plan.failed(clip::Failure::Stopped);
		obs_log(LOG_WARNING, "clips: the buffer stopped by itself");
		tell();
	}

	if (!overdue.empty() && overdue != landed) {
		buffer.forget(overdue);
		settle(overdue, {"write", "", 0, 0});
	}

	act(plan.tick(Clock::now()));
	buffer.tidy();

	if (!buffer.ending()) {
		act(plan.ended());
	}

	bool waiting = plan.tailing() || !shelf.writing().empty() || !buffer.idle();

	if (waiting && timer == nullptr) {
		timer = new QTimer(static_cast<QWidget *>(obs_frontend_get_main_window()));
		QObject::connect(timer, &QTimer::timeout, timer, [this] { watch(); });
	}

	if (waiting && !timer->isActive()) {
		timer->start(WATCH_MS);
	} else if (!waiting && timer != nullptr) {
		timer->stop();
	}
}

/* tell — событие серверу, не чаще `STATE_PERIOD`; просроченные сырые уходят до него. */
void Clips::tell()
{
	if (!shelf.loaded() || left) {
		return;
	}

	remove(shelf.expire(clips_now()));

	std::optional<Clock::duration> wait = pace.ask(Clock::now());

	if (!wait.has_value()) {
		return;
	}

	if (*wait == Clock::duration::zero()) {
		say();

		return;
	}

	int wait_ms = static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(*wait).count()) + 1;

	QTimer::singleShot(wait_ms, qApp, [this, living = alive] {
		if (*living && !left) {
			pace.due(Clock::now());
			say();
		}
	});
}

void Clips::say()
{
	clip::State state;

	state.buffer = plan.word();
	state.reason = plan.reason();
	shelf.fill(state, clips_now());
	sink(clip::state_data(state));
	shelf.told();
}

/* apply — итоги потока файлов в потоке интерфейса. */
void Clips::apply()
{
	for (const clip::FileThread::Done &done : files.take_done()) {
		done();
	}
}

/*
 * leave — порядок выхода: выход OBS, очередь файлов, последний индекс, поток.
 *
 * Заметки:
 * - Недописанный сырой остаётся в индексе неготовым: его судит следующий запуск.
 */
void Clips::leave()
{
	if (left) {
		return;
	}

	left = true;
	plan.take_exit();
	delete timer;
	buffer.close();

	if (files.started()) {
		files.drain();
		apply();
		store_index();
	}

	files.stop();
}

void Clips::later(std::function<void()> work)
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
