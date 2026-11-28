/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "streams.hpp"

#include <chrono>
#include <optional>

#include <QCoreApplication>
#include <QTimer>
#include <QWidget>

#include <obs-module.h>

#include "../core/frame.hpp"
#include "targets_window.hpp"
#include "ui_call.hpp"

namespace overlay {

namespace {

/* air_of — событие основного эфира среди событий интерфейса; другое — пусто. */
std::optional<multistream::AirEvent> air_of(enum obs_frontend_event event)
{
	switch (event) {
	case OBS_FRONTEND_EVENT_STREAMING_STARTED:
		return multistream::AirEvent::Started;
	case OBS_FRONTEND_EVENT_STREAMING_STOPPING:
		return multistream::AirEvent::Stopping;
	case OBS_FRONTEND_EVENT_STREAMING_STOPPED:
		return multistream::AirEvent::Stopped;
	default:
		return std::nullopt;
	}
}

void on_tools_menu(void *param)
{
	static_cast<Streams *>(param)->open_window();
}

} // namespace

Streams::Streams(Store &given_store) : multistream(given_store), store(given_store) {}

void Streams::start(StreamsOptions options)
{
	MultistreamOptions multistream_options;
	std::function<void(const char *type, const char *data)> event = options.event;
	QPointer<DockPanel> dock = options.dock;

	send = options.event;
	this->dock = options.dock;
	multistream_options.allowed = [this] {
		return starts_allowed(flags_now());
	};
	multistream_options.changed = [this] {
		tell_state();
	};
	multistream_options.also = [dock](const std::string &line) {
		if (dock != nullptr) {
			dock->post([dock, line] {
				if (dock != nullptr) {
					dock->show_also(line);
				}
			});
		}
	};
	multistream_options.vertical_video = [this] {
		return vertical.video();
	};

	VerticalOptions vertical_options;

	vertical_options.event = [event](const char *type, const std::string &data) {
		event(type, data.c_str());
	};
	vertical_options.origin = options.origin;
	vertical_options.lost = [this] {
		multistream.stop_canvas(stream::Canvas::Vertical);
	};

	multistream.start(std::move(multistream_options));
	vertical.start(std::move(vertical_options));

	QTimer *timer = new QTimer(static_cast<QWidget *>(obs_frontend_get_main_window()));

	QObject::connect(timer, &QTimer::timeout, timer, [this] { multistream.tick(); });
	std::chrono::milliseconds period =
		std::chrono::duration_cast<std::chrono::milliseconds>(multistream::KBPS_PERIOD);

	timer->start(static_cast<int>(period.count()));
	take_room_flags(store.config().room_flags);
}

/* add_tools_item — пункт меню «Сервис», один раз за запуск OBS; только поток интерфейса. */
void Streams::add_tools_item()
{
	if (tools_added.exchange(true)) {
		return;
	}

	obs_frontend_add_tools_menu_item(obs_module_text("Targets.Menu"), on_tools_menu, this);
}

RoomFlags Streams::flags_now()
{
	RoomFlags flags;

	flags.multistream = multistream_open;
	flags.vertical = vertical_open;

	return flags;
}

void Streams::take_room_flags(const RoomFlags &flags)
{
	QPointer<DockPanel> panel = dock;
	bool shown = flags.multistream;

	multistream_open = flags.multistream;
	vertical_open = flags.vertical;

	if (adds_tools_item(flags, tools_added.load())) {
		QMetaObject::invokeMethod(qApp, [this] { add_tools_item(); }, Qt::QueuedConnection);
	}

	if (panel != nullptr) {
		panel->post([panel, shown] {
			if (panel != nullptr) {
				panel->show_targets(shown);
			}
		});
	}
}

void Streams::open_window()
{
	TargetsActions actions;

	if (!multistream_open) {
		return;
	}

	actions.list = [this] {
		return multistream.targets();
	};
	actions.save = [this](const std::string &id, const local::TargetForm &form) {
		return multistream.save(id, form);
	};
	actions.remove = [this](const std::string &id) {
		multistream.remove(id);
	};
	actions.dual = [this] {
		return dual_line();
	};
	actions.set_dual = [this](bool on) {
		Answer answer = vertical.dual_format(on);

		note_dual();

		return answer.code == SUCCESS_CODE ? std::string() : std::string("Targets.DualRefused");
	};

	open_targets_window(std::move(actions));
}

DualLine Streams::dual_line()
{
	VerticalCanvas::DualView view = vertical.dual_view();
	DualLine line;

	line.on = view.on;
	line.available = view.available;
	line.on_air = view.on_air;
	line.own_enabled = view.own_enabled;
	line.shown = dual_shown(flags_now(), view.own_enabled);

	return line;
}

/* note_dual — двойной формат сейчас, для события; профиль читается только в потоке интерфейса. */
void Streams::note_dual()
{
	dual_on = vertical.dual_view().on;
	tell_state();
}

void Streams::tell_state()
{
	local::StateInput input;

	input.rows = multistream.rows();
	input.dual_format = dual_on;

	if (send) {
		send(stream::STATE_EVENT, local::state_data(input).c_str());
	}
}

void Streams::put_handlers(OwnHandlers &handlers)
{
	handlers.room_flags = [this](const RoomFlags &flags) {
		store.save_room_flags(flags);
		take_room_flags(flags);
	};
	handlers.verticals.setup = [this](const vertical::Setup &setup) {
		return vertical.setup(setup);
	};
}

void Streams::on_frontend_event(enum obs_frontend_event event)
{
	multistream_event(event);
	vertical_event(event);
}

void Streams::multistream_event(enum obs_frontend_event event)
{
	bool ending = event == OBS_FRONTEND_EVENT_PROFILE_CHANGING;
	std::optional<multistream::AirEvent> air = air_of(event);

	if (air.has_value()) {
		multistream.take_air(*air);
	}

	if (ending) {
		multistream.stop_all(false);
	}

	if (event == OBS_FRONTEND_EVENT_EXIT) {
		ui_close();
		multistream.stop_all(true);
	}

	bool profile = event == OBS_FRONTEND_EVENT_FINISHED_LOADING || event == OBS_FRONTEND_EVENT_PROFILE_CHANGED;

	if (profile || air.has_value()) {
		note_dual();
	}
}

/*
 * vertical_event — холст: найти и отпустить, закрыть настройку на время смены коллекции и выхода,
 * сверить входы со сценой эфира.
 *
 * Заметки:
 * - `ClearSceneData` после `CLEANUP` ещё выполняет отложенные события: настройка, пришедшая тогда,
 *   получает 702, пока коллекция не загрузится снова.
 */
void Streams::vertical_event(enum obs_frontend_event event)
{
	bool loaded = event == OBS_FRONTEND_EVENT_FINISHED_LOADING ||
		      event == OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGED;
	bool finding = loaded || event == OBS_FRONTEND_EVENT_CANVAS_ADDED || event == OBS_FRONTEND_EVENT_CANVAS_REMOVED;
	bool clearing = event == OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGING ||
			event == OBS_FRONTEND_EVENT_SCENE_COLLECTION_CLEANUP || event == OBS_FRONTEND_EVENT_EXIT;

	if (loaded) {
		vertical.set_clearing(false);
	}

	if (finding) {
		vertical.find();
	}

	if (finding || event == OBS_FRONTEND_EVENT_SCENE_CHANGED) {
		vertical.program_changed();
	}

	if (clearing) {
		vertical.set_clearing(true);
		vertical.drop();
	}
}

void Streams::after_hello()
{
	tell_state();
	vertical.tell_state();
}

} // namespace overlay
