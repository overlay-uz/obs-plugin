/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <optional>
#include <string>

#include "backoff.hpp"

namespace overlay::clip {

const Clock::duration TAIL_AFTER = std::chrono::seconds(5); // буфер моложе хвоста не пишет
const Clock::duration TAIL_LIMIT = std::chrono::seconds(5); // столько хвост держит буфер после конца эфира

/* AirMoment — миг основного эфира: вот-вот начнётся, начался, кончается, кончился. */
enum class AirMoment { Starting, Started, Stopping, Stopped };

/* Failure — почему буфер не идёт: нет такого выхода, нет кодировщика, не стартовал, встал сам. */
enum class Failure { Output, Encoder, Start, Stopped };

/* Step — что сделать с выходом: ничего, завести, написать хвост или погасить. */
enum class Step { None, Start, WriteTail, Stop };

/*
 * BufferPlan — когда буфер идёт: открыт флаг, сервер просил, OBS в эфире; и порядок конца эфира с хвостом.
 *
 * Заметки:
 * - Сбой держится до следующего старта эфира или до `off` → `on`: повторное `on` упавший выход не дёргает.
 * - Хвост ждёт запись, что уже идёт, но весь конец эфира укладывается в `TAIL_LIMIT`: дольше держать кодировщик
 *   нельзя, стример уже вправе менять настройки видео.
 */
class BufferPlan {
public:
	Step take_flag(bool open);
	Step take_wanted(bool on);
	Step take_air(AirMoment moment, Clock::time_point now);

	/* take_exit — OBS выходит: погасить всё и больше не заводить. */
	Step take_exit();

	/* started — выход пошёл. */
	void started(Clock::time_point now);

	/* failed — выход не завёлся или встал сам. */
	void failed(Failure why);

	/* writing — идёт ли запись буфера; кончилась — может быть пора хвосту или стопу. */
	Step writing(bool now_writing);

	/* tick — срок хвоста вышел. */
	Step tick(Clock::time_point now);

	/* ended — выход погашен; новый эфир уже идёт — завести снова. */
	Step ended();

	/* running — буфер держит эфир: из него можно сохранить. */
	bool running() const;

	/* tailing — эфир кончился, хвост ещё пишется. */
	bool tailing() const;

	const char *word() const;
	const char *reason() const;

private:
	enum class Phase { Idle, Running, Tail, Ending };

	Step converge();
	Step end_air(Clock::time_point now);
	Step stop();

	Phase phase = Phase::Idle;
	bool open = false;
	bool wanted = false;
	bool on_air = false;
	bool exiting = false;
	bool busy = false;       // запись буфера идёт
	bool tail_asked = false; // запись хвоста заказана
	std::optional<Failure> failure;
	Clock::time_point since;    // когда выход пошёл
	Clock::time_point deadline; // до какого мига ждать хвост
};

} // namespace overlay::clip
