/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <optional>
#include <string>
#include <vector>

#include "backoff.hpp"

namespace overlay::clip {

/* STATE_EVENT — своё событие плагина: буфер, сырые и клипы, всегда целиком. */
const char *const STATE_EVENT = "OverlayClipsState";

const Clock::duration STATE_PERIOD = std::chrono::milliseconds(200); // не чаще 5 раз в секунду

/* RawItem — сырой файл в событии; `ago` — сколько назад был его последний кадр. */
struct RawItem {
	std::string id;
	std::string state;
	long long ago = 0;
	long long ms = 0;
	long long bytes = 0;
};

/* ClipItem — готовый клип в событии; `reason` — только у `failed`. */
struct ClipItem {
	std::string id;
	std::string state;
	std::string reason;
	long long ms = 0;
	long long bytes = 0;
};

/* State — всё событие; пустой `reason` уходит как null. */
struct State {
	std::string buffer = "off";
	std::string reason;
	std::vector<RawItem> raws;
	std::vector<ClipItem> clips;
};

/* state_data — данные события. */
std::string state_data(const State &state);

/*
 * clean_state — данные события только из его полей и слов; кривые — пусто.
 *
 * Заметки:
 * - Пути, имени файла и текста ошибки OBS в событии нет и не может появиться: незнакомое поле выпадает, а
 *   незнакомое слово или кривой id бросает событие целиком.
 */
std::string clean_state(const std::string &data);

/*
 * Pace — темп события: первое сразу, дальше не чаще `STATE_PERIOD`, и последнее не теряется.
 *
 * Заметки:
 * - Событие собирается в миг отправки, поэтому ждёт не текст, а просьба: `ago` в нём всегда свежий.
 */
class Pace {
public:
	/* ask — состояние сменилось: через сколько его слать (0 — сейчас); пусто — отправка уже назначена. */
	std::optional<Clock::duration> ask(Clock::time_point now);

	/* due — назначенное время пришло: слать сейчас. */
	void due(Clock::time_point now);

private:
	std::optional<Clock::time_point> last;
	bool waiting = false;
};

} // namespace overlay::clip
