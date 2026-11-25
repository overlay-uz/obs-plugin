/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "backoff.hpp"
#include "dock_view.hpp"

namespace overlay::dock {

const Milliseconds ACK_DEADLINE = Milliseconds(12000); // дольше срока команды на сервере (10 с), как у страниц
const Milliseconds SETTLE_TIME = Milliseconds(1000);   // после «да» кнопка ждёт новый вид не дольше этого

/* NamedValue — значение поля `number`, которое кнопка шлёт в `values`; пусто — `null`. */
struct NamedValue {
	std::string id;
	std::optional<long long> value;
};

/* Pressed — что нажато: элемент или кнопка и то, что уходит с нажатием. */
struct Pressed {
	std::string element;
	std::string arg;
	std::optional<bool> on;
	std::optional<long long> value;
	std::vector<NamedValue> values;
};

/* Failure — действие кончилось отказом или без ответа: под какой кнопкой и что сказать. */
struct Failure {
	std::string element;
	std::string error; // слова сервера; пусто — ответа не было
	bool new_life = false;
};

/* Answered — ответ на действие: чьё оно и чем кончилось. */
struct Answered {
	std::string element;
	bool ok = false;
	std::string error;
};

/* Ack — разобранный `OverlayDockAck`. */
struct Ack {
	std::string once;
	bool ok = false;
	std::string error;
};

/* parse_ack — данные `OverlayDockAck`; кривые — пусто. */
std::optional<Ack> parse_ack(const std::string &data);

/* Cue — разобранный `OverlayDockCue`: какой сигнал и его громкость, 0..1. */
struct Cue {
	std::string name;
	float volume = 1.0F;
};

/*
 * parse_cue — данные `OverlayDockCue`: `dock-hub` или `dock-health` и громкость; другое — пусто.
 *
 * Заметки:
 * - Нет `volume` — полная: так шлёт сервер без громкости в сигнале. Громкость не числом или вне 0..1 —
 *   кривой кадр.
 */
std::optional<Cue> parse_cue(const std::string &data);

/*
 * Actions — нажатия родного дока, отправленные серверу и ждущие ответа.
 *
 * Заметки:
 * - Кнопка заперта до ответа и до следующего вида: «да» без нового вида отпирает её через
 *   секунду, отказ — сразу (CLAUDE.md «Don't flip a dock control before the server acks it»).
 * - После переподключения неотвеченное уходит снова с тем же `once` только в ту же жизнь
 *   комнаты; в новой жизни оно проваливается со строкой под секцией (CLAUDE.md «Once»).
 * - В журнал не идёт ни `arg`, ни значения: только счёт.
 *
 * Подробно: книга overlay.uz о плагине «Родной док»
 */
class Actions {
public:
	/* Actions — `make_once` даёт новый ключ действия. */
	explicit Actions(std::function<std::string()> make_once);

	/* send — данные `PluginDockAction` для нажатия по виду `view`. */
	std::string send(const Pressed &pressed, const View &view, Clock::time_point now);

	/* ack — ответ сервера; незнакомый `once` — пусто. */
	std::optional<Answered> ack(const Ack &answer, Clock::time_point now);

	/* linked — связь поднялась заново: что ждёт ответа, ждёт и первого вида. */
	void linked();

	/* ViewOutcome — что делать после нового вида: послать снова и провалить. */
	struct ViewOutcome {
		std::vector<std::string> resend;
		std::vector<Failure> failed;
	};

	/* viewed — пришёл вид. */
	ViewOutcome viewed(const View &view);

	/* expire — действия без ответа дольше 12 с проваливаются. */
	std::vector<Failure> expire(Clock::time_point now);

	/* locked — кнопка `element` заперта. */
	bool locked(const std::string &element, Clock::time_point now) const;

	/* next — когда спросить `expire` или `locked` снова; ждать нечего — пусто. */
	std::optional<Clock::time_point> next() const;

	/* clear — устройство отвязано или вид убран: ждать больше нечего. */
	void clear();

	/* waiting — сколько действий ждёт ответа. */
	size_t waiting() const;

private:
	struct Entry {
		std::string once;
		std::string life;
		long long rev = 0;
		std::string element;
		std::string data;
		Clock::time_point sent;
		long long epoch = 0;
		bool acked = false;
		Clock::time_point acked_at;
		bool settled = false;
	};

	void prune(Clock::time_point now);

	std::function<std::string()> make_once;
	std::vector<Entry> entries;
	long long epoch = 0;
	std::string life;
	long long rev = 0;
};

} // namespace overlay::dock
