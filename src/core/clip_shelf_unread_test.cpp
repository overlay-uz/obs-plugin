/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "clip_shelf.hpp"

#include <algorithm>
#include <string>
#include <vector>

#include "testing.hpp"

/*
 * Сырой, который OBS не дописал, а прочесть не дала другая программа: он лежит на полке непроверенным до следующего
 * запуска, и сервер о нём не слышит.
 */

namespace {

using overlay::Clock;
using overlay::clip::CutAsk;
using overlay::clip::Index;
using overlay::clip::Moment;
using overlay::clip::RawRow;
using overlay::clip::Shelf;
using overlay::clip::State;

using Ids = std::vector<std::string>;

const Clock::time_point START = Clock::now();
const long long WALL = 1766480000000;
const long long PLENTY = 100LL * 1024 * 1024 * 1024;
const long long GIGABYTE = 1024LL * 1024 * 1024;
const long long DAY_MS = 24LL * 60 * 60 * 1000;

const Moment NOW = {START, WALL};

/* shelf_with — полка с непроверенным сырым `r-unread` и готовыми `r-0`, `r-1`… */
Shelf shelf_with(int ready, long long unread_bytes = 0)
{
	Shelf shelf;
	Index index;

	index.raws.push_back({"r-unread", WALL, 0, unread_bytes, false});

	for (int i = 0; i < ready; i++) {
		index.raws.push_back({"r-" + std::to_string(i), WALL, 119000, 1000, true});
	}

	shelf.load(index);

	return shelf;
}

/* named — кого из сырых назовёт событие. */
Ids named(const Shelf &shelf)
{
	State state;
	Ids ids;

	shelf.fill(state, NOW);

	for (const overlay::clip::RawItem &raw : state.raws) {
		ids.push_back(raw.id);
	}

	return ids;
}

} // namespace

/* Готовым он не назван: сервер резал бы его, а он, может быть, не дописан. Слова «не прочитался» у сервера нет. */
OVERLAY_TEST(AnUnreadRawIsNotNamedToTheServer)
{
	CHECK(named(shelf_with(1)) == Ids({"r-0"}));
}

OVERLAY_TEST(AnUnreadRawStaysInTheIndexUnfinished)
{
	std::vector<RawRow> raws = shelf_with(1).index().raws;

	CHECK(raws.size() == 2);
	CHECK(!raws.empty() && raws[0].id == "r-unread");
	CHECK(!raws.empty() && !raws[0].ready);
	CHECK(!raws.empty() && raws[0].end_wall_ms == WALL);
}

/* Сервер его не видит: отказ `full` или `space` из-за него пришёл бы там, где у сервера место есть. */
OVERLAY_TEST(AnUnreadRawTakesNoPlaceFromTheServer)
{
	Shelf seven = shelf_with(7, 2 * GIGABYTE);
	Shelf tail = shelf_with(0, 2 * GIGABYTE + 1);

	CHECK(seven.take_save({"r-new", true, PLENTY}, NOW) == "taken");
	CHECK(!tail.take_tail(PLENTY, NOW).empty());
}

OVERLAY_TEST(AnUnreadRawGivesNoClip)
{
	Shelf shelf = shelf_with(0);
	CutAsk ask;

	ask.clip = "c-1";
	ask.raw = "r-unread";
	ask.window = {1000, 28000};

	CHECK(shelf.take_cut(ask, PLENTY, START).word == "missing");
}

OVERLAY_TEST(AnUnreadRawLivesSevenDays)
{
	Shelf shelf = shelf_with(0);
	Moment before = {START, WALL + 7 * DAY_MS - 1};
	Moment after = {START, WALL + 7 * DAY_MS};

	CHECK(shelf.expire(before).empty());
	CHECK(shelf.expire(after) == Ids({"r-unread"}));
	CHECK(shelf.index().raws.empty());
}

/* Хвост с тем же именем лёг бы поверх файла, который ещё не прочитан. */
OVERLAY_TEST(ATailNeverTakesTheNameOfAnUnreadOne)
{
	Shelf shelf;
	Index index;
	std::string unread = "tail-" + std::to_string(WALL / 1000);

	index.raws.push_back({unread, WALL, 0, 0, false});
	shelf.load(index);

	std::string tail = shelf.take_tail(PLENTY, NOW);

	CHECK(!tail.empty());
	CHECK(tail != unread);
}

/* Закрытый флаг и отвязка — прямая просьба: непроверенный уходит вместе с прочими. */
OVERLAY_TEST(DroppingAllTakesTheUnreadRawToo)
{
	Shelf shelf = shelf_with(1);

	CHECK(shelf.drop_all() == Ids({"r-unread", "r-0"}));
	CHECK(shelf.index().raws.empty());
}

/* Сервер отпустил его раньше, чем плагин прочёл полку: своё имя сервер помнит и с прошлого запуска. */
OVERLAY_TEST(AnUnreadRawLetGoBeforeTheReadingLeaves)
{
	Shelf shelf;
	Index index;

	index.raws.push_back({"r-unread", WALL, 0, 0, false});
	shelf.drop({"r-unread"});

	CHECK(shelf.load(index) == Ids({"r-unread"}));
	CHECK(shelf.index().raws.empty());
}
