/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <QPointer>
#include <QString>

#include "../core/dock_actions.hpp"
#include "../core/dock_alarm.hpp"
#include "../core/dock_arm.hpp"
#include "../core/dock_ids.hpp"
#include "../core/dock_time.hpp"
#include "dock_panel.hpp"
#include "../core/dock_own.hpp"
#include "link.hpp"

class QDockWidget;
class QObject;
class QTimer;

namespace overlay {

/* NativeOptions — куда родной док отдаёт кадры, что сохраняет и о чём просит док `live`. */
struct NativeOptions {
	std::function<void(std::string frame)> send;
	std::function<void(bool on)> save_cues;
	std::function<void(const std::vector<dock::DockInfo> &docks)> remember;
	std::function<void(bool native)> live_mode;
	std::function<void(const dock::Cue &cue)> cue;
};

/* NativeSetup — что нужно, чтобы завести доки: главное окно, панель дока `live`, известные доки, сигналы. */
struct NativeSetup {
	QWidget *main_window = nullptr;
	std::function<void(ViewPanel *panel)> adopt_live;
	std::vector<dock::DockInfo> docks;
	std::vector<dock::DockInfo> remembered;
	bool cues = true;
	std::function<float()> mic_level;           // уровень измерителя микрофона для элемента `meter`
	std::function<std::string()> configure_url; // «Настроить»: карточка «Док в OBS» панели; пусто — кнопки нет
};

/*
 * NativeDocks — родной док целиком: доки OBS, вид сервера, нажатия, взвод и своя тревога о связи.
 *
 * Заметки:
 * - Всё — в потоке интерфейса; поток запросов и связь приходят через `post`.
 * - Ни текст вида, ни `arg`, ни значения нажатий не идут в журнал OBS: только счёт.
 * - Свой QObject (`anchor`, часы и очередь `post`) живёт от `add_docks` до `shut`: `App` — статический
 *   объект, и его разрушение после Qt не должно трогать Qt.
 */
class NativeDocks {
public:
	NativeDocks();
	~NativeDocks();

	NativeDocks(const NativeDocks &) = delete;
	NativeDocks &operator=(const NativeDocks &) = delete;

	/* add_docks — завести доки OBS в `post_load`, до того как OBS вернёт раскладку. */
	void add_docks(const NativeSetup &setup, NativeOptions options);

	/* take_settings — настройки, что прочитались, когда доки уже заведены: запомненные доки и сигналы. */
	void take_settings(const std::vector<dock::DockInfo> &known, bool cues_on);

	/* place — первый показ доков справа вкладками; ответ — новый список `placed`. */
	std::vector<std::string> place(const std::vector<std::string> &placed);

	/* post — выполнить в потоке интерфейса. */
	void post(std::function<void()> work);

	/* take_view — новый вид сервера. */
	void take_view(const dock::View &view);

	/* take_ack — ответ на нажатие. */
	void take_ack(const dock::Ack &ack);

	/* take_cue — сигнал дока: играет, если стример не выключил сигналы. */
	void take_cue(const dock::Cue &cue);

	/* link_state — сокет устройства поднялся или пропал. */
	void link_state(LinkState state);

	/* unpaired — устройство отвязано или не привязано: секции уходят, доки остаются. */
	void unpaired();

	/* waiting — устройство привязано, вида ещё нет. */
	void waiting();

	/* web_dock — сервер прислал адрес веб-дока: родного дока у этой комнаты нет. */
	void web_dock();

	/* show_streams — строки выходов своей секцией в доке `dock::OWN_DOCK`; пусто — убрать; из любого потока. */
	void show_streams(std::vector<dock::OwnLine> lines);

	/* shut — OBS выходит: часы и очередь `post` уходят, дальше всё молчит. */
	void shut();

private:
	void press(const dock::Button &button);
	void toggle(const std::string &id, bool on, bool local);
	void send(const dock::Pressed &pressed);
	void show_failure(const dock::Failure &failure);
	void show_error(const std::string &element, const QString &text);
	void wake();
	void schedule();
	void refresh();
	void sound(Clock::time_point now);
	QString alarm_text(Clock::time_point now) const;
	void show_notes(const char *key);
	ViewPanel *panel_of(const std::string &dock_id) const;
	QDockWidget *obs_dock(const std::string &dock_id) const;
	std::optional<std::vector<dock::NamedValue>> values_of(const dock::Button &button);

	NativeOptions options;
	QObject *anchor = nullptr;
	QTimer *tick = nullptr;
	QTimer *alarm_timer = nullptr;
	std::map<std::string, QPointer<ViewPanel>> panels;
	std::vector<dock::DockInfo> docks;
	std::vector<dock::DockInfo> remembered;
	dock::View view;
	bool has_view = false;
	dock::Actions actions;
	dock::Arming arming;
	dock::ServerClock clock;
	dock::ServerAlarm server;
	QString data_time;
	bool cues = true;
	bool on_web = false;     // сервер отдал этой комнате веб-док: о сервере звучит он
	float hub_volume = 1.0F; // громкость `dock-hub` из последнего сигнала сервера
	long long cues_heard = 0;
};

} // namespace overlay
