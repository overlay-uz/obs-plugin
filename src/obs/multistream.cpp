/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "multistream.hpp"

#include <algorithm>

#include <obs-frontend-api.h>
#include <plugin-support.h>

#include "../core/frame.hpp"
#include "secret.hpp"

namespace overlay {

namespace {

using Running = Multistream::Running;
using multistream::Signal;

const int OUTPUT_ERROR = -4;       // OBS_OUTPUT_ERROR: ключ не открылся или выход не создан
const int OUTPUT_UNSUPPORTED = -6; // OBS_OUTPUT_UNSUPPORTED: площадка не примет кодек или холста нет

void on_start(void *param, calldata_t *)
{
	Running *running = static_cast<Running *>(param);

	running->owner->on_signal(running, Signal::Start, 0);
}

void on_stop(void *param, calldata_t *data)
{
	Running *running = static_cast<Running *>(param);

	running->owner->on_signal(running, Signal::Stop, static_cast<int>(calldata_int(data, "code")));
}

void on_reconnect(void *param, calldata_t *)
{
	Running *running = static_cast<Running *>(param);

	running->owner->on_signal(running, Signal::Reconnect, 0);
}

void on_reconnect_success(void *param, calldata_t *)
{
	Running *running = static_cast<Running *>(param);

	running->owner->on_signal(running, Signal::ReconnectSuccess, 0);
}

/* Hook — сигнал выхода и его обработчик. */
struct Hook {
	const char *signal;
	signal_callback_t callback;
};

const Hook HOOKS[] = {
	{"start", on_start},
	{"stop", on_stop},
	{"reconnect", on_reconnect},
	{"reconnect_success", on_reconnect_success},
};

/* hook — подписать или отписать сигналы выхода; без замка `Multistream`: libobs держит свой. */
void hook(Running *running, bool on)
{
	signal_handler_t *handler = obs_output_get_signal_handler(running->output.output);

	for (const Hook &entry : HOOKS) {
		if (on) {
			signal_handler_connect(handler, entry.signal, entry.callback, running);
		} else {
			signal_handler_disconnect(handler, entry.signal, entry.callback, running);
		}
	}
}

/* started_own — шла ли со своей картинки цель, что не стартовала: тогда она стартует с общей. */
bool started_own(const std::vector<std::unique_ptr<Running>> &failed)
{
	return std::any_of(failed.begin(), failed.end(), [](const std::unique_ptr<Running> &one) { return one->own; });
}

/* drop — отписать, погасить сразу и отпустить; цель уже вынута из списка. */
void drop(Running &running, bool force)
{
	hook(&running, false);

	if (force) {
		obs_output_force_stop(running.output.output);
	}

	release_output(running.output);
}

/* Ticket — что сделать с выходом в задаче потока интерфейса; `alive` ложно — плагина уже нет. */
struct Ticket {
	Multistream *owner;
	Running *running;
	std::shared_ptr<std::atomic<bool>> alive;
	void (Multistream::*work)(Running *running);
};

void ticket_task(void *param)
{
	std::unique_ptr<Ticket> ticket(static_cast<Ticket *>(param));

	if (*ticket->alive) {
		(ticket->owner->*ticket->work)(ticket->running);
	}
}

} // namespace

Multistream::Multistream(Store &given_store) : store(given_store) {}

Multistream::~Multistream()
{
	*alive = false;
}

void Multistream::start(MultistreamOptions given)
{
	options = std::move(given);
}

void Multistream::take_air(multistream::AirEvent event)
{
	air_open = multistream::air_open_after(event);

	if (multistream::stops_targets(event)) {
		stop_all(false);
	}

	if (event == multistream::AirEvent::Started && starts_allowed(options.flags())) {
		start_on_air();
	}

	tell();
}

/*
 * start_on_air — старт эфира: включённые цели стартуют заново.
 *
 * Заметки:
 * - Выход прошлого эфира, чей стоп ещё не пришёл, гасится и отпускается здесь: иначе быстрый новый старт
 *   ответил бы `already`, а поздний стоп снял бы цель на весь эфир.
 * - Выход, что ещё соединяется, остаётся (`leave_connecting`): его цель стартует, когда он остановится.
 */
void Multistream::start_on_air()
{
	leave_connecting();

	std::vector<std::unique_ptr<Running>> leftovers = take([](const Running &one) { return !one.again; });
	std::vector<local::StoredTarget> list = targets();

	for (std::unique_ptr<Running> &one : leftovers) {
		drop(*one, true);
	}

	{
		std::lock_guard<std::mutex> lock(mutex);

		codes.clear();
		picture_notes.clear();
	}

	for (const std::string &id : local::on_air_ids(list)) {
		auto stored = std::find_if(list.begin(), list.end(),
					   [&id](const local::StoredTarget &one) { return one.id == id; });

		start_stored(*stored, StartWay::OnAir);
	}
}

std::vector<local::StoredTarget> Multistream::targets()
{
	return store.config().targets;
}

/* hold_facts — от чего сейчас зависит старт цели: сервис основного эфира, привязки и флаги комнаты. */
HoldFacts Multistream::hold_facts()
{
	HoldFacts facts;

	facts.main = options.main();
	facts.links = options.links();
	facts.flags = options.flags();

	return facts;
}

/*
 * start_stored — ключ из печати на миг старта; не открылся — цель `failed`.
 *
 * Заметки:
 * - Заслон (`start_hold`: основной эфир, нет привязки, вне тарифа) решается раньше печати и выхода: площадке
 *   никто не звонит. `start_order_test.cpp` держит этот порядок.
 */
void Multistream::start_stored(const local::StoredTarget &stored, StartWay way)
{
	Hold hold = start_hold(stored, hold_facts(), way);

	if (hold != Hold::None) {
		if (hold != Hold::MainStream) {
			obs_log(LOG_INFO, "multistream target %s: %s", stored.id.c_str(), hold_word(hold));
		}

		return;
	}

	std::string key = unseal(stored.sealed_key);

	if (!stream::is_key(key)) {
		wipe(key);
		note_code(stored.id, OUTPUT_ERROR);

		return;
	}

	stream::Target target = local::target_of(stored, key);
	multistream::Result result = start_one(target);

	wipe(key);
	wipe(target.key);

	if (result == multistream::Result::Codec || result == multistream::Result::Canvas) {
		note_code(stored.id, OUTPUT_UNSUPPORTED);
	} else if (result == multistream::Result::Failed) {
		note_code_unless_known(stored.id, OUTPUT_ERROR);
	}

	obs_log(LOG_INFO, "multistream target %s: %s", stored.id.c_str(), multistream::result_word(result));
}

/*
 * start_one — одна цель: проверки плана, выход, старт; только поток интерфейса.
 *
 * Заметки:
 * - Здесь живут кодировщики улучшенного вещания и видео холстов: поток интерфейса их и меняет.
 * - Цель с тем же id, что уже остановилась, отпускается здесь же: её задача отпускания ничего не найдёт.
 */
multistream::Result Multistream::start_one(const stream::Target &target)
{
	multistream::StepFacts facts;

	{
		std::lock_guard<std::mutex> lock(mutex);
		auto known = running.find(target.id);

		facts.running = known != running.end() && multistream::is_going(known->second->state);
	}

	if (exiting || !air_open || !obs_frontend_streaming_active()) {
		return multistream::Result::Failed;
	}

	video_t *canvas_video = target.canvas == stream::Canvas::Vertical ? options.vertical_video() : nullptr;

	facts.canvas_ready = target.canvas == stream::Canvas::Main || canvas_video != nullptr;

	if (facts.running || !facts.canvas_ready) {
		return multistream::start_step(facts);
	}

	Encoders encoders = encoders_for(target, canvas_video);

	facts.codec_fits = stream::codec_fits(target.platform, encoders.codec);

	multistream::Result result = multistream::start_step(facts);

	if (encoders.video == nullptr || encoders.audio == nullptr) {
		result = multistream::Result::Failed;
	}

	if (result != multistream::Result::Started) {
		release_borrowed(encoders);
		obs_encoder_release(encoders.own);

		return result;
	}

	std::unique_ptr<Running> fresh = std::make_unique<Running>();
	std::unique_ptr<Running> stale;
	Running *started = fresh.get();

	fresh->owner = this;
	fresh->id = target.id;
	fresh->name = stream::shown_name(target);
	fresh->canvas = target.canvas;
	fresh->own = encoders.own != nullptr && target.own_picture;
	fresh->output = make_output(target, encoders);
	release_borrowed(encoders);

	if (fresh->output.output == nullptr || fresh->output.service == nullptr) {
		release_output(fresh->output);

		return multistream::Result::Failed;
	}

	fresh->delayed = obs_output_get_delay(fresh->output.output) > 0;
	hook(started, true);

	{
		std::lock_guard<std::mutex> lock(mutex);

		stale = std::move(running[target.id]);
		running[target.id] = std::move(fresh);
		codes.erase(target.id);
	}

	if (stale != nullptr) {
		drop(*stale, false);
	}

	if (obs_output_start(started->output.output)) {
		return multistream::Result::Started;
	}

	std::vector<std::unique_ptr<Running>> failed = take([started](const Running &one) { return &one == started; });

	for (std::unique_ptr<Running> &one : failed) {
		drop(*one, false);
	}

	return started_own(failed) ? start_shared(target) : multistream::Result::Failed;
}

void Multistream::stop_all(bool now)
{
	exiting = exiting || now;

	if (now) {
		std::vector<std::unique_ptr<Running>> all = take([](const Running &) { return true; });

		for (std::unique_ptr<Running> &one : all) {
			drop(*one, true);
		}

		tell();

		return;
	}

	std::vector<obs_output_t *> outputs;

	{
		std::lock_guard<std::mutex> lock(mutex);

		for (auto &entry : running) {
			entry.second->asked = true;
			entry.second->again = false;

			if (multistream::is_going(entry.second->state)) {
				outputs.push_back(obs_output_get_ref(entry.second->output.output));
			}
		}
	}

	for (obs_output_t *output : outputs) {
		obs_output_stop(output);
		obs_output_release(output);
	}
}

bool Multistream::going_on(stream::Canvas canvas)
{
	std::lock_guard<std::mutex> lock(mutex);

	return std::any_of(running.begin(), running.end(), [canvas](const auto &entry) {
		return entry.second->canvas == canvas && multistream::is_going(entry.second->state);
	});
}

void Multistream::stop_canvas(stream::Canvas canvas)
{
	std::vector<std::unique_ptr<Running>> taken =
		take([canvas](const Running &one) { return one.canvas == canvas; });

	for (std::unique_ptr<Running> &one : taken) {
		drop(*one, true);
		note_code(one->id, OUTPUT_UNSUPPORTED);
	}

	tell();
}

void Multistream::tick()
{
	bool sampled = false;
	Clock::time_point now = Clock::now();

	{
		std::lock_guard<std::mutex> lock(mutex);

		for (auto &entry : running) {
			Running &one = *entry.second;
			bool live = one.state == multistream::State::Live;
			int kbps = live ? one.meter.sample(obs_output_get_total_bytes(one.output.output), now) : -1;

			if (kbps >= 0) {
				one.kbps = kbps;
				sampled = true;
			}
		}
	}

	if (sampled) {
		tell();
	}
}

std::vector<local::Row> Multistream::rows()
{
	std::vector<local::Row> rows;
	std::vector<local::StoredTarget> list = targets();
	HoldFacts facts = hold_facts();
	std::lock_guard<std::mutex> lock(mutex);

	for (const local::StoredTarget &target : list) {
		local::Row row;
		auto known = running.find(target.id);
		auto code = codes.find(target.id);

		row.target = target;
		row.live.running = known != running.end();
		row.live.state = row.live.running ? known->second->state : multistream::State::Stopped;
		row.live.kbps = row.live.running && row.live.state == multistream::State::Live ? known->second->kbps
											       : -1;
		row.live.code = code != codes.end() ? code->second : 0;
		put_holds(target, facts, row.live);
		picture_live(target, row.live);
		rows.push_back(row);
	}

	return rows;
}

void Multistream::on_signal(Running *signalled, multistream::Signal signal, int code)
{
	bool late = false;

	{
		std::lock_guard<std::mutex> lock(mutex);
		auto known = running.find(signalled->id);

		if (known == running.end() || known->second.get() != signalled) {
			return;
		}

		signalled->state = multistream::next_state(signal, code);
		late = multistream::stops_late({signal, signalled->asked, air_open, signalled->delayed});

		if (signal == Signal::Stop && code != 0) {
			codes[signalled->id] = code;
		}
	}

	tell();

	if (late) {
		obs_queue_task(OBS_TASK_UI, ticket_task, new Ticket{this, signalled, alive, &Multistream::stop_late},
			       false);
	}

	if (signal == Signal::Stop) {
		obs_queue_task(OBS_TASK_UI, ticket_task,
			       new Ticket{this, signalled, alive, &Multistream::release_stopped}, false);
	}
}

void Multistream::release_stopped(Running *stopped)
{
	std::vector<std::unique_ptr<Running>> taken =
		take([stopped](const Running &one) { return &one == stopped && !multistream::is_going(one.state); });

	for (std::unique_ptr<Running> &one : taken) {
		drop(*one, false);
	}

	for (std::unique_ptr<Running> &one : taken) {
		if (one->again) {
			start_again(one->id);
		} else {
			restart_shared(one->own && !one->asked ? one->id : "");
		}
	}

	tell();
}

std::vector<std::unique_ptr<Running>> Multistream::take(const std::function<bool(const Running &running)> &which)
{
	std::vector<std::unique_ptr<Running>> taken;
	std::lock_guard<std::mutex> lock(mutex);

	for (auto entry = running.begin(); entry != running.end();) {
		if (entry->second != nullptr && which(*entry->second)) {
			taken.push_back(std::move(entry->second));
			entry = running.erase(entry);
		} else {
			entry++;
		}
	}

	return taken;
}

void Multistream::note_code(const std::string &id, int code)
{
	std::lock_guard<std::mutex> lock(mutex);

	codes[id] = code;
}

/* note_code_unless_known — код отказа, если стоп выхода не назвал свой: настоящий код OBS важнее. */
void Multistream::note_code_unless_known(const std::string &id, int code)
{
	std::lock_guard<std::mutex> lock(mutex);

	codes.emplace(id, code);
}

/* forget_code — цель сохранена заново или удалена: прошлый отказ к ней больше не относится. */
void Multistream::forget_code(const std::string &id)
{
	std::lock_guard<std::mutex> lock(mutex);

	codes.erase(id);
}

/* tell — состояние сменилось: секция дока и событие серверу. */
void Multistream::tell()
{
	if (options.changed) {
		options.changed();
	}
}

} // namespace overlay
