/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "streams.hpp"

#include "ui_call.hpp"

#include <chrono>
#include <optional>

#include <QTimer>
#include <QWidget>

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

} // namespace

Streams::Streams(Store &store) : multistream(store) {}

void Streams::start(StreamsOptions options)
{
	MultistreamOptions multistream_options;
	std::function<void(const char *type, const char *data)> event = options.event;
	QPointer<DockPanel> dock = options.dock;

	multistream_options.event = [event](const char *type, const std::string &data) {
		event(type, data.c_str());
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

	vertical_options.event = multistream_options.event;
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
}

void Streams::put_handlers(OwnHandlers &handlers)
{
	handlers.streams = multistream.handlers();
	handlers.verticals.setup = [this](const vertical::Setup &setup) {
		return vertical.setup(setup);
	};
	handlers.verticals.dual_format = [this](bool on) {
		return vertical.dual_format(on);
	};
}

void Streams::on_frontend_event(enum obs_frontend_event event)
{
	multistream_event(event);
	vertical_event(event);
}

void Streams::multistream_event(enum obs_frontend_event event)
{
	bool ending = event == OBS_FRONTEND_EVENT_PROFILE_CHANGING ||
		      event == OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGING;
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
	multistream.tell_state();
	vertical.tell_state();
}

void Streams::revoked()
{
	multistream.forget_all();
}

} // namespace overlay
