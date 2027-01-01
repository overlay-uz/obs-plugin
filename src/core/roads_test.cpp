/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "roads.hpp"

#include <algorithm>
#include <string>

#include "frame.hpp"
#include "overlay.hpp"
#include "testing.hpp"

/*
 * Дороги к сервисам донатов: четыре места и ничего больше, пределы, порядок байт в обе стороны и чем дорога кончается.
 */

namespace {

namespace road = overlay::road;
using overlay::Clock;
using std::chrono::seconds;

const Clock::time_point START = Clock::time_point() + std::chrono::hours(1);
const size_t PLENTY = 1024 * 1024;
const long long LIFE = 7; // жизнь связи, из которой просит сервер

road::Call on(long long number, long long life = LIFE)
{
	return {number, life};
}

/* hello_to — короткое приветствие TLS, что называет `host`. */
std::string hello_to(const std::string &host)
{
	auto sized = [](const std::string &body) {
		return std::string({static_cast<char>(body.size() >> 8), static_cast<char>(body.size() & 0xff)}) + body;
	};
	std::string name = sized(std::string(2, 0) + sized(sized(std::string(1, 0) + sized(host))));
	std::string body = std::string({3, 3}) + std::string(33, 0) + sized("ab") + std::string({1, 0}) + name;

	return std::string({22, 3, 1}) + sized(std::string({1, 0}) + sized(body));
}

bool refused_as(const overlay::Answer &answer, const char *word)
{
	return answer.ready && answer.code == overlay::LIMIT_CODE && answer.comment == word;
}

bool taken(const overlay::Answer &answer)
{
	return answer.ready && answer.code == overlay::SUCCESS_CODE;
}

/* connected — книга с одной соединённой дорогой номер 1; сервер в неё ещё ничего не сказал. */
road::Book connected()
{
	road::Book book;

	book.open(on(1), "taps-api", START);
	book.starts();
	book.connected(1, START);
	book.due(PLENTY);

	return book;
}

/* standing — книга с одной живой дорогой номер 1: место уже взяло приветствие. */
road::Book standing()
{
	road::Book book = connected();
	const std::string hello = hello_to("api.taps.uz");

	book.send(on(1), hello, START);
	book.wrote(1, hello.size(), START);

	return book;
}

/* reason_in — причина первого `OverlayRoadClosed` в списке; пусто — его нет. */
std::string reason_in(const std::vector<road::Event> &events)
{
	for (const road::Event &event : events) {
		if (event.type == road::CLOSED_EVENT) {
			return overlay::json_text(overlay::parsed_object(event.data), "reason");
		}
	}

	return "";
}

} // namespace

OVERLAY_TEST(TheFourPlacesHaveTheirHostsAndNothingElseHasOne)
{
	CHECK(road::host_of("taps-api") == "api.taps.uz");
	CHECK(road::host_of("taps-files") == "cdn.taps.uz");
	CHECK(road::host_of("idonate") == "idonate.uz");
	CHECK(road::host_of("idonate-voice") == "tts.idonate.uz");
	CHECK(road::host_of("api.taps.uz").empty());
	CHECK(road::host_of("127.0.0.1").empty());
	CHECK(road::host_of("").empty());
}

OVERLAY_TEST(AForeignPlaceOpensNothing)
{
	road::Book book;

	CHECK(refused_as(book.open(on(1), "192.168.0.1", START), road::NO_PLACE));
	CHECK(refused_as(book.open(on(1), "api.taps.uz", START), road::NO_PLACE));
	CHECK(refused_as(book.open(on(1), "", START), road::NO_PLACE));
	CHECK(book.starts().empty());
}

OVERLAY_TEST(ARoadNumberIsNeverTakenTwiceInOneLinkLife)
{
	road::Book book = standing();

	CHECK(refused_as(book.open(on(1), "idonate", START), road::BAD_NUMBER));
	CHECK(refused_as(book.open(on(0), "idonate", START), road::BAD_NUMBER));
	CHECK(refused_as(book.open(on(-3), "idonate", START), road::BAD_NUMBER));

	book.close(on(1));

	CHECK(refused_as(book.open(on(1), "idonate", START), road::BAD_NUMBER));
	CHECK(book.starts().empty());

	book.end(LIFE);

	CHECK(taken(book.open(on(1, LIFE + 1), "idonate", START)));
}

