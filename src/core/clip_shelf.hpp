/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <chrono>
#include <deque>
#include <optional>
#include <string>
#include <vector>

#include "backoff.hpp"
#include "clip_index.hpp"
#include "clip_requests.hpp"
#include "clip_state.hpp"

namespace overlay::clip {

const size_t RAWS_LIMIT = 8;                                  // хвосты сверх счёта
const Clock::duration SAVE_GAP = std::chrono::seconds(30);    // между сохранениями
const Clock::duration WRITE_LIMIT = std::chrono::seconds(30); // дольше запись не ждут: о неудаче OBS молчит
const long long RAWS_BYTES_LIMIT = 2LL * 1024 * 1024 * 1024;  // всех сырых вместе
const long long FREE_BYTES_FLOOR = 5LL * 1024 * 1024 * 1024;  // столько диска остаётся стримеру
const int BUFFER_MB = 512;                                    // 120 с на 30 Мбит/с: выше битрейт — короче буфер
const long long BUFFER_BYTES = BUFFER_MB * 1024LL * 1024;     // тяжелее буфера сырой не бывает
const long long RAW_LIFE_MS = 7LL * 24 * 60 * 60 * 1000;      // срок сырого
const long long CLOCK_BACK_MS = 24LL * 60 * 60 * 1000;        // «из будущего» дальше суток — часы ПК правили

const size_t CUTS_LIMIT = 50;                                  // столько новых клипов за `CUTS_PERIOD`
const std::chrono::hours CUTS_PERIOD = std::chrono::hours(24); // темп новых клипов: готовые плагин не удаляет

/* Moment — миг двумя часами: монотонными и настенными. */
struct Moment {
	Clock::time_point steady;
	long long wall_ms = 0;
};

/* FileFacts — что вышло из записи или резки; `reason` пуст — файл готов. */
struct FileFacts {
	std::string reason;
	std::string path; // только у клипа
	long long ms = 0;
	long long bytes = 0;
};

/* is_old — срок сырого вышел: неделя с последнего кадра или «из будущего» больше суток. */
bool is_old(long long end_wall_ms, long long wall_ms);

/*
 * Shelf — полка сырых и список готовых клипов: сколько, как часто, какого возраста и что ответить серверу.
 *
 * Заметки:
 * - Файлов полка не трогает: она говорит, какие сырые удалить, а удаляет поток файлов.
 * - До `load` полка отвечает «занято»: чего она не прочла, того не судит.
 * - Сырой этой жизни OBS считает `ago` монотонными часами, прошлой — настенными.
 */
class Shelf {
public:
	/*
	 * load — индекс прочитан; в ответ — id сырых, что сервер успел бросить до этого.
	 *
	 * Заметки:
	 * - Недописанный (`ready` ложно) не прочитался и при запуске: он остаётся в индексе и уходит по сроку, а сервер
	 *   о нём не слышит.
	 */
	std::vector<std::string> load(const Index &index);
	bool loaded() const;

	/* SaveAsk — просьба сохранить: id, идёт ли буфер и сколько свободно на диске сырых. */
	struct SaveAsk {
		std::string id;
		bool running = false;
		long long free_bytes = 0;
	};

	/* take_save — слово ответа; `taken` — сырой уже на полке и пишется; известный id второго файла не заводит. */
	std::string take_save(const SaveAsk &ask, const Moment &now);

	/* knows_raw — есть ли такой сырой: повтор просьбы записи не заказывает. */
	bool knows_raw(const std::string &id) const;

	/* take_tail — хвост эфира: его id или пусто, если на диске нет места или полка уже тяжелее предела. */
	std::string take_tail(long long free_bytes, const Moment &now);

	/* writing — id сырого, что пишется сейчас (и брошенного на ходу); нет — пусто. */
	std::string writing() const;

	/* overdue — id сырого, чья запись молчит дольше `WRITE_LIMIT`; нет — пусто. */
	std::string overdue(const Moment &now) const;

	/* put_raw — запись кончилась; истина — файл надо удалить: он не вышел или его уже бросили. */
	bool put_raw(const std::string &id, const FileFacts &facts);

	/* drop, drop_all, expire — сырых больше нет; в ответ — чьи файлы удалить. */
	std::vector<std::string> drop(const std::vector<std::string> &ids);
	std::vector<std::string> drop_all();
	std::vector<std::string> expire(const Moment &now);

	/* take_cut — слово ответа на резку, пустое — сверх темпа; `fresh` — резку надо начать, а не повторить ответ. */
	struct CutWord {
		std::string word;
		bool fresh = false;
		long long start_wall_ms = 0; // когда начался вырезаемый момент
	};
	CutWord take_cut(const CutAsk &ask, long long free_bytes, Clock::time_point now);

	/* put_clip — резка кончилась. */
	void put_clip(const std::string &id, const FileFacts &facts);

	/* ClipLook — взгляд на файлы клипов: о чьих спросили и чьи на месте. */
	struct ClipLook {
		std::vector<std::string> asked;
		std::vector<std::string> present;
	};

	/* see_clips — чьего файла нет, тот `gone`, вернулся — снова `ready`; истина — что-то сменилось. */
	bool see_clips(const ClipLook &look);

	/* fill — сырые и клипы в событие. */
	void fill(State &state, const Moment &now) const;

	/* told — событие ушло: неудачный сырой назван и забыт. */
	void told();

	/* index — что пережить закрытию OBS. */
	Index index() const;

private:
	struct Raw {
		RawRow row;
		std::optional<Clock::time_point> end; // конец по монотонным часам: сырой этой жизни OBS
		std::string state;                    // writing, ready, failed; unread — не проверен
	};

	struct Clip {
		ClipRow row;
		std::string state; // cutting, ready, failed, gone
		std::string reason;
	};

	/* Weight — сколько весят сырые, о которых знает сервер: все вместе и самый тяжёлый. */
	struct Weight {
		long long total = 0;
		long long heaviest = 0;
	};

	std::string put_writing(const std::string &id, const Moment &now);
	Weight weigh() const;
	bool has_space(long long free_bytes, long long raw_bytes) const;
	bool over_pace(Clock::time_point now);

	std::vector<Raw> raws;              // новые первыми
	std::vector<Clip> clips;            // новые первыми
	std::vector<std::string> early;     // брошены до `load`
	std::string dropped_writing;        // брошен, пока писался: файл уйдёт после записи
	std::deque<Clock::time_point> cuts; // начатые резки этой жизни OBS не старше `CUTS_PERIOD`
	std::optional<Clock::time_point> last_save;
	Clock::time_point write_began; // когда заказана запись, что идёт сейчас
	bool ready = false;
};

} // namespace overlay::clip
