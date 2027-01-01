/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <chrono>
#include <cstddef>
#include <deque>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "backoff.hpp"
#include "dispatch.hpp"

namespace overlay::road {

/*
 * Дороги к сервисам донатов: сервер просит открыть TCP к месту из списка ниже и носит по нему байты; что в них, плагин
 * не знает — TLS говорят сервер и сервис.
 *
 * Заметки:
 * - Место — слово: хоста сервер не шлёт. Байты уходят, только когда приветствие TLS открыто назвало хост места
 *   (`judge_hello`).
 * - Поток запросов соединения не ждёт: ответ — «взято» или слово отказа, а итог — событием.
 */

const char *const OPEN_REQUEST = "OverlayRoadOpen";   // {road, place}
const char *const SEND_REQUEST = "OverlayRoadSend";   // {road, data}, data — base64
const char *const CLOSE_REQUEST = "OverlayRoadClose"; // {road}

const char *const OPENED_EVENT = "OverlayRoadOpened"; // {road}
const char *const DATA_EVENT = "OverlayRoadData";     // {road, data}
const char *const CLOSED_EVENT = "OverlayRoadClosed"; // {road, reason}

const size_t AT_ONCE = 6;                                       // дорог разом
const size_t OPENS_PER_MINUTE = 20;                             // открытий в минуту
const size_t CHUNK_BYTES = 32 * 1024;                           // байт в кадре до base64
const size_t WAITING_BYTES = 512 * 1024;                        // байт ждут места, что не читает; больше — `full`
const Clock::duration CONNECT_LIMIT = std::chrono::seconds(10); // поиск имени и соединение
const Clock::duration IDLE_LIMIT = std::chrono::minutes(3);     // столько без байта — `idle`
const int PORT = 443;                                           // другого порта у дорог нет

/* Слова отказа: `comment` кода 903. */
const char *const NO_PLACE = "place";
const char *const BAD_NUMBER = "number";
const char *const TOO_MANY = "many";
const char *const TOO_OFTEN = "often";
const char *const BAD_DATA = "data";
const char *const NO_ROAD = "gone";

/* Причины `CLOSED_EVENT`. */
const char *const NAME_UNKNOWN = "name";
const char *const UNREACHABLE = "unreachable";
const char *const TIMED_OUT = "timeout";
const char *const DONE = "done";
const char *const BROKEN = "broken";
const char *const IDLE = "idle";
const char *const FULL = "full";

/* host_of — хост места; пусто — такого места нет. */
std::string host_of(const std::string &place);

/* request_names — три имени: они же уходят в `PluginHello`. */
const std::vector<std::string> &request_names();

/* event_names — три события: они же в `events` у hello. */
const std::vector<std::string> &event_names();

bool is_road_request(const std::string &type);

/* Call — какую дорогу зовёт сервер: её номер и жизнь связи, из которой он просит. */
struct Call {
	long long road = 0;
	long long life = 0;
};

/* RoadHandlers — что плагин делает; аргументы разобраны, а решает `Book`. */
struct RoadHandlers {
	std::function<Answer(long long road, const std::string &place)> open;
	std::function<Answer(long long road, const std::string &bytes)> send;
	std::function<Answer(long long road)> close;
};

/* handle_request — запрос дорог → ответ; кривые аргументы — 903 словом. */
Answer handle_request(const std::string &type, const std::string &data, const RoadHandlers &handlers);

/* refused — отказ серверу: код 903 и слово. */
Answer refused(const char *word);

/* Start — дорога, которую потоку пора соединять: `id` не повторяется и после новой связи с сервером. */
struct Start {
	long long id = 0;
	std::string host;
};

/* Event — что сказать серверу. */
struct Event {
	std::string type;
	std::string data;
};

/* Note — строка журнала: место и что с дорогой к нему; байт в журнале нет. */
struct Note {
	std::string place;
	std::string word;
};

/*
 * Book — книга дорог одной жизни связи: пределы, порядок байт в обе стороны и что сказать серверу; сети не касается.
 *
 * Заметки:
 * - Не потокобезопасна: замок держит поток дорог (`obs/roads`), и под ним же её зовёт поток запросов.
 * - Сервер зовёт дорогу номером, который с новой связью начинается заново, а поток соединений — своим `id`: соединение
 *   прошлой связи не достанется дороге новой с тем же номером.
 * - С места читают, только пока прочитанному есть место (`wants_read`): медленная связь с сервером тормозит само место,
 *   и кадры связи не копятся.
 */
class Book {
public:
	/* open — просьба сервера: «взято» или слово отказа. */
	Answer open(const Call &call, const std::string &place, Clock::time_point now);

