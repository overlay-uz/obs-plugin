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
 * - Цель стартует, только если она не идёт, её отпечаток разрешён в окне, холст есть и площадка
 *   примет кодек: всё это решается здесь до первого вызова libobs.
 * - На сервер уходят только id, слово состояния, код `OBS_OUTPUT_*` и кбит/с: текста ошибки OBS нет,
 *   в нём бывает адрес.
 */

/* Result — итог старта одной цели, слово ответа `OverlayMultistreamStart`. */
enum class Result { Started, Already, Unconfirmed, Codec, Canvas, Failed };

/* result_word — `started`, `already`, `unconfirmed`, `codec`, `canvas` или `failed`. */
const char *result_word(Result result);

/* StepFacts — что известно о цели до старта; `codec_fits` — о кодировщике, который она возьмёт. */
struct StepFacts {
	bool running = false;
	bool confirmed = false;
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

/* state_word — слово состояния на проводе. */
const char *state_word(State state);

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

/* Entry — строка `OverlayMultistreamState`: код и кбит/с — только когда есть (`has_*`). */
struct Entry {
	std::string id;
	State state = State::Starting;
	bool has_code = false;
	int code = 0;
	int kbps = -1;
};

/* state_data — данные `OverlayMultistreamState`: `{targets: [{id, state, code?, kbps?}]}`. */
std::string state_data(const std::vector<Entry> &entries);

/* confirmed_data — данные `OverlayMultistreamConfirmed`: `{id, confirmed}`. */
std::string confirmed_data(const std::string &id, bool confirmed);

/* Answered — ответ старта по одной цели. */
struct Answered {
	std::string id;
	Result result = Result::Failed;
};

/* start_answer — `{targets: [{id, result}]}`. */
std::string start_answer(const std::vector<Answered> &answers);

/* stop_answer — `{stopped: [id]}`. */
std::string stop_answer(const std::vector<std::string> &ids);

/*
 * clean_state, clean_confirmed — данные своих событий на пути к серверу: только `id`, `state`,
 * `code`, `kbps` и `confirmed` нужного вида; кривые — пусто, событие не уходит.
 */
std::string clean_state(const std::string &data);
std::string clean_confirmed(const std::string &data);

/* also_line — «YouTube, live.example»: имена идущих целей без повторов, в порядке прихода. */
std::string also_line(const std::vector<std::string> &names);

} // namespace overlay::multistream
