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
#include "multistream_output.hpp"
#include "store.hpp"

namespace overlay {

/* MultistreamOptions — кому сказать о перемене и где взять видео вертикали. */
struct MultistreamOptions {
	std::function<void()> changed;             // из любого потока: состояние целей сменилось
	std::function<local::MainKind()> main;     // сервис основного эфира: цель на его площадке не стартует
	std::function<video_t *()> vertical_video; // из потока интерфейса; пусто — холста вертикали нет
	std::function<bool()> allowed;             // комната открыла `multistream`: иначе цели не стартуют
	std::function<RoomLinks()> links;          // площадки, привязанные в панели: без привязки цель не стартует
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

	/* save — цель из окна: новая (`id` пуст) или правка; ключ слова отказа или пусто. Поток интерфейса. */
	std::string save(const std::string &id, const local::TargetForm &form);

	/* remove — удалить цель; идущая гаснет. Поток интерфейса. */
	void remove(const std::string &id);

	/* targets — цели из настроек. */
	std::vector<local::StoredTarget> targets();

	/* rows — цели с жизнью их выходов: для `OverlayMultistreamState`. */
	std::vector<local::Row> rows();

	/* stop_all — погасить все цели; `now` — сразу и отпустить (выход из OBS). */
	void stop_all(bool now);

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
	};

	/* on_signal — сигнал выхода цели из потока libobs. */
	void on_signal(Running *running, multistream::Signal signal, int code);

	/* release_stopped — отпустить остановленный выход; из задачи потока интерфейса. */
	void release_stopped(Running *running);

private:
	void start_stored(const local::StoredTarget &target);
	multistream::Result start_one(const stream::Target &target);
	void stop_one(const std::string &id);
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
	std::map<std::string, int> codes;  // код `OBS_OUTPUT_*` последнего отказа или падения цели
	std::atomic<bool> air_open{false}; // основной эфир: от `STREAMING_STARTED` до `STOPPING`
	std::atomic<bool> exiting{false};  // OBS выходит: новых выходов нет
	std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>>(true); // для задач в очереди
};

} // namespace overlay