	/*
	 * send — байты сервера к месту, по порядку; не влезли — дорога закрыта `full`.
	 *
	 * Заметки:
	 * - Первые байты ждут здесь, пока приветствие TLS не придёт целиком и не назовёт хост места; иначе дорога закрыта
	 *   `data`, и место не получило ничего. Дальше приветствия книга не смотрит.
	 */
	Answer send(const Call &call, const std::string &bytes, Clock::time_point now);

	/* close — дорога серверу не нужна: о ней больше ни слова. */
	Answer close(const Call &call);

	/* starts — дороги, что пора соединять; каждая — один раз. */
	std::vector<Start> starts();

	/* connected, failed — чем кончилось соединение; `failed` и конец живой дороги — причина словом. */
	void connected(long long id, Clock::time_point now);
	void failed(long long id, const char *reason);

	/* wants_read — есть ли место для байт с места. */
	bool wants_read(long long id) const;

	/* heard — байты с места. */
	void heard(long long id, const std::string &bytes, Clock::time_point now);

	/* to_write, wrote — что место ещё не взяло и сколько взяло сейчас. */
	std::string to_write(long long id) const;
	void wrote(long long id, size_t bytes, Clock::time_point now);

	/* tick — сроки: соединение и приветствие, каждое не дольше `CONNECT_LIMIT`, и тишина не дольше `IDLE_LIMIT`. */
	void tick(Clock::time_point now);

	/* due — что сказать серверу сейчас, по порядку; байт — не больше `most_bytes`. */
	std::vector<Event> due(size_t most_bytes);

	/* notes — что случилось с дорогами с прошлого вопроса, для журнала. */
	std::vector<Note> notes();

	/* alive — есть ли ещё эта дорога: поток закрывает соединения тех, которых нет. */
	bool alive(long long id) const;

	/* end — жизнь связи `life` кончилась: дорог нет, а просьба, что её пережила, получит отказ. */
	void end(long long life);

	/* forget — дорог нет, номера начинаются заново, а счёт открытий в минуту — нет. */
	void forget();

private:
	/* Road — живая дорога или её последние слова: байты, что ещё не ушли серверу, и причина. */
	struct Road {
		std::string place;
		bool started = false;
		bool standing = false;
		bool said = false;       // `OPENED_EVENT` ушёл
		bool ours = false;       // приветствие TLS назвало хост места: байты идут к нему
		std::string out;         // к месту
		std::string in;          // серверу
		std::string over;        // причина конца; пусто — дорога есть
		Clock::time_point began; // открыта, затем соединена
		Clock::time_point moved; // соединена или последний байт
	};

	Road *living(long long id);
	const Road *living(long long id) const;
	size_t living_count() const;
	void finish(Road &road, const char *reason);

	std::map<long long, Road> roads; // `id` → дорога
	std::deque<Clock::time_point> opens;
	std::vector<Note> log;
	long long last = 0;  // самый большой номер этой жизни связи
	long long base = 0;  // `id` дороги — её номер и столько
	long long ended = 0; // последняя жизнь связи, что кончилась
};

} // namespace overlay::road
