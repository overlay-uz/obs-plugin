/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "dock_native.hpp"

#include <algorithm>
#include <chrono>
#include <random>

#include <QDockWidget>
#include <QMainWindow>
#include <QMetaObject>
#include <QTime>
#include <QTimer>

#include <obs-frontend-api.h>
#include <obs-module.h>
#include <plugin-support.h>

#include "../core/frame.hpp"

namespace overlay {

namespace {

const int TICK_MS = 1000;                  // `{t}` и аптайм идут по секундам
const char *const SERVER_CUE = "dock-hub"; // сигнал о сервере — тот же, что у веб-дока
const char *const TITLE_PREFIX = "overlay.uz \xC2\xB7 ";

/* once_maker — ключи действий `<метка>.<номер>`: метка своя у каждого запуска OBS. */
std::function<std::string()> once_maker()
{
	std::random_device device;
	std::uniform_int_distribution<unsigned int> digits(0, 0xFFFFFF);
	std::string mark = "p" + std::to_string(digits(device));
	auto counter = std::make_shared<long long>(0);

	return [mark, counter] {
		return mark + "." + std::to_string(++*counter);
	};
}

QString word(const char *key)
{
	return QString::fromUtf8(obs_module_text(key));
}

QString dock_title(const dock::DockInfo &info)
{
	std::string key = "Native.Dock." + info.id;
	const char *builtin = obs_module_text(key.c_str());
	QString name = info.title.empty() ? QString::fromUtf8(builtin) : plain(info.title);

	return QString::fromUtf8(TITLE_PREFIX) + name;
}

} // namespace

NativeDocks::NativeDocks() : actions(once_maker()) {}

NativeDocks::~NativeDocks() = default;

void NativeDocks::add_docks(const NativeSetup &setup, NativeOptions given)
{
	options = std::move(given);
	anchor = new QObject();
	docks = setup.docks;
	remembered = setup.remembered;
	cues = setup.cues;

	DockInput input;

	input.word = word;
	input.mic_level = setup.mic_level;
	input.press = [this](const dock::Button &button) {
		press(button);
	};
	input.toggle = [this](const std::string &id, bool on, bool local) {
		toggle(id, on, local);
	};
	input.slide = [this](const std::string &id, int value) {
		dock::Pressed pressed;

		pressed.element = id;
		pressed.value = value;
		send(pressed);
	};

	auto folds = std::make_shared<std::map<std::string, bool>>();
	FoldMemory memory;

	memory.open = [folds](const std::string &section) -> std::optional<bool> {
		auto found = folds->find(section);

		return found == folds->end() ? std::nullopt : std::optional<bool>(found->second);
	};
	memory.remember = [folds](const std::string &section, bool open) {
		(*folds)[section] = open;
	};

	for (const dock::DockInfo &info : docks) {
		ViewPanel *panel = new ViewPanel(setup.main_window, input, memory);

		if (info.id == dock::LIVE_DOCK) {
			panel->add_configure(setup.configure_url);
			setup.adopt_live(panel);
			panels[info.id] = panel;

			continue;
		}

		std::string obs_id = dock::obs_dock_id(info.id);

		if (!obs_frontend_add_dock_by_id(obs_id.c_str(), dock_title(info).toUtf8().constData(), panel)) {
			obs_log(LOG_ERROR, "OBS refused a dock: another one has its id");
			delete panel;

			continue;
		}

		panels[info.id] = panel;
	}

	tick = new QTimer(anchor);
	alarm_timer = new QTimer(anchor);
	alarm_timer->setSingleShot(true);

	QObject::connect(tick, &QTimer::timeout, anchor, [this] { refresh(); });
	QObject::connect(alarm_timer, &QTimer::timeout, anchor, [this] { wake(); });
}

/*
 * take_settings — `config.json` прочитался после `post_load`: дальше доки живут по нему, а не по умолчаниям.
 *
 * Заметки:
 * - Нового дока здесь не заводят: раскладку OBS уже вернул, и место запомненному он даст только при следующем запуске.
 */
void NativeDocks::take_settings(const std::vector<dock::DockInfo> &known, bool cues_on)
{
	remembered = known;
	cues = cues_on;
}

/*
 * place — первый показ: OBS кладёт новый док плавающим и скрытым, и раскладка стримера его не знает.
 *
 * Заметки:
 * - Зовётся после `restoreState` OBS (`FINISHED_LOADING`): док, который OBS уже вернул, остаётся.
 */
std::vector<std::string> NativeDocks::place(const std::vector<std::string> &placed)
{
	QMainWindow *main = qobject_cast<QMainWindow *>(static_cast<QWidget *>(obs_frontend_get_main_window()));
	dock::PlacementInput input;

	input.docks = docks;
	input.placed = placed;
	input.restored = [this](const std::string &id) {
		QDockWidget *widget = obs_dock(id);

		return widget == nullptr || !widget->isHidden() || !widget->isFloating();
	};

	dock::Placement placement = dock::plan_placement(input);
	QDockWidget *first = nullptr;

	for (const std::string &id : placement.show) {
		QDockWidget *widget = obs_dock(id);

		if (main == nullptr || widget == nullptr) {
			continue;
		}

		widget->setFloating(false);
		main->addDockWidget(Qt::RightDockWidgetArea, widget);
		widget->show();

		if (first != nullptr) {
			main->tabifyDockWidget(first, widget);
		} else {
			first = widget;
		}
	}

	if (first != nullptr) {
		first->raise();
		obs_log(LOG_INFO, "showed %zu docks on the right for the first time", placement.show.size());
	}

	return placement.placed;
}

void NativeDocks::post(std::function<void()> work)
{
	if (anchor == nullptr) {
		return;
	}

	QMetaObject::invokeMethod(anchor, std::move(work), Qt::QueuedConnection);
}

/*
 * take_view — новый вид: план разницы, повтор ждущих нажатий, якорь часов и запомненные доки.
 *
 * Заметки:
 * - Док вида, которого в этом запуске OBS нет (сервер добавил его позже), появится при следующем.
 */
void NativeDocks::take_view(const dock::View &next)
{
	Clock::time_point now = Clock::now();
	dock::ViewPlan plan = dock::diff_views(has_view ? view : dock::View(), next);
	dock::Actions::ViewOutcome outcome = actions.viewed(next);

	view = next;
	has_view = true;
	on_web = false;
	server.seen(next.life, now);
	clock.anchor(next.at, now);
	data_time = QTime::currentTime().toString("HH:mm:ss");

	for (const std::string &frame : outcome.resend) {
		options.send(event_frame("PluginDockAction", frame));
	}

	for (const dock::Failure &failure : outcome.failed) {
		show_failure(failure);
	}

	for (size_t i = 0; i < next.docks.size(); i++) {
		ViewPanel *panel = panel_of(next.docks[i].id);
		QDockWidget *widget = obs_dock(next.docks[i].id);

		if (panel != nullptr) {
			panel->show_dock(next.docks[i], plan.docks[i]);
		}

		if (widget != nullptr && next.docks[i].id != dock::LIVE_DOCK) {
			widget->setWindowTitle(dock_title({next.docks[i].id, next.docks[i].title, false}));
		}
	}

	for (const auto &entry : panels) {
		bool in_view = std::any_of(next.docks.begin(), next.docks.end(),
					   [&entry](const dock::Dock &shown) { return shown.id == entry.first; });

		if (!in_view && entry.second != nullptr) {
			entry.second->show_note("Native.Empty");
		}
	}

	std::vector<dock::DockInfo> learned = dock::remember_docks(remembered, next);

	if (learned != remembered) {
		remembered = learned;
		options.remember(remembered);
	}

	options.live_mode(true);

	if (!tick->isActive()) {
		tick->start(TICK_MS);
	}

	refresh();
	schedule();
}

void NativeDocks::take_ack(const dock::Ack &ack)
{
	std::optional<dock::Answered> answered = actions.ack(ack, Clock::now());

	if (answered.has_value() && !answered->ok) {
		show_error(answered->element,
			   answered->error.empty() ? word("Native.Refused") : plain(answered->error));
	}

	refresh();
	schedule();
}

void NativeDocks::take_cue(const dock::Cue &cue)
{
	cues_heard++;

	if (cue.name == SERVER_CUE) {
		hub_volume = cue.volume;
	}

	if (cues) {
		options.cue(cue);
	}
}

void NativeDocks::link_state(LinkState state)
{
	if (state == LinkState::Connected) {
		server.found();
		actions.linked();
	} else {
		server.lost(Clock::now());
		arming.clear();
	}

	refresh();
	schedule();
}

void NativeDocks::unpaired()
{
	if (anchor == nullptr) {
		return;
	}

	actions.clear();
	arming.clear();
	server.forget();
	on_web = false;
	view = dock::View();
	has_view = false;
	tick->stop();
	show_notes("Native.Unpaired");
	refresh();
}

void NativeDocks::waiting()
{
	if (anchor == nullptr) {
		return;
	}

	if (!has_view) {
		show_notes("Native.Waiting");
	}
}

void NativeDocks::web_dock()
{
	if (anchor == nullptr) {
		return;
	}

	actions.clear();
	arming.clear();
	view = dock::View();
	has_view = false;
	on_web = true;
	tick->stop();
	show_notes("Native.WebOnly");
	options.live_mode(false);
}

void NativeDocks::shut()
{
	if (anchor == nullptr) {
		return;
	}

	delete anchor;
	anchor = nullptr;
	tick = nullptr;
	alarm_timer = nullptr;
	actions.clear();

	if (cues_heard > 0) {
		obs_log(LOG_INFO, "heard %lld dock cues", cues_heard);
	}
}

void NativeDocks::wake()
{
	for (const dock::Failure &failure : actions.expire(Clock::now())) {
		show_failure(failure);
	}

	refresh();
	schedule();
}

/* schedule — разбудить себя к ближайшему сроку: ответ, отпирание, конец взвода, тревога о сервере или её сигнал. */
void NativeDocks::schedule()
{
	std::vector<Clock::time_point> moments;

	for (std::optional<Clock::time_point> moment : {actions.next(), arming.ends(), server.due(Clock::now())}) {
		if (moment.has_value() && *moment > Clock::now()) {
			moments.push_back(*moment);
		}
	}

	if (moments.empty()) {
		alarm_timer->stop();

		return;
	}

	Clock::time_point soonest = *std::min_element(moments.begin(), moments.end());
	long long wait = std::chrono::duration_cast<Milliseconds>(soonest - Clock::now()).count();

	alarm_timer->start(static_cast<int>(wait + 1));
}

void NativeDocks::refresh()
{
	Clock::time_point now = Clock::now();
	DockLive live;

	live.locked = [this, now](const std::string &id) {
		return actions.locked(id, now);
	};
	live.armed = [this, now](const dock::Button &button) {
		return arming.armed(button.id, button.arg, now);
	};
	live.server_now = clock.now(now);
	live.cues = cues;

	QString alarm = alarm_text(now);

	sound(now);

	for (const auto &entry : panels) {
		if (entry.second != nullptr) {
			entry.second->show_alarm(alarm);
			entry.second->refresh(live);
		}
	}
}

/*
 * sound — сигнал о пропавшем сервере и о сервере, что падает по кругу: о себе он сказать не может.
 *
 * Заметки:
 * - Комната с веб-доком молчит здесь: тот звучит сам, и сигнал был бы двойным.
 * - Паузы идут и при выключенных сигналах: включённые посреди беды не начинают её заново.
 */
void NativeDocks::sound(Clock::time_point now)
{
	if (!on_web && server.ring(now) && cues) {
		options.cue({SERVER_CUE, hub_volume});
	}
}

/* alarm_text — строка своей тревоги вверху доков; тревоги нет — пусто. */
QString NativeDocks::alarm_text(Clock::time_point now) const
{
	if (server.down(now)) {
		return data_time.isEmpty() ? word("Native.LinkDown") : word("Native.LinkDownSince").arg(data_time);
	}

	return server.looping(now) ? word("Native.Restarting") : QString();
}

void NativeDocks::show_notes(const char *key)
{
	for (const auto &entry : panels) {
		if (entry.second != nullptr && entry.first != dock::LIVE_DOCK) {
			entry.second->show_note(key);
		}
	}

	ViewPanel *live = panel_of(dock::LIVE_DOCK);

	if (live != nullptr) {
		live->show_note(key);
	}
}

ViewPanel *NativeDocks::panel_of(const std::string &dock_id) const
{
	auto found = panels.find(dock_id);

	return found == panels.end() ? nullptr : found->second.data();
}

void NativeDocks::show_streams(std::vector<dock::OwnLine> lines)
{
	post([this, lines] {
		ViewPanel *panel = panel_of(dock::OWN_DOCK);

		if (panel != nullptr) {
			panel->show_own(dock::streams_section(obs_module_text("Streams.Title"), lines));
		}
	});
}

QDockWidget *NativeDocks::obs_dock(const std::string &dock_id) const
{
	ViewPanel *panel = panel_of(dock_id);
	QWidget *holder = panel == nullptr ? nullptr : panel->parentWidget();

	while (holder != nullptr && qobject_cast<QDockWidget *>(holder) == nullptr) {
		holder = holder->parentWidget();
	}

	return qobject_cast<QDockWidget *>(holder);
}

} // namespace overlay
