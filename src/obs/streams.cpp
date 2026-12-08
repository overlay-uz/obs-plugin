/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "streams.hpp"

#include <chrono>
#include <optional>

#include <QCoreApplication>
#include <QDesktopServices>
#include <QTimer>
#include <QUrl>
#include <QWidget>

#include <obs-module.h>

#include "../core/dock_view.hpp"
#include "../core/frame.hpp"
#include "streams_words.hpp"
#include "targets_window.hpp"
#include "ui_call.hpp"

namespace overlay {

namespace {

/* open_page — страница панели в браузере; адрес пуст (кривой сервер в настройках) — ничего. */
void open_page(const std::string &url)
{
	if (!url.empty()) {
		QDesktopServices::openUrl(QUrl(QString::fromStdString(url)));
	}
}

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

	send = options.event;
	own_lines = options.own_lines;
	multistream_options.allowed = [this] {
		return starts_allowed(flags_now());
	};
	multistream_options.links = [this] {
		return links_now();
	};
	multistream_options.changed = [this] {
		tell_state();
	};
	multistream_options.main = [this] {
		return static_cast<local::MainKind>(main_kind.load());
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
	vertical_options.busy = [this] {
		return multistream.going_on(stream::Canvas::Vertical);
	};
	vertical_options.wanted = [this] {
		return wanted_now();
	};
	vertical_options.flag_open = [this] {
		return vertical_open.load();
	};
	vertical_options.ready = [this] {
		canvas_ready();
	};
	vertical_options.picture = std::bind(&CanvasDock::show, &preview, std::placeholders::_1);

	multistream.start(std::move(multistream_options));
	vertical.start(std::move(vertical_options));
	preview.start(store, preview_docked(store.config().room_flags));

	QTimer *timer = new QTimer(static_cast<QWidget *>(obs_frontend_get_main_window()));

	QObject::connect(timer, &QTimer::timeout, timer, [this] {
		multistream.tick();
		sample_main();
	});
	std::chrono::milliseconds period =
		std::chrono::duration_cast<std::chrono::milliseconds>(multistream::KBPS_PERIOD);

	timer->start(static_cast<int>(period.count()));
	detect_main();
	take_room_flags(store.config().room_flags);
	take_room_links(store.config().room_links);
}

/* add_tools_item — пункт меню «Сервис», один раз за запуск OBS; только поток интерфейса. */
void Streams::add_tools_item()
{
	if (tools_added.exchange(true)) {
		return;
	}

	// `&` в «Multistream & Vertical» Qt съел бы как подчёркнутую букву пункта.
	std::string label = dock::button_text(obs_module_text("Targets.Menu"));

	obs_frontend_add_tools_menu_item(label.c_str(), on_tools_menu, this);
}

RoomFlags Streams::flags_now()
{
	RoomFlags flags;

	flags.multistream = multistream_open;
	flags.vertical = vertical_open;

	return flags;
}

RoomLinks Streams::links_now()
{
	RoomLinks links;

	links.twitch = twitch_linked;
	links.youtube = youtube_linked;

	return links;
}

void Streams::take_room_links(const RoomLinks &links)
{
	twitch_linked = links.twitch;
	youtube_linked = links.youtube;
	tell_state();
}

void Streams::take_room_flags(const RoomFlags &flags)
{
	bool shown = flags.multistream;

	multistream_open = flags.multistream;
	vertical_open = flags.vertical;
	preview.allow(preview_docked(flags));

	if (adds_tools_item(flags, tools_added.load())) {
		QMetaObject::invokeMethod(qApp, [this] { add_tools_item(); }, Qt::QueuedConnection);
	}

	QMetaObject::invokeMethod(qApp, [this, shown] { controls.show(shown); }, Qt::QueuedConnection);
	post_lines();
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
	actions.rows = [this] {
		return multistream.rows();
	};
	actions.on_air = [this] {
		return multistream.on_air();
	};
	actions.save = [this](const std::string &id, const local::TargetForm &form) {
		return save_target(id, form);
	};
	actions.remove = [this](const std::string &id) {
		multistream.remove(id);
		vertical.refresh_wanted();
		tell_state();
	};
	actions.main = [this] {
		return static_cast<local::MainKind>(main_kind.load());
	};
	actions.twitch_servers = [] {
		return twitch_server_list();
	};
	actions.dual = [this] {
		return dual_line();
	};
	actions.links = [this] {
		return links_now();
	};
	actions.connect = [this] {
		open_page(dashboard_url(store.config().server, DashboardPage::Connections));
	};
	actions.set_dual = [this](bool on) {
		return set_dual(on);
	};

	detect_main();
	open_targets_window(std::move(actions));
}

/* save_target — цель из окна; Twitch на общем кодировщике берёт только H.264. */
std::string Streams::save_target(const std::string &id, const local::TargetForm &form)
{
	std::string codec = main_codec();

	if (form.platform == stream::Platform::Twitch && !codec.empty() && !stream::codec_fits(form.platform, codec)) {
		return "Targets.TwitchCodec";
	}

	std::string refusal = multistream.save(id, form);

	vertical.refresh_wanted();
	tell_state();

	return refusal;
}

/*
 * set_dual — флажок двойного формата: холст есть — сразу в профиль, нет — заказ.
 *
 * Заметки:
 * - Заказ поднимает `verticalWanted`, сервер ставит вертикаль сам, и двойной формат включается, когда холст
 *   готов (`canvas_ready`), всё ещё только вне эфира.
 */
std::string Streams::set_dual(bool on)
{
	VerticalCanvas::DualView view = vertical.dual_view();

	if (on && !view.available && view.service_ok && !view.on_air) {
		dual_asked = true;
		tell_state();

		return "";
	}

	dual_asked = false;

	Answer answer = vertical.dual_format(on);

	note_dual();
	vertical.refresh_wanted();

	return answer.code == SUCCESS_CODE ? std::string() : std::string("Targets.DualRefused");
}

/* canvas_ready — настройка поставила холст: заказанный двойной формат, вне эфира. */
void Streams::canvas_ready()
{
	if (dual_asked && !obs_frontend_streaming_active()) {
		dual_asked = false;
		vertical.dual_format(true);
		note_dual();
	}
}

bool Streams::wanted_now()
{
	return local::canvas_wanted(multistream.targets(), own_dual || dual_asked);
}

/* detect_main — сервис основного эфира OBS; только поток интерфейса. */
void Streams::detect_main()
{
	obs_service_t *service = obs_frontend_get_streaming_service();
	local::ServiceFacts facts;

	if (service != nullptr) {
		obs_data_t *settings = obs_service_get_settings(service);

		facts.id = obs_service_get_id(service);
		facts.name = obs_data_get_string(settings, "service");
		facts.server = obs_data_get_string(settings, "server");
		obs_data_release(settings);
	}

	main_kind = static_cast<int>(local::main_kind_of(facts));
}

/* main_codec — кодек дорожки 0 основного выхода; выхода нет — пусто. */
std::string Streams::main_codec()
{
	obs_output_t *output = obs_frontend_get_streaming_output();
	obs_encoder_t *encoder = output != nullptr ? obs_output_get_video_encoder2(output, 0) : nullptr;
	const char *codec = encoder != nullptr ? obs_encoder_get_codec(encoder) : nullptr;
	std::string text = codec != nullptr ? codec : "";

	obs_output_release(output);

	return text;
}

/* sample_main — кбит/с и потерянные кадры основного эфира для секции, раз в 10 с. */
void Streams::sample_main()
{
	obs_output_t *output = obs_frontend_get_streaming_output();
	bool live = output != nullptr && obs_output_active(output);

	if (live) {
		int kbps = main_meter.sample(obs_output_get_total_bytes(output), Clock::now());
		int total = obs_output_get_total_frames(output);
		int dropped = obs_output_get_frames_dropped(output);

		main_kbps = kbps >= 0 ? kbps : main_kbps.load();
		main_dropped = total > 0 ? dropped * 1000 / total : 0;
	} else {
		main_meter = multistream::KbpsMeter();
		main_kbps = -1;
	}

	obs_output_release(output);
	tell_state();
}

/* show_section — строки своей секции дока словами плагина. */
void Streams::show_section(const local::StateInput &input)
{
	local::MainLine main;

	main.name = main_name(input.main);
	main.live = obs_frontend_streaming_active();
	main.kbps = main_kbps;

	std::vector<dock::OwnLine> lines =
		section_lines(local::section_rows(main, input.rows, input.dual_format), main_dropped);
	std::optional<stream::Platform> unlinked = live_unlinked(input.rows);

	if (unlinked.has_value()) {
		lines.push_back(unlinked_line(*unlinked));
	}

	{
		std::lock_guard<std::mutex> lock(lines_mutex);

		last_lines = std::move(lines);
	}

	post_lines();
	QMetaObject::invokeMethod(qApp, [] { refresh_targets_window(); }, Qt::QueuedConnection);
}

/* post_lines — последние строки в док, пока открыт `multistream`; закрыт — секции нет. */
void Streams::post_lines()
{
	std::vector<dock::OwnLine> lines;

	if (multistream_open) {
		std::lock_guard<std::mutex> lock(lines_mutex);

		lines = last_lines;
	}

	if (own_lines) {
		own_lines(std::move(lines));
	}
}

DualLine Streams::dual_line()
{
	VerticalCanvas::DualView view = vertical.dual_view();
	DualLine line;

	line.on = view.on;
	line.available = view.available;
	line.on_air = view.on_air;
	line.own_enabled = view.own_enabled;
	line.service_ok = view.service_ok;
	line.asked = dual_asked;
	line.shown = dual_shown(flags_now(), view.own_enabled);

	return line;
}

/* note_dual — двойной формат сейчас, для события; профиль читается только в потоке интерфейса. */
void Streams::note_dual()
{
	VerticalCanvas::DualView view = vertical.dual_view();

	dual_on = view.on;
	own_dual = view.own_enabled;
	tell_state();
}

void Streams::tell_state()
{
	local::StateInput input;

	input.rows = multistream.rows();
	input.dual_format = dual_on;
	input.main = static_cast<local::MainKind>(main_kind.load());
	input.vertical_wanted = wanted_now();

	if (send) {
		send(stream::STATE_EVENT, local::state_data(input).c_str());
	}

	show_section(input);
}

void Streams::put_handlers(OwnHandlers &handlers)
{
	handlers.room_flags = [this](const RoomFlags &flags) {
		store.save_room_flags(flags);
		take_room_flags(flags);
	};
	handlers.room_links = [this](const RoomLinks &links) {
		store.save_room_links(links);
		take_room_links(links);
	};
	handlers.verticals.setup = [this](const vertical::Setup &setup) {
		return vertical.setup(setup);
	};
}

void Streams::on_frontend_event(enum obs_frontend_event event)
{
	multistream_event(event);
	vertical_event(event);
	preview.on_frontend_event(event);
}

void Streams::multistream_event(enum obs_frontend_event event)
{
	bool ending = event == OBS_FRONTEND_EVENT_PROFILE_CHANGING;
	std::optional<multistream::AirEvent> air = air_of(event);

	if (air.has_value()) {
		detect_main();
		multistream.take_air(*air);
	}

	if (ending) {
		multistream.stop_all(false);
	}

	if (event == OBS_FRONTEND_EVENT_EXIT) {
		ui_close();
		multistream.stop_all(true);
	}

	if (event == OBS_FRONTEND_EVENT_FINISHED_LOADING) {
		QWidget *window = static_cast<QWidget *>(obs_frontend_get_main_window());

		controls.attach(window, QString::fromUtf8(obs_module_text("Targets.Controls")),
				[this] { open_window(); });
		controls.show(multistream_open);
	}

	bool profile = event == OBS_FRONTEND_EVENT_FINISHED_LOADING || event == OBS_FRONTEND_EVENT_PROFILE_CHANGED;

	if (profile) {
		detect_main();
	}

	if (profile || air.has_value()) {
		note_dual();
		vertical.refresh_wanted();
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
