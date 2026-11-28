/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "backoff.hpp"

namespace overlay::multistream {

/*
 * План мультистрима без OBS: что ответить на старт цели, чей кодировщик она берёт, в каком она
 * состоянии и что из этого уходит на сервер.
 *
 * Заметки:
 * - Цель стартует, только если она не идёт, холст есть и площадка примет кодек: всё это решается
 *   здесь до первого вызова libobs.
 * - На сервер уходят только id, слово состояния, код `OBS_OUTPUT_*` и кбит/с (`local::state_data`):
 *   текста ошибки OBS нет, в нём бывает адрес.
 */

/* Result — итог старта одной цели. */
enum class Result { Started, Already, Codec, Canvas, Failed };

/* result_word — `started`, `already`, `codec`, `canvas` или `failed`: для журнала OBS. */
const char *result_word(Result result);

/* StepFacts — что известно о цели до старта; `codec_fits` — о кодировщике, который она возьмёт. */
struct StepFacts {
	bool running = false;
	bool canvas_ready = true;
	bool codec_fits = true;
};

/* start_step — `Started` значит «стартовать»; иное — ответ без вызова OBS. */
Result start_step(const StepFacts &facts);

/* PickKind — чей видеокодировщик берёт цель. */
enum class PickKind { Track, Own, None };

/* Pick — выбор кодировщика: дорожка выхода `index` или свой. */
struct Pick {
	PickKind kind = PickKind::None;
	size_t index = 0;
};

/*
 * PickFacts — видео каждой дорожки основного выхода (`obs_encoder_video`, пусто — дорожки нет) и
 * видео холста цели.
 */
struct PickFacts {
	std::vector<const void *> tracks;
	const void *canvas_video = nullptr;
	bool vertical = false;
};

/*
 * pick_encoder — дорожка того же видео; для основного холста без такой — дорожка 0, для вертикали —
 * свой кодировщик.
 *
 * Заметки:
 * - Дорожка вертикали есть, когда идёт двойной формат: улучшенное вещание кодирует наш холст само, и
 *   второй кодировки не нужно (как в Aitum Vertical).
 */
Pick pick_encoder(const PickFacts &facts);

const int OWN_BITRATE_CAP = 6000; // кбит/с своего кодировщика вертикали

/* own_bitrate — битрейт своего кодировщика: меньший из основного и 6000; основного нет — 6000. */
int own_bitrate(int main_kbps);

/* State — состояние цели на проводе. */
enum class State { Starting, Live, Reconnecting, Stopped, Failed };

/* Signal — сигнал выхода libobs. */
enum class Signal { Start, Stop, Reconnect, ReconnectSuccess };

/* next_state — состояние после сигнала; `stop` с кодом 0 — `stopped`, с другим — `failed`. */
State next_state(Signal signal, int code);

/* AirEvent — событие основного эфира OBS: `STREAMING_STARTED`, `…_STOPPING`, `…_STOPPED`. */
enum class AirEvent { Started, Stopping, Stopped };

/*
 * air_open_after — можно ли стартовать цели после события эфира: от `Stopping` до следующего `Started`
 * — нельзя.
 *
 * Заметки:
 * - `obs_frontend_streaming_active` истинно и в задержке остановки: ему одному старт не верит.
 */
bool air_open_after(AirEvent event);

/*
 * stops_targets — гасит ли событие наши цели.
 *
 * Заметки:
 * - Эфир, что упал сам (обрыв, кончились попытки, сбой кодировщика), шлёт только `Stopped`, без
 *   `Stopping`: цели гаснут и на нём.
 */
bool stops_targets(AirEvent event);

/* is_going — цель идёт или пытается: повторный старт отвечает `already`. */
bool is_going(State state);

const Clock::duration KBPS_PERIOD = std::chrono::seconds(10);

/* KbpsMeter — кбит/с цели по байтам выхода, не чаще раза в 10 с. */
class KbpsMeter {
public:
	/* sample — байты выхода сейчас; `-1` — рано, первое касание только запоминает. */
	int sample(uint64_t bytes, Clock::time_point now);

private:
	bool started = false;
	uint64_t last_bytes = 0;
	Clock::time_point last_at;
};

/* Output — наш выход для строки «Идёт также на»: имя из разбора плагина, холст и состояние. */
struct Output {
	std::string name;
	bool vertical = false;
	State state = State::Starting;
};

/*
 * also_line — «YouTube 16:9, YouTube 9:16, live.example 16:9»: только выходы, что сейчас шлют (`live`),
 * каждый со своим холстом, без повторов, в порядке прихода.
 *
 * Заметки:
 * - Строка — из состояния выходов самого плагина, не из слов сервера: стример видит, куда уходит его
 *   видео. Цель, что стартует, переподключается или погашена, в ней не стоит.
 */
std::string also_line(const std::vector<Output> &outputs);

} // namespace overlay::multistream
