/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <memory>
#include <mutex>
#include <string>

#include <QPointer>

#include <obs-frontend-api.h>

#include "../core/clip_state.hpp"
#include "../core/cover_state.hpp"
#include "../core/dock_view.hpp"
#include "../core/events.hpp"
#include "../core/latest.hpp"
#include "../core/limits.hpp"
#include "clips.hpp"
#include "cover_watch.hpp"
#include "cues.hpp"
#include "dock.hpp"
#include "dock_native.hpp"
#include "link.hpp"
#include "look_parts.hpp"
#include "meter.hpp"
#include "moves.hpp"
#include "pairing.hpp"
#include "roads.hpp"
#include "scene_hold.hpp"
#include "store.hpp"
#include "streams.hpp"
#include "worker.hpp"

namespace overlay {

/* say_line — строка в журнал OBS. */
void say_line(const std::string &line);

/*
 * App — плагин целиком: настройки, связь, поток запросов, привязка, измеритель и доки.
 *
 * Заметки:
 * - Связь звонит только после `FINISHED_LOADING`: тогда первый круг запросов не уходит в 901, а
 *   OBS уже вернул раскладку доков, и первый показ родных доков её не ломает.
 * - К выходу из OBS (`EXIT`) всё останавливается раньше, чем окна и CEF начнут исчезать.
 * - Источников и сцен стримера плагин не трогает: это автонастройка, отдельный запрос. Свой скрытый
 *   источник сигналов дока (`Cues`) в сцены не входит.
 */
class App {
public:
	/* load — настройки и подписка на события интерфейса OBS. */
	void load();

	/* post_load — obs-websocket и obs-browser уже загружены: док, события, измеритель. */
	void post_load();

	/* unload — OBS выгружает плагин. */
	void unload();

private:
	void take_server();
	void take_late_settings(enum obs_frontend_event event);
	void finished_loading();
	void shut_down();
	void add_dock();
	void add_native_docks();
	dock::DockHandlers native_handlers();
	void start_link(const std::string &token);
	void press_pair();
	void cancel_pair();
	void on_paired(const std::string &token);
	void on_revoked();
	void on_event(const char *type, const char *data);
	void follow_moves();
	std::string hello();
	Answer run_own(const std::string &type, const std::string &data);

	static void on_frontend_event(enum obs_frontend_event event, void *param);

	Store store;
	Link link;
	Worker worker;
	Roads roads{say_line};
	Pairing pairing;
	Meter meter;
	SceneMoves moves{[this](const std::string &data) {
		on_event(MOVED_EVENT, data.c_str());
	}};
	CoverWatch cover{[this](const std::string &data) {
		on_event(cover::STATE_EVENT, data.c_str());
	}};
	Cues cues;
	Streams streams{store};
	LookParts looks{store};
	Clips clips{store, [this](const std::string &data) {
			    on_event(clip::STATE_EVENT, data.c_str());
		    }};
	SceneHold scene_hold;
	QPointer<DockPanel> dock;
	NativeDocks native;
	LatestSlot<dock::View> next_view; // вид, который ещё не нарисован: только самый новый
	AppOrigin origin;
	std::unique_ptr<Limits> limits;
	std::mutex filter_mutex;
	std::unique_ptr<EventFilter> filter;
	int panel = 0;
	bool shut = false;
	bool device_paired = false;  // только поток интерфейса: запрос, ещё идущий к 4002, дока не вернёт
	bool pairing_wanted = false; // только поток интерфейса: отмена отсекает кадры, уже идущие к нему
};

} // namespace overlay