OVERLAY_TEST(ASeventhRoadIsRefusedUntilOneOfTheSixIsGone)
{
	road::Book book;

	for (long long number = 1; number <= 6; number++) {
		CHECK(taken(book.open(on(number), "taps-api", START)));
	}

	CHECK(book.starts().size() == 6);
	CHECK(refused_as(book.open(on(7), "taps-api", START), road::TOO_MANY));
	CHECK(book.starts().empty());

	book.close(on(3));

	CHECK(taken(book.open(on(8), "taps-api", START)));
}

OVERLAY_TEST(TwentyOpensAMinuteAndANewLinkDoesNotResetThem)
{
	road::Book book;

	for (long long number = 1; number <= 20; number++) {
		CHECK(taken(book.open(on(number), "idonate", START)));
		book.close(on(number));
	}

	CHECK(refused_as(book.open(on(21), "idonate", START + seconds(59)), road::TOO_OFTEN));

	book.end(LIFE);

	CHECK(refused_as(book.open(on(1, LIFE + 1), "idonate", START + seconds(59)), road::TOO_OFTEN));
	CHECK(taken(book.open(on(2, LIFE + 1), "idonate", START + seconds(61))));
}

OVERLAY_TEST(NothingLeavesForThePlaceBeforeItsHelloIsWhole)
{
	road::Book book = connected();
	const std::string hello = hello_to("api.taps.uz");

	for (size_t at = 0; at + 1 < hello.size(); at++) {
		CHECK(taken(book.send(on(1), hello.substr(at, 1), START)));
	}

	CHECK(book.to_write(1).empty());
	CHECK(taken(book.send(on(1), hello.substr(hello.size() - 1) + "sealed", START)));
	CHECK(book.to_write(1) == hello + "sealed");
	CHECK(taken(book.send(on(1), "GET / HTTP/1.1", START)));
}

OVERLAY_TEST(AHelloToAnotherHostEndsItsRoadAndNothingOfItLeaves)
{
	for (const std::string &said :
	     {hello_to("example.com"), hello_to("idonate.uz"), std::string("GET / HTTP/1.1")}) {
		road::Book book = connected();

		book.notes();

		CHECK(refused_as(book.send(on(1), said, START), road::BAD_DATA));
		CHECK(!book.alive(1));
		CHECK(book.to_write(1).empty());
		CHECK(refused_as(book.send(on(1), hello_to("api.taps.uz"), START), road::NO_ROAD));
		CHECK(reason_in(book.due(PLENTY)) == road::BAD_DATA);

		std::vector<road::Note> notes = book.notes();

		CHECK(notes.size() == 1 && notes[0].place == "taps-api" && notes[0].word == road::BAD_DATA);
	}
}

OVERLAY_TEST(AHelloSaidBeforeThePlaceIsConnectedWaitsForIt)
{
	road::Book book;

	book.open(on(1), "taps-api", START);
	book.starts();

	CHECK(taken(book.send(on(1), hello_to("api.taps.uz"), START)));
	CHECK(book.to_write(1).empty());

	book.connected(1, START);

	CHECK(book.to_write(1) == hello_to("api.taps.uz"));
}

OVERLAY_TEST(AHelloThatDripsIsClosedTenSecondsAfterTheConnection)
{
	road::Book book = connected();
	const std::string hello = hello_to("api.taps.uz");

	for (int second = 1; second <= 9; second++) {
		book.send(on(1), hello.substr(static_cast<size_t>(second) - 1, 1), START + seconds(second));
		book.tick(START + seconds(second));
	}

	CHECK(book.alive(1));

	book.tick(START + seconds(10));

	CHECK(!book.alive(1));
	CHECK(reason_in(book.due(PLENTY)) == road::TIMED_OUT);
}

OVERLAY_TEST(BytesGoToThePlaceInTheirOrderThoughItTakesThemInParts)
{
	road::Book book = standing();

	CHECK(taken(book.send(on(1), "first ", START)));
	CHECK(taken(book.send(on(1), "second", START)));
	CHECK(book.to_write(1) == "first second");

	book.wrote(1, 4, START);

	CHECK(book.to_write(1) == "t second");
}

OVERLAY_TEST(BytesOfThePlaceComeOutInOrderAndInChunks)
{
	road::Book book = standing();
	std::string heard = std::string(road::CHUNK_BYTES, 'a') + "tail";

	book.heard(1, heard, START);

	std::vector<road::Event> events = book.due(PLENTY);

	CHECK(events.size() == 2);
	CHECK(events.size() == 2 && events[0].type == road::DATA_EVENT);
	CHECK(events.size() == 2 && overlay::json_text(overlay::parsed_object(events[1].data), "data") == "dGFpbA==");
}

