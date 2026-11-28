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

#include "../core/dispatch.hpp"
#include "../core/multistream_plan.hpp"
#include "../core/stream_requests.hpp"
#include "multistream_output.hpp"
#include "target_keys.hpp"

namespace overlay {

/* MultistreamOptions — куда говорить о целях и где взять видео вертикали. */
struct MultistreamOptions {
	std::function<void(const char *type, const std::string &data)> event; // через фильтр событий к серверу
	std::function<void(const std::string &line)> also;                    // строка «Идёт также на: …»
	std::function<video_t *()> vertical_video; // из потока интерфейса; пусто — холста вертикали нет
};

/*
 * Multistream — наши выходы на площадки мультистрима: старт по слову сервера, стоп сам.
 *
 * Заметки:
 * - Цель стартует только с отпечатком, который стример разрешил в окне плагина, и только при идущем
 *   основном эфире: кодировщики общие с ним.
 * - Плагин гасит цели сам, не спрашивая сервер: конец эфира, смена профиля или коллекции, выход из
 *   OBS и отвязка (4002). Обрыв связи цели не гасит.
 * - Сигнал выхода зовётся из потока libobs: отпустить выход изнутри сигнала нельзя, поэтому это
 *   делает задача потока интерфейса, а замок не держится, пока зовётся libobs.
 */
class Multistream {
public:
	explicit Multistream(Store &store);
	~Multistream();

	/* start — запомнить, куда говорить; из потока интерфейса, до первого запроса. */
	void start(MultistreamOptions options);

	/* handlers — обработчики своих запросов мультистрима для потока запросов. */
	stream::StreamHandlers handlers();

	/* take_air — событие основного эфира: открывает или закрывает старт, гасит цели. */
	void take_air(multistream::AirEvent event);

	/* stop_all — погасить все цели; `now` — сразу и отпустить (выход из OBS). */
	void stop_all(bool now);

	/* forget_all — устройство отвязано: забыть все разрешения и погасить цели. */
	void forget_all();

	/* stop_canvas — погасить цели холста: холст вертикали удалён. */
	void stop_canvas(stream::Canvas canvas);

	/* tick — кбит/с идущих целей, не чаще раза в 10 с на цель. */
	void tick();

	/* tell_state — состояние всех целей серверу: после hello. */
	void tell_state();

	/* Running — наша цель в OBS; поля, кроме `output`, — под замком. */
	struct Running {
		Multistream *owner = nullptr;
		std::string id;
		std::string name;
		stream::Canvas canvas = stream::Canvas::Main;
		Output output;
		multistream::State state = multistream::State::Starting;
		multistream::KbpsMeter meter;
	};

	/* on_signal — сигнал выхода цели из потока libobs. */
	void on_signal(Running *running, multistream::Signal signal, int code);

	/* release_stopped — отпустить остановленный выход; из задачи потока интерфейса. */
	void release_stopped(Running *running);

private:
	Answer confirm(const stream::Target &target);
	Answer start_targets(const std::vector<stream::Target> &targets);
	Answer start_here(const std::vector<stream::Target> &targets);
	Answer stop(const stream::Stop &stop);
	Answer forget(const stream::Target &target);
	multistream::Result start_one(const stream::Target &target);
	std::vector<std::unique_ptr<Running>> take(const std::function<bool(const Running &running)> &which);
	void tell(const Running &running, bool has_code, int code);
	void tell_also();

	TargetKeys keys;
	MultistreamOptions options;
	std::mutex mutex;
	std::map<std::string, std::unique_ptr<Running>> running;
	std::atomic<bool> asking{false};
	std::atomic<bool> air_open{false}; // старт целей: от `STREAMING_STARTED` до `STOPPING`
	std::atomic<bool> exiting{false};  // OBS выходит: новых выходов нет
	std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>>(true); // для задач в очереди
};

} // namespace overlay
