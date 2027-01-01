/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "roads.hpp"

#include <algorithm>
#include <optional>

#include <nlohmann/json.hpp>

#include "client_hello.hpp"
#include "frame.hpp"
#include "url.hpp"

namespace overlay::road {

namespace {

using nlohmann::json;

/* Place — место и его хост. */
struct Place {
	const char *name;
	const char *host;
};

/* PLACES — всё, куда дорога бывает; порт у всех один, `PORT`. */
const Place PLACES[] = {
	{"taps-api", "api.taps.uz"},
	{"taps-files", "cdn.taps.uz"},
	{"idonate", "idonate.uz"},
	{"idonate-voice", "tts.idonate.uz"},
};

const Clock::duration OPENS_WINDOW = std::chrono::minutes(1);

Answer taken()
{
	Answer answer;

	answer.ready = true;
	answer.code = SUCCESS_CODE;
	answer.data = "{}";

	return answer;
}

/* number_in — номер дороги: целое больше нуля, что влезает в `long long`. */
std::optional<long long> number_in(const json &given)
{
	auto field = given.find("road");

	if (field == given.end() || !field->is_number_unsigned()) {
		return std::nullopt;
	}

	unsigned long long number = field->get<unsigned long long>();

	if (number == 0 || number > 0x7fffffffULL) {
		return std::nullopt;
	}

	return static_cast<long long>(number);
}

/* bytes_in — байты куска; не base64, пусто или больше `CHUNK_BYTES` — нет. */
std::optional<std::string> bytes_in(const json &given)
{
	std::string text = json_text(given, "data");

	if (text.empty() || text.size() > (CHUNK_BYTES + 2) / 3 * 4) {
		return std::nullopt;
	}

	bool ok = false;
	std::string bytes = base64_decode(text, ok);

	if (!ok || bytes.empty() || bytes.size() > CHUNK_BYTES) {
		return std::nullopt;
	}

	return bytes;
}

} // namespace

Answer refused(const char *word)
{
	Answer answer;

	answer.ready = true;
	answer.code = LIMIT_CODE;
	answer.comment = word;

	return answer;
}

std::string host_of(const std::string &place)
{
	for (const Place &known : PLACES) {
		if (place == known.name) {
			return known.host;
		}
	}

	return "";
}

const std::vector<std::string> &request_names()
{
	static const std::vector<std::string> names = {OPEN_REQUEST, SEND_REQUEST, CLOSE_REQUEST};

	return names;
}

const std::vector<std::string> &event_names()
{
	static const std::vector<std::string> names = {OPENED_EVENT, DATA_EVENT, CLOSED_EVENT};

	return names;
}

bool is_road_request(const std::string &type)
{
	const std::vector<std::string> &names = request_names();

	return std::find(names.begin(), names.end(), type) != names.end();
}

Answer handle_request(const std::string &type, const std::string &data, const RoadHandlers &handlers)
{
	json given = parsed_object(data);
	std::optional<long long> number = number_in(given);

	if (!number.has_value()) {
		return refused(BAD_NUMBER);
	}

	if (type == OPEN_REQUEST) {
		std::string place = json_text(given, "place");

		return host_of(place).empty() ? refused(NO_PLACE) : handlers.open(*number, place);
	}

	if (type == CLOSE_REQUEST) {
		return handlers.close(*number);
	}

	std::optional<std::string> bytes = bytes_in(given);

	return bytes.has_value() ? handlers.send(*number, *bytes) : refused(BAD_DATA);
}

const Book::Road *Book::living(long long id) const
{
	auto found = roads.find(id);

	return found == roads.end() || !found->second.over.empty() ? nullptr : &found->second;
}

Book::Road *Book::living(long long id)
{
	return const_cast<Road *>(static_cast<const Book *>(this)->living(id));
}

size_t Book::living_count() const
{
	return static_cast<size_t>(
		std::count_if(roads.begin(), roads.end(), [](const auto &entry) { return entry.second.over.empty(); }));
}

Answer Book::open(const Call &call, const std::string &place, Clock::time_point now)
{
	const long long road = call.road;

	if (call.life <= ended) {
		return refused(NO_ROAD);
	}

	if (host_of(place).empty()) {
		return refused(NO_PLACE);
	}

	if (road <= last) {
		return refused(BAD_NUMBER);
	}

	if (living_count() >= AT_ONCE) {
		return refused(TOO_MANY);
	}

	while (!opens.empty() && now - opens.front() >= OPENS_WINDOW) {
		opens.pop_front();
	}

	if (opens.size() >= OPENS_PER_MINUTE) {
		return refused(TOO_OFTEN);
	}

	opens.push_back(now);
	last = road;

	Road &made = roads[base + road];

	made.place = place;
	made.began = now;

	return taken();
}

Answer Book::send(const Call &call, const std::string &bytes, Clock::time_point now)
{
	Road *found = living(base + call.road);

	if (found == nullptr || call.life <= ended) {
		return refused(NO_ROAD);
	}

	if (found->out.size() + bytes.size() > WAITING_BYTES) {
		finish(*found, FULL);

		return refused(FULL);
	}

	found->out += bytes;
	found->moved = now;

	HelloVerdict verdict = found->ours ? HelloVerdict::Right : judge_hello(found->out, host_of(found->place));

	if (verdict == HelloVerdict::Wrong) {
		finish(*found, BAD_DATA);

		return refused(BAD_DATA);
	}

	found->ours = verdict == HelloVerdict::Right;

	return taken();
}

Answer Book::close(const Call &call)
{
	auto found = roads.find(base + call.road);

	if (found != roads.end() && call.life > ended) {
		log.push_back({found->second.place, "closed by the server"});
		roads.erase(found);
	}

	return taken();
}

std::vector<Start> Book::starts()
{
	std::vector<Start> list;

	for (auto &[id, road] : roads) {
		if (!road.started && road.over.empty()) {
			road.started = true;
			list.push_back({id, host_of(road.place)});
		}
	}

	return list;
}

void Book::connected(long long id, Clock::time_point now)
{
	Road *found = living(id);

	if (found == nullptr) {
		return;
	}

	found->standing = true;
	found->began = now;
	found->moved = now;
	log.push_back({found->place, "open"});
}

void Book::failed(long long id, const char *reason)
{
	Road *found = living(id);

	if (found != nullptr) {
		finish(*found, reason);
	}
}

void Book::finish(Road &road, const char *reason)
{
	road.over = reason;
	road.out.clear();
	log.push_back({road.place, reason});
}

bool Book::wants_read(long long id) const
{
	const Road *found = living(id);

	return found != nullptr && found->standing && found->in.size() < WAITING_BYTES;
}

void Book::heard(long long id, const std::string &bytes, Clock::time_point now)
{
	Road *found = living(id);

	if (found == nullptr) {
		return;
	}

	found->in += bytes;
	found->moved = now;
}

std::string Book::to_write(long long id) const
{
	const Road *found = living(id);

	return found != nullptr && found->standing && found->ours ? found->out : "";
}

void Book::wrote(long long id, size_t bytes, Clock::time_point now)
{
	Road *found = living(id);

	if (found == nullptr || bytes == 0) {
		return;
	}

	found->out.erase(0, bytes);
	found->moved = now;
}

void Book::tick(Clock::time_point now)
{
	for (auto &entry : roads) {
		Road &road = entry.second;

		if (!road.over.empty()) {
			continue;
		}

		bool greeted = road.standing && road.ours;

		if (!greeted && now - road.began >= CONNECT_LIMIT) {
			finish(road, TIMED_OUT);
		} else if (greeted && now - road.moved >= IDLE_LIMIT) {
			finish(road, IDLE);
		}
	}
}

/*
 * due — сперва кто открылся, затем байты по кругу, затем кто кончился и всё отдал.
 *
 * Заметки:
 * - По кругу, по куску с дороги: файл, что не иссякает на одной, не держит донат на другой.
 */
std::vector<Event> Book::due(size_t most_bytes)
{
	std::vector<Event> events;

	for (auto &[id, road] : roads) {
		if (road.standing && !road.said) {
			road.said = true;
			events.push_back({OPENED_EVENT, json{{"road", id - base}}.dump()});
		}
	}

	for (bool more = true; more;) {
		more = false;

		for (auto &[id, road] : roads) {
			std::string piece = road.in.substr(0, std::min(CHUNK_BYTES, most_bytes));

			if (piece.empty()) {
				continue;
			}

			road.in.erase(0, piece.size());
			most_bytes -= piece.size();
			more = true;
			events.push_back(
				{DATA_EVENT, json{{"road", id - base}, {"data", base64_encode(piece)}}.dump()});
		}
	}

	for (auto entry = roads.begin(); entry != roads.end();) {
		const Road &road = entry->second;

		if (road.over.empty() || !road.in.empty()) {
			++entry;

			continue;
		}

		events.push_back({CLOSED_EVENT, json{{"road", entry->first - base}, {"reason", road.over}}.dump()});
		entry = roads.erase(entry);
	}

	return events;
}

std::vector<Note> Book::notes()
{
	std::vector<Note> told;

	told.swap(log);

	return told;
}

bool Book::alive(long long id) const
{
	return living(id) != nullptr;
}

void Book::end(long long life)
{
	ended = life;
	forget();
}

void Book::forget()
{
	roads.clear();
	base += last;
	last = 0;
}

} // namespace overlay::road