OVERLAY_TEST(ARoadThatIsAlwaysFullDoesNotMuteTheOthers)
{
	road::Book book = standing();
	size_t passes = 0;
	bool said = false;

	book.open(on(2), "idonate", START);
	book.starts();
	book.connected(2, START);
	book.due(PLENTY);
	book.heard(2, "a donation", START);

	while (!said && passes < 50) {
		while (book.wants_read(1)) {
			book.heard(1, std::string(road::CHUNK_BYTES, 'f'), START);
		}

		for (const road::Event &event : book.due(256 * 1024)) {
			said = said || overlay::parsed_object(event.data)["road"] == 2;
		}

		passes++;
	}

	CHECK(said && passes == 1);
}

OVERLAY_TEST(APlaceIsNotReadWhileTheServerIsBehind)
{
	road::Book book = standing();

	CHECK(book.wants_read(1));

	book.heard(1, std::string(road::WAITING_BYTES, 'a'), START);

	CHECK(!book.wants_read(1));
	CHECK(book.alive(1));

	book.due(PLENTY);

	CHECK(book.wants_read(1));
}

OVERLAY_TEST(APlaceThatTakesNothingClosesItsRoadFullAndNoOther)
{
	road::Book book = standing();

	book.open(on(2), "idonate", START);
	book.starts();
	book.connected(2, START);
	book.due(PLENTY);

	const std::string chunk(road::CHUNK_BYTES, 'a');

	for (size_t held = 0; held < road::WAITING_BYTES; held += chunk.size()) {
		CHECK(taken(book.send(on(1), chunk, START)));
	}

	CHECK(refused_as(book.send(on(1), "x", START), road::FULL));
	CHECK(!book.alive(1));
	CHECK(reason_in(book.due(PLENTY)) == road::FULL);
	CHECK(taken(book.send(on(2), hello_to("idonate.uz"), START)));
}

OVERLAY_TEST(ASilentRoadIsClosedIdleAfterThreeMinutes)
{
	road::Book book = standing();

	book.heard(1, "x", START + seconds(100));
	book.due(PLENTY);
	book.tick(START + seconds(279));

	CHECK(book.alive(1));

	book.tick(START + seconds(281));

	CHECK(!book.alive(1));
	CHECK(reason_in(book.due(PLENTY)) == road::IDLE);
}

OVERLAY_TEST(AConnectionThatHangsIsClosedAfterTenSeconds)
{
	road::Book book;

	book.open(on(1), "taps-api", START);
	book.starts();
	book.tick(START + seconds(9));

	CHECK(book.alive(1));

	book.tick(START + seconds(11));

	CHECK(!book.alive(1));
	CHECK(reason_in(book.due(PLENTY)) == road::TIMED_OUT);
}

OVERLAY_TEST(BytesOfTheServerDoNotProlongAConnectionThatHangs)
{
	road::Book book;

	book.open(on(1), "taps-api", START);
	book.starts();
	book.send(on(1), hello_to("api.taps.uz"), START + seconds(8));
	book.tick(START + seconds(11));

	CHECK(!book.alive(1));
}

OVERLAY_TEST(TheLastBytesOfAPlaceLeaveBeforeTheWordThatItClosed)
{
	road::Book book = standing();

	book.heard(1, "bye", START);
	book.failed(1, road::DONE);

	std::vector<road::Event> events = book.due(PLENTY);

	CHECK(events.size() == 2);
	CHECK(events.size() == 2 && events[0].type == road::DATA_EVENT && events[1].type == road::CLOSED_EVENT);
	CHECK(reason_in(events) == road::DONE);
}

OVERLAY_TEST(AnEndedPlaceIsSaidOnlyWhenAllItsBytesHaveLeft)
{
	road::Book book = standing();

	book.heard(1, std::string(3 * road::CHUNK_BYTES, 'a'), START);
	book.failed(1, road::DONE);

	std::vector<road::Event> first = book.due(2 * road::CHUNK_BYTES);
	std::vector<road::Event> rest = book.due(2 * road::CHUNK_BYTES);

	CHECK(first.size() == 2 && reason_in(first).empty());
	CHECK(rest.size() == 2 && rest[0].type == road::DATA_EVENT && reason_in(rest) == road::DONE);
}

OVERLAY_TEST(ARoadTheServerClosedSaysNothingMore)
{
	road::Book book = standing();

	book.heard(1, "late", START);
	CHECK(taken(book.close(on(1))));
	book.failed(1, road::DONE);

	CHECK(book.due(PLENTY).empty());
	CHECK(refused_as(book.send(on(1), "x", START), road::NO_ROAD));
}

