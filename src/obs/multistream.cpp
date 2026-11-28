/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "multistream.hpp"

#include <algorithm>

#include <obs-frontend-api.h>

#include "../core/frame.hpp"
#include "ui_call.hpp"

namespace overlay {

namespace {

using Running = Multistream::Running;
using multistream::Signal;

const std::chrono::milliseconds UI_WAIT = std::chrono::seconds(5);

Answer done(const std::string &data)
{
	Answer answer;

	answer.ready = true;
	answer.code = SUCCESS_CODE;
	answer.data = data;

	return answer;
}

Answer failure(int code, const char *comment)
{
	Answer answer;

	answer.ready = true;
	answer.code = code;
	answer.comment = comment;

	return answer;
}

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

/* drop — отписать, погасить сразу и отпустить; цель уже вынута из списка. */
void drop(Running &running, bool force)
{
	hook(&running, false);

	if (force) {
		obs_output_force_stop(running.output.output);
	}

	release_output(running.output);
}

/* Ticket — какой выход отпустить в задаче потока интерфейса; `alive` ложно — плагина уже нет. */
struct Ticket {
	Multistream *owner;
	Running *running;
	std::shared_ptr<std::atomic<bool>> alive;
};

void release_task(void *param)
{
	std::unique_ptr<Ticket> ticket(static_cast<Ticket *>(param));

	if (*ticket->alive) {
		ticket->owner->release_stopped(ticket->running);
	}
}

} // namespace

Multistream::Multistream(Store &store) : keys(store) {}

Multistream::~Multistream()
{
	*alive = false;
}

void Multistream::start(MultistreamOptions given)
{
	options = std::move(given);
}

stream::StreamHandlers Multistream::handlers()
{
	stream::StreamHandlers given;

	given.confirm = [this](const stream::Target &target) {
		return confirm(target);
	};
	given.start = [this](const std::vector<stream::Target> &targets) {
		return start_targets(targets);
	};
	given.stop = [this](const stream::Stop &request) {
		return stop(request);
	};
	given.forget = [this](const stream::Target &target) {
		return forget(target);
	};

	return given;
}

Answer Multistream::start_targets(const std::vector<stream::Target> &targets)
{
	return ui_call([this, targets] { return start_here(targets); }, UI_WAIT);
}

/*
 * start_here — старт целей в потоке интерфейса.
 *
 * Заметки:
 * - Здесь живут кодировщики улучшенного вещания и видео холстов: поток интерфейса их и меняет, так что
 *   на время старта они не исчезнут.
 */
Answer Multistream::start_here(const std::vector<stream::Target> &targets)
{
	if (exiting || !air_open || !obs_frontend_streaming_active()) {
		return failure(stream::STREAM_NOT_RUNNING, "the main stream is not running");
	}

	std::vector<multistream::Answered> answers;

	for (const stream::Target &target : targets) {
		multistream::Answered answered;

		answered.id = target.id;
		answered.result = start_one(target);
		answers.push_back(answered);
	}

	tell_also();

	return done(multistream::start_answer(answers));
}

/*
 * start_one — одна цель: проверки плана, выход, старт.
 *
 * Заметки:
 * - Цель с тем же id, что уже остановилась, отпускается здесь же: её задача отпускания потом ничего не
 *   найдёт.
 */
multistream::Result Multistream::start_one(const stream::Target &target)
{
	multistream::StepFacts facts;

	{
		std::lock_guard<std::mutex> lock(mutex);
		auto known = running.find(target.id);

		facts.running = known != running.end() && multistream::is_going(known->second->state);
	}

	facts.confirmed = keys.allowed(keys.fingerprint(stream::print_of(target)));

	video_t *canvas_video = target.canvas == stream::Canvas::Vertical ? options.vertical_video() : nullptr;

	facts.canvas_ready = target.canvas == stream::Canvas::Main || canvas_video != nullptr;

	if (facts.running || !facts.confirmed || !facts.canvas_ready) {
		return multistream::start_step(facts);
	}

	Encoders encoders = pick_encoders(target.canvas, canvas_video);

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
	fresh->output = make_output(target, encoders);
	release_borrowed(encoders);

	if (fresh->output.output == nullptr || fresh->output.service == nullptr) {
		release_output(fresh->output);

		return multistream::Result::Failed;
	}

	hook(started, true);

	{
		std::lock_guard<std::mutex> lock(mutex);

		stale = std::move(running[target.id]);
		running[target.id] = std::move(fresh);
	}

	if (stale != nullptr) {
		drop(*stale, false);
	}

	tell(*started, false, 0);

	if (obs_output_start(started->output.output)) {
		return multistream::Result::Started;
	}

	std::vector<std::unique_ptr<Running>> failed = take([started](const Running &one) { return &one == started; });

	for (std::unique_ptr<Running> &one : failed) {
		drop(*one, false);
	}

	return multistream::Result::Failed;
}

Answer Multistream::stop(const stream::Stop &request)
{
	std::vector<std::string> stopped;
	std::vector<obs_output_t *> outputs;

	{
		std::lock_guard<std::mutex> lock(mutex);

		for (auto &entry : running) {
			bool named = request.all || std::find(request.ids.begin(), request.ids.end(), entry.first) !=
							    request.ids.end();

			if (named && multistream::is_going(entry.second->state)) {
				stopped.push_back(entry.first);
				outputs.push_back(obs_output_get_ref(entry.second->output.output));
			}
		}
	}

	for (obs_output_t *output : outputs) {
		obs_output_stop(output);
		obs_output_release(output);
	}

	return done(multistream::stop_answer(stopped));
}

void Multistream::take_air(multistream::AirEvent event)
{
	air_open = multistream::air_open_after(event);

	if (multistream::stops_targets(event)) {
		stop_all(false);
	}
}

void Multistream::forget_all()
{
	keys.forget_all();
	stop_all(false);
}

void Multistream::stop_all(bool now)
{
	if (!now) {
		stream::Stop every;

		stop(every);

		return;
	}

	exiting = true;

	std::vector<std::unique_ptr<Running>> all = take([](const Running &) { return true; });

	for (std::unique_ptr<Running> &one : all) {
		drop(*one, true);
	}

	tell_also();
}

void Multistream::stop_canvas(stream::Canvas canvas)
{
	std::vector<std::unique_ptr<Running>> taken =
		take([canvas](const Running &one) { return one.canvas == canvas; });

	for (std::unique_ptr<Running> &one : taken) {
		drop(*one, true);
		one->state = multistream::State::Stopped;
		tell(*one, false, 0);
	}

	tell_also();
}

void Multistream::tick()
{
	std::vector<multistream::Entry> entries;
	Clock::time_point now = Clock::now();

	{
		std::lock_guard<std::mutex> lock(mutex);

		for (auto &entry : running) {
			Running &one = *entry.second;

			if (one.state != multistream::State::Live) {
				continue;
			}

			multistream::Entry row;

			row.id = one.id;
			row.state = one.state;
			row.kbps = one.meter.sample(obs_output_get_total_bytes(one.output.output), now);

			if (row.kbps >= 0) {
				entries.push_back(row);
			}
		}
	}

	if (!entries.empty()) {
		options.event(stream::STATE_EVENT, multistream::state_data(entries));
	}
}

void Multistream::tell_state()
{
	std::vector<multistream::Entry> entries;

	{
		std::lock_guard<std::mutex> lock(mutex);

		for (auto &entry : running) {
			multistream::Entry row;

			row.id = entry.first;
			row.state = entry.second->state;
			entries.push_back(row);
		}
	}

	if (!entries.empty()) {
		options.event(stream::STATE_EVENT, multistream::state_data(entries));
	}
}

void Multistream::on_signal(Running *signalled, multistream::Signal signal, int code)
{
	multistream::Entry row;

	{
		std::lock_guard<std::mutex> lock(mutex);
		auto known = running.find(signalled->id);

		if (known == running.end() || known->second.get() != signalled) {
			return;
		}

		signalled->state = multistream::next_state(signal, code);
		row.id = signalled->id;
		row.state = signalled->state;
		row.has_code = signal == Signal::Stop;
		row.code = code;
	}

	options.event(stream::STATE_EVENT, multistream::state_data({row}));
	tell_also();

	if (signal == Signal::Stop) {
		obs_queue_task(OBS_TASK_UI, release_task, new Ticket{this, signalled, alive}, false);
	}
}

void Multistream::release_stopped(Running *stopped)
{
	std::vector<std::unique_ptr<Running>> taken =
		take([stopped](const Running &one) { return &one == stopped && !multistream::is_going(one.state); });

	for (std::unique_ptr<Running> &one : taken) {
		drop(*one, false);
	}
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

void Multistream::tell(const Running &one, bool has_code, int code)
{
	multistream::Entry row;

	row.id = one.id;
	row.state = one.state;
	row.has_code = has_code;
	row.code = code;

	options.event(stream::STATE_EVENT, multistream::state_data({row}));
}

void Multistream::tell_also()
{
	std::vector<std::string> names;

	{
		std::lock_guard<std::mutex> lock(mutex);

		for (auto &entry : running) {
			if (multistream::is_going(entry.second->state)) {
				names.push_back(entry.second->name);
			}
		}
	}

	options.also(multistream::also_line(names));
}

} // namespace overlay
