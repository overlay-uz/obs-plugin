/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "app.hpp"

#include <QtGlobal>

#include <obs-module.h>
#include <plugin-support.h>

#include "../core/frame.hpp"
#include "../core/overlay.hpp"
#include "facts.hpp"
#include "frontend_gate.hpp"
#include "secret.hpp"
#include "setup_scene.hpp"
#include "shot.hpp"
#include "websocket.hpp"

namespace overlay {

namespace {

const char *const DOCK_ID = "overlay-uz";
const char *const DOCK_TITLE = "overlay.uz";

const char *pair_end_key(PairEnd end)
{
	switch (end) {
	case PairEnd::Expired:
		return "Pair.Expired";
	case PairEnd::Dropped:
		return "Pair.Dropped";
	case PairEnd::Stopping:
		return "Pair.Stopping";
	case PairEnd::Busy:
		return "Pair.Busy";
	case PairEnd::Failed:
		break;
	}

	return "Pair.Failed";
}

} // namespace

void App::load()
{
	store.load();

	origin = app_origin(store.config().server);
	filter = std::make_unique<EventFilter>(origin);
	limits = std::make_unique<Limits>(obs_facts(), origin);

	obs_frontend_add_event_callback(on_frontend_event, this);

	obs_log(LOG_INFO, "loaded (version %s)", PLUGIN_VERSION);
}

void App::post_load()
{
	panel = panel_version();

	add_dock();
	add_native_docks();

	bool listening = listen_events([this](const char *type, const char *data) { on_event(type, data); });

	if (!listening) {
		obs_log(LOG_WARNING, "obs-websocket is missing: no requests and no events");
	}

	MeterOptions meter_options;

	meter_options.report = [this](const std::string &frame) {
		link.send_frame(frame);
	};

	meter.start(std::move(meter_options));
	cues.start();

	StreamsOptions streams_options;

	streams_options.origin = origin;
	streams_options.own_lines = std::bind(&NativeDocks::show_streams, &native, std::placeholders::_1);
	streams_options.event = std::bind(&App::on_event, this, std::placeholders::_1, std::placeholders::_2);
	streams.start(std::move(streams_options));
}

void App::unload()
{
	obs_frontend_remove_event_callback(on_frontend_event, this);
	shut_down();
	stop_listening();
	meter.stop();
	cues.stop();

	obs_log(LOG_INFO, "unloaded");
}

void App::add_dock()
{
	DockActions actions;

	actions.pair = [this] {
		press_pair();
	};
	actions.cancel = [this] {
		cancel_pair();
	};

	QWidget *main_window = static_cast<QWidget *>(obs_frontend_get_main_window());
	DockPanel *panel_widget = new DockPanel(main_window, std::move(actions));

	if (!obs_frontend_add_dock_by_id(DOCK_ID, DOCK_TITLE, panel_widget)) {
		obs_log(LOG_ERROR, "OBS refused the dock: another one has its id");
		delete panel_widget;

		return;
	}

	dock = panel_widget;
}

/*
 * add_native_docks — доки родного дока: вшитые и те, что сервер добавил в прошлых запусках.
 *
 * Заметки:
 * - Панель дока `live` живёт страницей дока `overlay-uz`: у него и привязка, и веб-док.
 */
void App::add_native_docks()
{
	Config config = store.config();
	NativeSetup setup;
	NativeOptions options;

	setup.main_window = static_cast<QWidget *>(obs_frontend_get_main_window());
	setup.adopt_live = [this](ViewPanel *live_panel) {
		if (dock == nullptr) {
			live_panel->deleteLater();

			return;
		}

		dock->adopt_native(live_panel);
	};
	setup.docks = dock::known_docks(config.docks);
	setup.remembered = config.docks;
	setup.cues = config.cues;
	setup.mic_level = [this] {
		return meter.level();
	};
	setup.configure_url = dashboard_url(config.server, DashboardPage::Dock);

	options.send = [this](std::string frame) {
		link.send_frame(std::move(frame));
	};
	options.save_cues = [this](bool on) {
		store.save_docks([on](Config &changed) { changed.cues = on; });
	};
	options.remember = [this](const std::vector<dock::DockInfo> &docks) {
		store.save_docks([docks](Config &changed) { changed.docks = docks; });
	};
	options.live_mode = [this](bool on) {
		if (dock != nullptr && on && device_paired) {
			dock->show_native();
		}
	};
	options.cue = [this](const dock::Cue &cue) {
		cues.play(cue.name, cue.volume);
	};

	native.add_docks(setup, std::move(options));
}

/*
 * finished_loading — OBS готов отвечать: звоним, если устройство уже привязано.
 *
 * Заметки:
 * - Печать, которую нельзя открыть (другой пользователь Windows), равна отсутствию токена.
 */
void App::finished_loading()
{
	WorkerOptions worker_options;

	worker_options.handlers.run = run_request;
	worker_options.handlers.limits = limits.get();
	worker_options.handlers.own = [this](const std::string &type, const std::string &data) {
		return run_own(type, data);
	};
	worker_options.reply = [this](long long session, std::string reply) {
		link.send_reply(session, std::move(reply));
	};

	worker.start(std::move(worker_options));

	std::vector<std::string> placed = native.place(store.config().placed);

	store.save_docks([placed](Config &changed) { changed.placed = placed; });

	Config config = store.config();
	std::string token = config.token.empty() ? "" : unseal(config.token);

	if (!config.token.empty() && token.empty()) {
		obs_log(LOG_WARNING, "the saved token cannot be opened here: the device needs pairing again");
		store.forget_pairing();
	}

	if (token.empty()) {
		return;
	}

	start_link(token);
	native.waiting();

	if (dock == nullptr) {
		return;
	}

	dock->show_waiting("Pair.Connecting");
}

void App::shut_down()
{
	if (shut) {
		return;
	}

	shut = true;

	pairing.cancel();
	link.stop();
	worker.stop();
	native.shut();
	cues.stop();

	if (dock != nullptr) {
		dock->shut();
	}
}

void App::start_link(const std::string &token)
{
	if (shut) {
		return;
	}

	LinkOptions options;

	device_paired = true;

	options.server = store.config().server;
	options.bearer = token;
	options.hello = [this] {
		return hello();
	};
	options.greeted = [this] {
		streams.after_hello();
	};
	options.offer = [this](long long session, const std::string &frame) {
		return worker.offer(session, frame);
	};
	options.ended = [this] {
		worker.forget();
	};
	options.due = [this] {
		std::lock_guard<std::mutex> lock(filter_mutex);

		return filter->due(Clock::now());
	};
	options.state = [this](LinkState state) {
		native.post([this, state] { native.link_state(state); });

		if (dock != nullptr) {
			QPointer<DockPanel> panel_widget = dock;

			panel_widget->post([panel_widget, state] {
				if (panel_widget != nullptr) {
					panel_widget->show_link(state);
				}
			});
		}
	};
	options.revoked = [this] {
		streams.take_room_flags(RoomFlags());
		streams.take_room_links(RoomLinks());

		if (dock == nullptr) {
			store.forget_pairing();

			return;
		}

		dock->post([this] { on_revoked(); });
	};

	link.start(std::move(options));
}

void App::press_pair()
{
	if (shut) {
		return;
	}

	PairingOptions options;
	std::string server = store.config().server;

	options.server = server;
	options.hello = [this] {
		return hello();
	};
	options.code = [this, server](const std::string &code) {
		std::string page = pair_page_url(server, code);

		dock->post([this, code, page] {
			if (pairing_wanted) {
				dock->show_pending(code, page);
			}
		});
	};
	options.show_code = [this] {
		dock->post([this] {
			if (pairing_wanted) {
				dock->reveal_code();
			}
		});
	};
	options.paired = [this](const std::string &token) {
		dock->post([this, token] { on_paired(token); });
	};
	options.ended = [this](PairEnd end) {
		dock->post([this, end] {
			if (pairing_wanted) {
				pairing_wanted = false;
				dock->show_unpaired(pair_end_key(end));
			}
		});
	};

	pairing_wanted = true;
	pairing.start(std::move(options));
	dock->show_waiting("Pair.Connecting");
}

void App::cancel_pair()
{
	pairing_wanted = false;
	pairing.cancel();
	dock->show_unpaired(nullptr);
}

/*
 * on_paired — токен получен: запечатать, сохранить и звонить уже с ним.
 *
 * Заметки:
 * - Печать не вышла — токен живёт до закрытия OBS, и в файл открытым не идёт.
 * - После `EXIT` новый поток связи не заводится: его никто не остановил бы, и выход OBS кончился бы
 *   `std::terminate` на живом потоке. Так же стерегут `start_link` и `press_pair`.
 */
void App::on_paired(const std::string &token)
{
	if (shut) {
		return;
	}

	pairing_wanted = false;
	pairing.cancel();

	std::string sealed = seal(token);

	if (sealed.empty()) {
		obs_log(LOG_WARNING, "the token could not be sealed: it lives until OBS closes");
	} else {
		store.save_token(sealed);
	}

	dock->show_waiting("Pair.Waiting");
	native.waiting();
	start_link(token);
}

void App::on_revoked()
{
	device_paired = false;
	link.stop();
	store.forget_pairing();
	native.unpaired();
	dock->show_unpaired("Pair.Revoked");
}

void App::on_event(const char *type, const char *data)
{
	std::vector<std::string> frames;

	{
		std::lock_guard<std::mutex> lock(filter_mutex);

		frames = filter->take(type, data, Clock::now());
	}

	for (std::string &frame : frames) {
		link.send_frame(std::move(frame));
	}
}

void App::follow_moves()
{
	moves.follow();
}

std::string App::hello()
{
	HelloFacts facts;

	facts.obs = obs_get_version_string();
	facts.plugin = PLUGIN_VERSION;
	facts.websocket_api = api_version();
	facts.qt = qVersion();
	facts.cef = panel > 0 ? "panel-" + std::to_string(panel) : "";
	facts.ready = api_version() > 0 && !exiting();
	facts.locale = obs_get_locale();

	return event_frame("PluginHello", hello_data(facts));
}

Answer App::run_own(const std::string &type, const std::string &data)
{
	OwnHandlers handlers;

	handlers.dock = [this](const std::string &url) {
		if (dock == nullptr) {
			return;
		}

		dock->post([this, url] {
			if (device_paired) {
				native.web_dock();
				dock->show_dock(url);
			}
		});
	};
	handlers.mic = [this](const MicTarget &target) {
		if (!target.off) {
			store.save_mic(target);
		}

		meter.retarget(target);
	};
	handlers.notice = [this](const Update *update) {
		if (dock == nullptr) {
			return;
		}

		bool clear = update == nullptr;
		Update copy = clear ? Update() : *update;

		dock->post([this, clear, copy] { dock->show_update(clear ? nullptr : &copy); });
	};
	handlers.camera_shot = camera_shot;
	handlers.setup_scene = [this](const setup::Ask &ask) {
		return setup_scene(ask, origin);
	};
	handlers.native = native_handlers();
	streams.put_handlers(handlers);

	OwnRequest request;

	request.type = type;
	request.data = data;

	return handle_own(request, origin, handlers);
}

/*
 * native_handlers — запросы родного дока: из потока запросов в поток интерфейса.
 *
 * Заметки:
 * - Вид для устройства, которое уже отвязано, не рисуется: запрос мог идти к 4002.
 * - Интерфейс рисует только самый новый вид (`next_view`): виды, пришедшие, пока он занят, не копятся.
 */
dock::DockHandlers App::native_handlers()
{
	dock::DockHandlers handlers;

	handlers.view = [this](const dock::View &view) {
		if (!next_view.put(view)) {
			return;
		}

		native.post([this] {
			std::optional<dock::View> newest = next_view.take();

			if (newest.has_value() && device_paired) {
				native.take_view(*newest);
			}
		});
	};
	handlers.ack = [this](const dock::Ack &ack) {
		native.post([this, ack] { native.take_ack(ack); });
	};
	handlers.cue = [this](const dock::Cue &cue) {
		native.post([this, cue] { native.take_cue(cue); });
	};

	return handlers;
}

void App::on_frontend_event(enum obs_frontend_event event, void *param)
{
	App *app = static_cast<App *>(param);

	// ворота первыми: к `FINISHED_LOADING` частей выход эфира уже можно спрашивать, к их `EXIT` — уже нельзя
	take_frontend_event(event);
	app->streams.on_frontend_event(event);

	if (event == OBS_FRONTEND_EVENT_FINISHED_LOADING) {
		app->finished_loading();
	}

	if (event == OBS_FRONTEND_EVENT_FINISHED_LOADING || event == OBS_FRONTEND_EVENT_SCENE_CHANGED) {
		app->follow_moves();
	}

	if (event == OBS_FRONTEND_EVENT_SCENE_COLLECTION_CLEANUP || event == OBS_FRONTEND_EVENT_EXIT) {
		app->moves.drop();
	}

	if (event == OBS_FRONTEND_EVENT_EXIT) {
		app->shut_down();
	}
}

} // namespace overlay
