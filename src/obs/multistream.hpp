/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include <obs.h>

#include "../core/local_targets.hpp"
#include "../core/multistream_plan.hpp"
#include "../core/target_holds.hpp"
#include "multistream_output.hpp"
#include "store.hpp"

namespace overlay {

/* MultistreamOptions — кому сказать о перемене и где взять видео вертикали. */
struct MultistreamOptions {
	std::function<void()> changed;             // из любого потока: состояние целей сменилось
	std::function<local::MainKind()> main;     // сервис основного эфира: цель на его площадке не стартует
	std::function<video_t *()> vertical_video; // из потока интерфейса; пусто — холста вертикали нет
	std::function<RoomFlags()> flags;          // флаги комнаты: `multistream` и площадки тарифа
	std::function<RoomLinks()> links;          // площадки, привязанные в панели: без привязки цель не стартует
	std::function<video_t *()> youtube_video;  // из потока интерфейса: видео холста своей картинки; пусто — нет
	std::function<bool()> own_picture_open;    // комната открыла `youtube-canvas`
	std::function<bool()> main_hardware;       // основной кодировщик — видеокарта (или ещё неизвестен)
};

/*
 * Multistream — наши выходы на площадки, что стример завёл в окне плагина: старт и стоп с основным
 * эфиром, без слова сервера.
 *
 * Заметки:
 * - Ключ открывается из печати DPAPI только на миг старта и уходит в частный сервис OBS; на сервер идёт
 *   только состояние (`local::state_data`).
 * - Плагин гасит цели сам: конец эфира, смена профиля или коллекции, выход из OBS. В эфире цели не
 *   меняются: окно только смотрит.
 * - Сигнал выхода зовётся из потока libobs: отпустить выход изнутри сигнала нельзя, поэтому это
 *   делает задача потока интерфейса, а замок не держится, пока зовётся libobs.
 */
class Multistream {
public:
	explicit Multistream(Store &store);
	~Multistream();

	/* start — запомнить, кому говорить; из потока интерфейса. */
	void start(MultistreamOptions options);

	/* take_air — событие основного эфира: `Started` стартует включённые цели, конец гасит все. */
	void take_air(multistream::AirEvent event);

	/* save — цель из окна: новая (`id` пуст) или правка; отказ или заметка окну (`SaveAnswer`). Поток интерфейса. */
	SaveAnswer save(const std::string &id, const local::TargetForm &form);

	/*
	 * remove — удалить цель, только вне эфира. Поток интерфейса.
	 *
	 * Заметки:
	 * - Выход удалённой или выключенной цели, что ещё соединяется с прошлого эфира, правка не трогает: `stop_late`
	 *   гасит его, как только он соединится.
	 */
	void remove(const std::string &id);

	/* targets — цели из настроек. */
	std::vector<local::StoredTarget> targets();

	/* rows — цели с жизнью их выходов: для `OverlayMultistreamState`. */
	std::vector<local::Row> rows();

	/* stop_all — погасить все цели; `now` — сразу и отпустить (выход из OBS). */
	void stop_all(bool now);

	/* air — основной эфир, каким плагин его ведёт: от `STREAMING_STARTED` до `STOPPING`; из любого потока. */
	bool air() const;

	/* on_air — идёт ли основной эфир: окно тогда только смотрит. */
	bool on_air();

	/* going_on — идёт ли наш выход на этом холсте. */
	bool going_on(stream::Canvas canvas);

	/* stop_canvas — погасить цели холста: холст вертикали удалён. */
	void stop_canvas(stream::Canvas canvas);

	/* tick — кбит/с идущих целей, не чаще раза в 10 с на цель. */
	void tick();

	/* Running — наша цель в OBS; поля, кроме `output`, — под замком. */
	struct Running {
		Multistream *owner = nullptr;
		std::string id;
		std::string name;
		stream::Canvas canvas = stream::Canvas::Main;
		Output output;
		multistream::State state = multistream::State::Starting;
		multistream::KbpsMeter meter;
		int kbps = -1;
		bool own = false;     // идёт со своей картинки YouTube на своём кодировщике
		bool delayed = false; // выход с задержкой OBS
		bool asked = false;   // плагин сам велел ей остановиться: конец эфира, смена профиля
		bool again = false;   // новый эфир застал её в соединении прошлого: остановится и стартует снова
	};

	/* on_signal — сигнал выхода цели из потока libobs. */
	void on_signal(Running *running, multistream::Signal signal, int code);

	/* release_stopped — отпустить остановленный выход; из задачи потока интерфейса. */
	void release_stopped(Running *running);

	/*
	 * stop_late — погасить выход, что соединился после «стоп» (`multistream::stops_late`); из задачи потока
	 * интерфейса: сам сигнал приходит из потока соединения, а тот остановка ждёт.
	 *
	 * Заметки:
	 * - Силой: обычный стоп RTMP ждёт следующего пакета, а общий кодировщик кончился вместе с эфиром, и пакета нет.
	 *   Соединение уже позади, поэтому сила здесь не ждёт.
	 */
	void stop_late(Running *late);

	/*
	 * going_own — держит ли холст цель своей картинки: от старта до `release_stopped`, ведь libobs отпускает
	 * кодировщик позже сигнала `stop`. Холст тогда не пересоздаётся.
	 */
	bool going_own();

private:
	/* PictureNote — чем кончилась своя картинка цели в этом эфире. */
	struct PictureNote {
		youtube::Picture picture = youtube::Picture::None;
		youtube::Refusal refusal = youtube::Refusal::None;
	};

	void start_stored(const local::StoredTarget &target, StartWay way);
	HoldFacts hold_facts();
	multistream::Result start_one(const stream::Target &target);
	Encoders encoders_for(const stream::Target &target, video_t *canvas_video);
	multistream::Result start_shared(const stream::Target &target);
	void restart_shared(const std::string &id);
	void note_picture(const std::string &id, PictureNote note);
	void picture_live(const local::StoredTarget &target, local::Live &live);
	void leave_connecting();
	void start_again(const std::string &id);
	std::vector<std::unique_ptr<Running>> take(const std::function<bool(const Running &running)> &which);
	void note_code(const std::string &id, int code);
	void note_code_unless_known(const std::string &id, int code);
	void forget_code(const std::string &id);
	void start_on_air();
	void tell();

	Store &store;
	MultistreamOptions options;
	std::mutex mutex;
	std::map<std::string, std::unique_ptr<Running>> running;
	std::map<std::string, int> codes;                 // код `OBS_OUTPUT_*` последнего отказа или падения цели
	std::map<std::string, PictureNote> picture_notes; // своя картинка цели в этом эфире
	std::atomic<bool> air_open{false};                // основной эфир: от `STREAMING_STARTED` до `STOPPING`
	std::atomic<bool> exiting{false};                 // OBS выходит: новых выходов нет
	std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>>(true); // для задач в очереди
};

} // namespace overlay
