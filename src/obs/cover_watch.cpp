/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "cover_watch.hpp"

#include <QCoreApplication>
#include <QWidget>

namespace overlay {

namespace {

const int LOOK_MS = 1000; // взгляд без сигнала

const char *const SCENE_SIGNALS[] = {"item_add", "item_remove", "reorder", "refresh", "item_visible", "item_transform"};
const char *const CAPTURE_SIGNALS[] = {"hooked", "unhooked"};

void on_change(void *param, calldata_t *)
{
	static_cast<CoverWatch *>(param)->ask();
}

void on_start(void *param, calldata_t *)
{
	static_cast<CoverWatch *>(param)->stir();
}

cover::Moment moment_of(enum obs_frontend_event event)
{
	switch (event) {
	case OBS_FRONTEND_EVENT_FINISHED_LOADING:
		return cover::Moment::Loaded;
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGING:
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CLEANUP:
		return cover::Moment::Cleanup;
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGED:
		return cover::Moment::Collected;
	case OBS_FRONTEND_EVENT_EXIT:
		return cover::Moment::Exiting;
	default:
		return cover::Moment::Other;
	}
}

signal_handler_t *handler_of(obs_source_t *source)
{
	return source != nullptr ? obs_source_get_signal_handler(source) : obs_get_signal_handler();
}

} // namespace

bool CoverWatch::Ear::operator==(const Ear &other) const
{
	return source == other.source && signal == other.signal;
}

CoverWatch::CoverWatch(std::function<void(const std::string &data)> given_sink) : sink(std::move(given_sink)) {}

CoverWatch::~CoverWatch()
{
	*alive = false;
	drop();
	delete timer;
}

void CoverWatch::start(std::function<AppOrigin()> given)
{
	origin = std::move(given);
	timer = new QTimer(static_cast<QWidget *>(obs_frontend_get_main_window()));
	QObject::connect(timer, &QTimer::timeout, timer, [this] { look(); });
}

void CoverWatch::on_frontend_event(enum obs_frontend_event event)
{
	gate.take(moment_of(event));

	if (!allowed) {
		return;
	}

	if (!gate.open()) {
		drop();
		forget();

		return;
	}

	ask();
}

void CoverWatch::after_hello()
{
	later([this] { linked = true; });
}

void CoverWatch::link_ended()
{
	later([this] {
		linked = false;
		close();
	});
}

void CoverWatch::take_flag(bool given)
{
	later([this, given] {
		if (given && linked && !allowed) {
			open();
		} else if (!given && allowed) {
			close();
		}
	});
}

void CoverWatch::open()
{
	allowed = true;
	sink(cover::state_data(steady.said()));

	if (timer != nullptr) {
		timer->start(LOOK_MS);
	}

	look();
}

void CoverWatch::close()
{
	allowed = false;

	if (timer != nullptr) {
		timer->stop();
	}

	drop();
	forget();
}

/* forget — о закрытом больше не известно: сервер слышит это сразу. */
void CoverWatch::forget()
{
	bool said = !steady.said().empty();

	steady = cover::Steady();

	if (linked && said) {
		sink(cover::state_data(steady.said()));
	}
}

void CoverWatch::ask()
{
	if (asked.exchange(true)) {
		return;
	}

	std::shared_ptr<std::atomic<bool>> living = alive;

	QMetaObject::invokeMethod(
		qApp,
		[this, living] {
			if (*living) {
				asked = false;
				look();
			}
		},
		Qt::QueuedConnection);
}

void CoverWatch::stir()
{
	stirred = true;
	ask();
}

/*
 * look — факты сцен → что закрыто → серверу, если слово другое.
 *
 * Заметки:
 * - Подписки сменились — ещё один взгляд: перемена между чтением сцены и подпиской на неё прошла бы мимо.
 */
void CoverWatch::look()
{
	if (!gate.open() || !allowed) {
		return;
	}

	CoverFacts facts = cover_facts(origin());
	bool started = stirred.exchange(false);
	bool changed = listen(facts);

	facts.stage.transition = facts.stage.transition || started;

	std::optional<cover::Names> word = steady.look(cover::covered_inputs(facts.stage), Clock::now());

	release_facts(facts);

	if (word.has_value()) {
		sink(cover::state_data(*word));
	}

	if (changed) {
		ask();
	}
}

/* listen — подписки на то, что рисуется сейчас; `true` — они сменились. */
bool CoverWatch::listen(const CoverFacts &facts)
{
	std::vector<Ear> wanted = {{nullptr, "channel_change", on_start}};

	for (obs_source_t *transition : facts.transitions) {
		wanted.push_back({transition, "transition_start", on_start});
	}

	for (obs_source_t *scene : facts.scenes) {
		for (const char *signal : SCENE_SIGNALS) {
			wanted.push_back({scene, signal, on_change});
		}
	}

	for (obs_source_t *capture : facts.captures) {
		for (const char *signal : CAPTURE_SIGNALS) {
			wanted.push_back({capture, signal, on_change});
		}
	}

	if (wanted == ears) {
		return false;
	}

	drop();

	for (const Ear &ear : wanted) {
		signal_handler_connect(handler_of(ear.source), ear.signal, ear.heard, this);
		ears.push_back({obs_source_get_ref(ear.source), ear.signal, ear.heard});
	}

	return true;
}

/* drop — подписки сняты, сцены отпущены. */
void CoverWatch::drop()
{
	for (const Ear &ear : ears) {
		signal_handler_disconnect(handler_of(ear.source), ear.signal, ear.heard, this);
		obs_source_release(ear.source);
	}

	ears.clear();
}

void CoverWatch::later(std::function<void()> work)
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