OVERLAY_TEST(TheEndOfTheLinkEndsEveryRoad)
{
	road::Book book = standing();

	book.open(on(2), "idonate", START);
	book.heard(1, "late", START);
	book.end(LIFE);

	CHECK(!book.alive(1));
	CHECK(!book.alive(2));
	CHECK(book.starts().empty());
	CHECK(book.due(PLENTY).empty());
}

OVERLAY_TEST(AConnectionOfAnEndedLinkNeverServesTheSameNumberOfTheNextOne)
{
	road::Book book = standing();

	book.end(LIFE);
	CHECK(taken(book.open(on(1, LIFE + 1), "idonate", START)));

	std::vector<road::Start> starts = book.starts();

	CHECK(starts.size() == 1 && starts[0].id != 1 && starts[0].host == "idonate.uz");
	CHECK(!book.alive(1));

	book.heard(1, "a donation of the last link", START);
	CHECK(book.due(PLENTY).empty());

	book.connected(starts[0].id, START);

	std::vector<road::Event> events = book.due(PLENTY);

	CHECK(events.size() == 1 && events[0].data == R"({"road":1})");
}

OVERLAY_TEST(ARequestThatOutlivesItsLinkTouchesNothingOfTheNextOne)
{
	road::Book book = standing();

	book.end(LIFE);

	CHECK(refused_as(book.open(on(41), "taps-api", START), road::NO_ROAD));
	CHECK(book.starts().empty());
	CHECK(taken(book.open(on(1, LIFE + 1), "taps-api", START)));
	CHECK(refused_as(book.send(on(1), "late", START), road::NO_ROAD));

	book.close(on(1));

	CHECK(book.starts().size() == 1);
	CHECK(taken(book.send(on(1, LIFE + 1), hello_to("api.taps.uz"), START)));
}

OVERLAY_TEST(TheLogOfARoadNamesItsPlaceAndAWordAndNoByte)
{
	road::Book book = standing();

	book.notes();
	book.heard(1, "secret", START);
	book.failed(1, road::BROKEN);

	std::vector<road::Note> notes = book.notes();

	CHECK(notes.size() == 1 && notes[0].place == "taps-api" && notes[0].word == road::BROKEN);
	CHECK(book.notes().empty());
}

OVERLAY_TEST(CrookedArgumentsOfARoadAreRefusedInWords)
{
	int calls = 0;
	road::RoadHandlers handlers;
	auto count = [&calls](auto...) {
		calls++;

		return overlay::Answer();
	};

	handlers.open = count;
	handlers.send = count;
	handlers.close = count;

	const std::string long_data(road::CHUNK_BYTES * 2, 'A');

	CHECK(refused_as(road::handle_request("OverlayRoadOpen", R"({"road":"1","place":"idonate"})", handlers),
			 road::BAD_NUMBER));
	CHECK(refused_as(road::handle_request("OverlayRoadOpen", R"({"road":1.5,"place":"idonate"})", handlers),
			 road::BAD_NUMBER));
	CHECK(refused_as(road::handle_request("OverlayRoadOpen", R"({"road":1,"host":"127.0.0.1"})", handlers),
			 road::NO_PLACE));
	CHECK(refused_as(road::handle_request("OverlayRoadSend", R"({"road":1,"data":"not base64!"})", handlers),
			 road::BAD_DATA));
	CHECK(refused_as(road::handle_request("OverlayRoadSend", R"({"road":1,"data":""})", handlers), road::BAD_DATA));
	CHECK(refused_as(road::handle_request("OverlayRoadSend", R"({"road":1,"data":")" + long_data + R"("})",
					      handlers),
			 road::BAD_DATA));
	CHECK(refused_as(road::handle_request("OverlayRoadClose", "{}", handlers), road::BAD_NUMBER));
	CHECK(calls == 0);
}

OVERLAY_TEST(TheHelloNamesTheRoads)
{
	nlohmann::json hello = nlohmann::json::parse(overlay::hello_data(overlay::HelloFacts()));

	for (const char *name : {"OverlayRoadOpen", "OverlayRoadSend", "OverlayRoadClose"}) {
		CHECK(std::count(hello["requests"].begin(), hello["requests"].end(), name) == 1);
		CHECK(overlay::is_own(name));
	}

	for (const char *name : {"OverlayRoadOpened", "OverlayRoadData", "OverlayRoadClosed"}) {
		CHECK(std::count(hello["events"].begin(), hello["events"].end(), name) == 1);
	}

	CHECK(hello["whitelist"] == 12);
}
