/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "clip_shelf.hpp"

#include <algorithm>
#include <set>
#include <string>
#include <vector>

#include "testing.hpp"

/*
 * Полка сырых и клипов: слова ответа, пределы диска и темпа, возраст, повторы и брошенное на ходу. Предел здесь — даже
 * от сервера, что просит всё сразу.
 */

namespace {

using overlay::Clock;
using overlay::clip::CutAsk;
using overlay::clip::FileFacts;
using overlay::clip::Index;
using overlay::clip::Moment;
using overlay::clip::Shelf;
using overlay::clip::State;
using std::chrono::seconds;

using Ids = std::vector<std::string>;

const Clock::time_point START = Clock::now();
const long long WALL = 1766480000000;
const long long PLENTY = 100LL * 1024 * 1024 * 1024;
const long long GIGABYTE = 1024LL * 1024 * 1024;
const long long BUFFER = 512LL * 1024 * 1024;
const long long HEAVY = 357'000'000; // две минуты эфира на 24 Мбит/с
const long long DAY_MS = 24LL * 60 * 60 * 1000;
const std::chrono::hours DAY = std::chrono::hours(24);

/* at — миг через столько секунд после начала, обоими часами. */
Moment at(long long after)
{
	return {START + seconds(after), WALL + after * 1000};
}

FileFacts written(long long ms = 119000, long long bytes = 88000000)
{
	return {"", "", ms, bytes};
}

std::string save(Shelf &shelf, const std::string &id, long long after)
{
	return shelf.take_save({id, true, PLENTY}, at(after));
}

/* shelf_of — прочитанная пустая полка. */
Shelf shelf_of()
{
	Shelf shelf;

	shelf.load(Index());

	return shelf;
}

/* filled — полка с готовыми сырыми `r-0`, `r-1`…: каждый сохранён через минуту после прошлого. */
Shelf filled(int count, long long bytes = 1000)
{
	Shelf shelf = shelf_of();

	for (int i = 0; i < count; i++) {
		std::string id = "r-" + std::to_string(i);

		save(shelf, id, i * 60);
		shelf.put_raw(id, written(119000, bytes));
	}

	return shelf;
}

State state_at(const Shelf &shelf, long long after)
{
	State state;

	shelf.fill(state, at(after));

	return state;
}

/* bytes_of — сколько весят сырые полки вместе. */
long long bytes_of(const Shelf &shelf)
{
	long long bytes = 0;

	for (const overlay::clip::RawRow &raw : shelf.index().raws) {
		bytes += raw.bytes;
	}

	return bytes;
}

CutAsk cut_of(const std::string &clip, const std::string &raw)
{
	CutAsk ask;

	ask.clip = clip;
	ask.raw = raw;
	ask.window = {61000, 28000};
	ask.name = "ACE";

	return ask;
}

/* cut_fifty — готовые клипы `c-0`…`c-49`, по одному в секунду; что уже готово, второй раз не режется. */
void cut_fifty(Shelf &shelf)
{
	for (int i = 0; i < 50; i++) {
		std::string id = "c-" + std::to_string(i);

		shelf.take_cut(cut_of(id, "r-0"), PLENTY, START + seconds(i));
		shelf.put_clip(id, {"", "D:/" + id + ".mp4", 28000, 1});
	}
}

} // namespace

OVERLAY_TEST(ASaveIsTakenAndNamedAsWriting)
{
	Shelf shelf = shelf_of();

	std::string word = save(shelf, "r-1", 0);
	State state = state_at(shelf, 1);

	CHECK(word == "taken");
	CHECK(shelf.writing() == "r-1");
	CHECK(state.raws.size() == 1);
	CHECK(!state.raws.empty() && state.raws[0].id == "r-1");
	CHECK(!state.raws.empty() && state.raws[0].state == "writing");
	CHECK(!state.raws.empty() && state.raws[0].ms == 0);
}

/* Неудачный сырой лежит в списке, только пока о нём не узнал сервер: файла за ним нет. */
OVERLAY_TEST(AFailedRawNobodyWasToldAboutTakesNoPlace)
{
	Shelf shelf = filled(7);

	save(shelf, "r-broken", 7 * 60);
	shelf.put_raw("r-broken", {"write", "", 0, 0});

	size_t listed = state_at(shelf, 8 * 60).raws.size();

	CHECK(listed == 8);
	CHECK(save(shelf, "r-new", 8 * 60) == "taken");
}

OVERLAY_TEST(AWrittenRawIsReadyAndItsAgeIsCountedFromItsLastFrame)
{
	Shelf shelf = shelf_of();

	save(shelf, "r-1", 0);

	bool remove = shelf.put_raw("r-1", written());
	State state = state_at(shelf, 4);

	CHECK(!remove);
	CHECK(shelf.writing().empty());
	CHECK(!state.raws.empty() && state.raws[0].state == "ready");
	CHECK(!state.raws.empty() && state.raws[0].ago == 4000);
	CHECK(!state.raws.empty() && state.raws[0].ms == 119000);
	CHECK(!state.raws.empty() && state.raws[0].bytes == 88000000);
}

OVERLAY_TEST(TheWordsOfARefusedSaveComeInOrder)
{
	Shelf idle = shelf_of();
	Shelf busy = shelf_of();
	Shelf full = filled(8);

	save(busy, "r-1", 0);

	CHECK(idle.take_save({"r-1", false, PLENTY}, at(0)) == "idle");
	CHECK(save(busy, "r-2", 60) == "busy");

	busy.put_raw("r-1", written());

	CHECK(save(busy, "r-2", 29) == "soon");
	CHECK(save(busy, "r-2", 30) == "taken");
	CHECK(save(full, "r-9", 600) == "full");
}

OVERLAY_TEST(ARefusedSaveLeavesNothingOnTheShelf)
{
	Shelf shelf = shelf_of();

	std::string word = shelf.take_save({"r-1", true, 0}, at(0));

	CHECK(word == "space");
	CHECK(state_at(shelf, 0).raws.empty());
	CHECK(shelf.writing().empty());
	CHECK(save(shelf, "r-1", 1) == "taken");
}

OVERLAY_TEST(ASaveOfTheWholeBufferLeavesFiveGigabytesFree)
{
	Shelf tight = shelf_of();
	Shelf roomy = shelf_of();

	CHECK(tight.take_save({"r-1", true, 5 * GIGABYTE + BUFFER - 1}, at(0)) == "space");
	CHECK(roomy.take_save({"r-1", true, 5 * GIGABYTE + BUFFER}, at(0)) == "taken");
}

OVERLAY_TEST(FullBuffersNeverTakeMoreThanTwoGigabytes)
{
	Shelf shelf = filled(8, BUFFER);

	CHECK(bytes_of(shelf) == 2 * GIGABYTE);
	CHECK(save(shelf, "r-9", 600) == "space");
	CHECK(shelf.drop({"r-0"}) == Ids({"r-0"}));
	CHECK(save(shelf, "r-9", 600) == "taken");
}

/* Сервер считает полку полной, когда ещё один такой же сырой не влезет в 2 ГиБ: до того `space` он слышит о диске. */
OVERLAY_TEST(ASaveTheServerCountsRoomForIsNeverRefused)
{
	Shelf shelf = filled(8, HEAVY);

	CHECK(shelf.index().raws.size() == 6);
	CHECK(bytes_of(shelf) + HEAVY > 2 * GIGABYTE);
}

/* За неудачным сырым файла нет: места он не занимает, хоть сервер о нём ещё не слышал. */
OVERLAY_TEST(AFailedRawWeighsNothing)
{
	Shelf shelf = filled(3, BUFFER);

	save(shelf, "r-bad", 300);
	shelf.put_raw("r-bad", {"format", "", 0, BUFFER});

	CHECK(save(shelf, "r-9", 600) == "taken");
}

/* Ответ потерялся, сервер спросил снова: второй записи нет, а слово то же. */
OVERLAY_TEST(TheSameRawAskedTwiceIsWrittenOnce)
{
	Shelf shelf = shelf_of();

	std::string first = save(shelf, "r-1", 0);
	bool known = shelf.knows_raw("r-1");
	std::string second = save(shelf, "r-1", 1);

	shelf.put_raw("r-1", written());

	CHECK(first == "taken");
	CHECK(known);
	CHECK(second == "taken");
	CHECK(save(shelf, "r-1", 2) == "taken");
	CHECK(shelf.writing().empty());
	CHECK(state_at(shelf, 2).raws.size() == 1);
}

OVERLAY_TEST(AServerThatAsksForEverythingGetsEightRaws)
{
	Shelf shelf = shelf_of();
	int taken = 0;

	for (int i = 0; i < 300; i++) {
		std::string id = "r-" + std::to_string(i);

		if (save(shelf, id, i * 10) == "taken") {
			taken++;
			shelf.put_raw(id, written());
		}
	}

	CHECK(taken == 8);
	CHECK(state_at(shelf, 3000).raws.size() == 8);
}

OVERLAY_TEST(AFailedRawIsNamedOnceAndForgotten)
{
	Shelf shelf = shelf_of();

	save(shelf, "r-1", 0);

	bool remove = shelf.put_raw("r-1", {"write", "", 0, 0});
	State first = state_at(shelf, 1);

	shelf.told();

	CHECK(remove);
	CHECK(first.raws.size() == 1);
	CHECK(!first.raws.empty() && first.raws[0].state == "failed");
	CHECK(state_at(shelf, 2).raws.empty());
	CHECK(shelf.index().raws.empty());
}

OVERLAY_TEST(ATailIsWrittenBeyondTheEight)
{
	Shelf shelf = filled(8);

	std::string tail = shelf.take_tail(PLENTY, at(600));

	CHECK(tail == "tail-" + std::to_string(WALL / 1000 + 600));
	CHECK(shelf.writing() == tail);
	CHECK(state_at(shelf, 601).raws.size() == 9);
}

OVERLAY_TEST(TailsDoNotTakeThePlacesOfSaves)
{
	Shelf shelf = filled(7);
	std::string tail = shelf.take_tail(PLENTY, at(600));

	shelf.put_raw(tail, written());

	CHECK(!tail.empty());
	CHECK(save(shelf, "r-8", 700) == "taken");
}

OVERLAY_TEST(TwoTailsNeverShareAName)
{
	Shelf shelf = shelf_of();
	std::string first = shelf.take_tail(PLENTY, at(0));

	shelf.put_raw(first, written());

	std::string second = shelf.take_tail(PLENTY, at(0));

	CHECK(!first.empty());
	CHECK(!second.empty());
	CHECK(first != second);
	CHECK(second.rfind("tail-", 0) == 0);
}

OVERLAY_TEST(AFullDiskGetsNoTail)
{
	Shelf shelf = shelf_of();

	CHECK(shelf.take_tail(5 * GIGABYTE + BUFFER - 1, at(0)).empty());
	CHECK(shelf.writing().empty());
	CHECK(!shelf.take_tail(5 * GIGABYTE + BUFFER, at(0)).empty());
}

/* На большом битрейте полка полна размером почти всегда, а последний момент эфира — в хвосте. */
OVERLAY_TEST(AFullShelfStillGetsItsTail)
{
	Shelf shelf = filled(8, HEAVY);

	CHECK(save(shelf, "r-9", 600) == "space");
	CHECK(!shelf.take_tail(PLENTY, at(600)).empty());
}

OVERLAY_TEST(AShelfOverTwoGigabytesGetsNoTail)
{
	Shelf shelf = shelf_of();

	save(shelf, "r-0", 0);
	shelf.put_raw("r-0", written(119000, 2 * GIGABYTE + 1));

	CHECK(shelf.take_tail(PLENTY, at(600)).empty());
	CHECK(shelf.drop({"r-0"}) == Ids({"r-0"}));
	CHECK(!shelf.take_tail(PLENTY, at(600)).empty());
}

OVERLAY_TEST(ADropForgetsKnownRawsAndIgnoresOthers)
{
	Shelf shelf = filled(3);

	Ids files = shelf.drop({"r-0", "r-2", "unknown"});

	CHECK(files == Ids({"r-0", "r-2"}));
	CHECK(state_at(shelf, 600).raws.size() == 1);
	CHECK(!shelf.knows_raw("r-0"));
}

/* Файл ещё пишет OBS: удаляется он после записи, а в событии его уже нет. */
OVERLAY_TEST(ARawDroppedWhileWrittenGoesAfterItsWrite)
{
	Shelf shelf = shelf_of();

	save(shelf, "r-1", 0);

	Ids files = shelf.drop({"r-1"});
	bool hidden = state_at(shelf, 1).raws.empty();
	std::string meanwhile = save(shelf, "r-2", 60);
	bool remove = shelf.put_raw("r-1", written());

	CHECK(files.empty());
	CHECK(hidden);
	CHECK(meanwhile == "busy");
	CHECK(remove);
	CHECK(state_at(shelf, 61).raws.empty());
	CHECK(save(shelf, "r-2", 61) == "taken");
}

OVERLAY_TEST(DroppingAllLeavesTheClips)
{
	Shelf shelf = filled(3);

	shelf.take_cut(cut_of("c-1", "r-1"), PLENTY, START);
	shelf.put_clip("c-1", {"", "D:/ACE.mp4", 28000, 21000000});

	Ids files = shelf.drop_all();

	CHECK(files.size() == 3);
	CHECK(state_at(shelf, 600).raws.empty());
	CHECK(state_at(shelf, 600).clips.size() == 1);
	CHECK(shelf.index().clips.size() == 1);
}

OVERLAY_TEST(ARawLivesSevenDays)
{
	Shelf shelf = filled(1);
	Moment before = at(0);
	Moment after = at(0);

	before.wall_ms += 7 * DAY_MS - 1;
	after.wall_ms += 7 * DAY_MS;

	CHECK(shelf.expire(before).empty());
	CHECK(shelf.expire(after) == Ids({"r-0"}));
	CHECK(state_at(shelf, 0).raws.empty());
}

/* Часы ПК стояли в будущем и их поправили: сырой «из будущего» не живёт годами. */
OVERLAY_TEST(ARawFromTheFarFutureIsExpired)
{
	Shelf shelf = filled(1);
	Moment corrected = at(0);
	Moment slightly = at(0);

	corrected.wall_ms -= 365 * DAY_MS;
	slightly.wall_ms -= 60000;

	CHECK(shelf.expire(slightly).empty());
	CHECK(shelf.expire(corrected) == Ids({"r-0"}));
}

OVERLAY_TEST(ARawOfAnEarlierLifeIsAgedByTheWallClock)
{
	Shelf first = shelf_of();
	Shelf second;

	save(first, "r-1", 0);
	first.put_raw("r-1", written());

	Index index = first.index();

	second.load(index);

	Moment later = {START - std::chrono::hours(1), WALL + 90000}; // новый запуск: монотонные часы другие
	State state;

	second.fill(state, later);

	CHECK(state.raws.size() == 1);
	CHECK(!state.raws.empty() && state.raws[0].ago == 90000);
	CHECK(!state.raws.empty() && state.raws[0].ms == 119000);
}

OVERLAY_TEST(ThePcClockMovesNoRawOfThisLife)
{
	Shelf shelf = shelf_of();

	save(shelf, "r-1", 0);
	shelf.put_raw("r-1", written());

	Moment jumped = at(10);
	State state;

	jumped.wall_ms += 3600000;
	shelf.fill(state, jumped);

	CHECK(!state.raws.empty() && state.raws[0].ago == 10000);
}

OVERLAY_TEST(AnAgeIsNeverNegative)
{
	Shelf shelf;
	Index index;
	State state;

	index.raws = {{"r-1", WALL + 5000, 119000, 1, true}};
	shelf.load(index);
	shelf.fill(state, at(0));

	CHECK(!state.raws.empty() && state.raws[0].ago == 0);
}

OVERLAY_TEST(BeforeTheIndexIsReadTheShelfIsBusy)
{
	Shelf shelf;
	Index index;

	index.raws = {{"r-1", WALL, 119000, 1, true}, {"r-2", WALL, 119000, 1, true}};

	bool loaded = shelf.loaded();
	std::string early_save = save(shelf, "r-9", 0);
	std::string early_cut = shelf.take_cut(cut_of("c-1", "r-1"), PLENTY, START).word;
	Ids early_drop = shelf.drop({"r-1"});
	Ids after = shelf.load(index);

	CHECK(!loaded);
	CHECK(early_save == "busy");
	CHECK(early_cut == "busy");
	CHECK(early_drop.empty());
	CHECK(after == Ids({"r-1"}));
	CHECK(state_at(shelf, 0).raws.size() == 1);
	CHECK(shelf.take_cut(cut_of("c-1", "r-2"), PLENTY, START).word == "taken");
}

OVERLAY_TEST(ACutNeedsAReadyRaw)
{
	Shelf shelf = shelf_of();

	save(shelf, "r-1", 0);

	Shelf::CutWord writing = shelf.take_cut(cut_of("c-1", "r-1"), PLENTY, START);

	CHECK(writing.word == "missing");
	CHECK(!writing.fresh);
	CHECK(shelf.take_cut(cut_of("c-1", "unknown"), PLENTY, START).word == "missing");
	CHECK(state_at(shelf, 0).clips.empty());
}

OVERLAY_TEST(ACutKnowsWhenItsMomentBegan)
{
	Shelf shelf = filled(1);

	Shelf::CutWord cut = shelf.take_cut(cut_of("c-1", "r-0"), PLENTY, START);

	CHECK(cut.word == "taken");
	CHECK(cut.fresh);
	CHECK(cut.start_wall_ms == WALL - 119000 + 61000);
	CHECK(state_at(shelf, 0).clips.size() == 1);
	CHECK(!state_at(shelf, 0).clips.empty() && state_at(shelf, 0).clips[0].state == "cutting");
}

OVERLAY_TEST(OneClipIsCutAtATime)
{
	Shelf shelf = filled(1);

	shelf.take_cut(cut_of("c-1", "r-0"), PLENTY, START);

	CHECK(shelf.take_cut(cut_of("c-2", "r-0"), PLENTY, START).word == "busy");

	shelf.put_clip("c-1", {"", "D:/ACE.mp4", 28000, 1});

	CHECK(shelf.take_cut(cut_of("c-2", "r-0"), PLENTY, START).word == "taken");
}

/* Готовые клипы плагин не удаляет: без предела взломанный сервер резал бы один сырой всю неделю. */
OVERLAY_TEST(FiftyNewClipsADayAndNoMore)
{
	Shelf shelf = filled(1);

	cut_fifty(shelf);

	Shelf::CutWord over = shelf.take_cut(cut_of("c-50", "r-0"), PLENTY, START + seconds(100));
	Shelf::CutWord known = shelf.take_cut(cut_of("c-49", "r-0"), PLENTY, START + seconds(101));
	Shelf::CutWord early = shelf.take_cut(cut_of("c-50", "r-0"), PLENTY, START + DAY - seconds(1));
	Shelf::CutWord next = shelf.take_cut(cut_of("c-50", "r-0"), PLENTY, START + DAY);

	CHECK(over.word.empty());
	CHECK(!over.fresh);
	CHECK(known.word == "taken");
	CHECK(!known.fresh);
	CHECK(early.word.empty());
	CHECK(next.word == "taken");
	CHECK(next.fresh);
}

/* Повторы сервера предела не тратят: в счёт идёт только начатая резка. */
OVERLAY_TEST(OnlyACutThatStartsCountsForTheDay)
{
	Shelf shelf = filled(1);

	shelf.take_cut(cut_of("c-0", "r-0"), PLENTY, START);

	for (int i = 0; i < 60; i++) {
		shelf.take_cut(cut_of("c-0", "r-0"), PLENTY, START);
		shelf.take_cut(cut_of("c-busy", "r-0"), PLENTY, START);
	}

	shelf.put_clip("c-0", {"", "D:/c-0.mp4", 28000, 1});

	for (int i = 0; i < 60; i++) {
		shelf.take_cut(cut_of("c-missing", "unknown"), PLENTY, START);
		shelf.take_cut(cut_of("c-space", "r-0"), 0, START);
	}

	cut_fifty(shelf);

	CHECK(state_at(shelf, 0).clips[0].id == "c-49");
	CHECK(shelf.take_cut(cut_of("c-50", "r-0"), PLENTY, START + seconds(100)).word.empty());
}

OVERLAY_TEST(TheSameClipAskedTwiceIsOneFile)
{
	Shelf shelf = filled(1);

	Shelf::CutWord first = shelf.take_cut(cut_of("c-1", "r-0"), PLENTY, START);
	Shelf::CutWord cutting = shelf.take_cut(cut_of("c-1", "r-0"), PLENTY, START);

	shelf.put_clip("c-1", {"", "D:/ACE.mp4", 28000, 1});
	shelf.drop({"r-0"});

	Shelf::CutWord ready = shelf.take_cut(cut_of("c-1", "r-0"), PLENTY, START);

	CHECK(first.fresh);
	CHECK(cutting.word == "taken");
	CHECK(!cutting.fresh);
	CHECK(ready.word == "taken");
	CHECK(!ready.fresh);
	CHECK(state_at(shelf, 0).clips.size() == 1);
}

OVERLAY_TEST(ACutOnAFullDiskIsRefused)
{
	Shelf shelf = filled(1, HEAVY);

	CHECK(shelf.take_cut(cut_of("c-1", "r-0"), 5 * GIGABYTE + HEAVY - 1, START).word == "space");
	CHECK(state_at(shelf, 0).clips.empty());
	CHECK(shelf.take_cut(cut_of("c-1", "r-0"), 5 * GIGABYTE + HEAVY, START).word == "taken");
}

/* Резка идёт, а сырой уже бросили: итог всё равно записан, а новая резка его не найдёт. */
OVERLAY_TEST(ACutOutlivesTheDropOfItsRaw)
{
	Shelf shelf = filled(1);

	shelf.take_cut(cut_of("c-1", "r-0"), PLENTY, START);

	Ids files = shelf.drop({"r-0"});

	shelf.put_clip("c-1", {"", "D:/ACE.mp4", 28000, 1});

	CHECK(files == Ids({"r-0"}));
	CHECK(!state_at(shelf, 0).clips.empty() && state_at(shelf, 0).clips[0].state == "ready");
	CHECK(shelf.take_cut(cut_of("c-2", "r-0"), PLENTY, START).word == "missing");
}

OVERLAY_TEST(AFailedClipIsNamedUntilTheNextOne)
{
	Shelf shelf = filled(1);

	shelf.take_cut(cut_of("c-1", "r-0"), PLENTY, START);
	shelf.put_clip("c-1", {"empty", "", 0, 0});

	State failed = state_at(shelf, 0);

	shelf.told();

	bool still_named = state_at(shelf, 0).clips.size() == 1;
	Index index = shelf.index();

	shelf.take_cut(cut_of("c-2", "r-0"), PLENTY, START);

	State next = state_at(shelf, 0);

	CHECK(!failed.clips.empty() && failed.clips[0].state == "failed");
	CHECK(!failed.clips.empty() && failed.clips[0].reason == "empty");
	CHECK(still_named);
	CHECK(index.clips.empty());
	CHECK(next.clips.size() == 1);
	CHECK(!next.clips.empty() && next.clips[0].id == "c-2");
}

OVERLAY_TEST(AFailedClipMayBeAskedAgain)
{
	Shelf shelf = filled(1);

	shelf.take_cut(cut_of("c-1", "r-0"), PLENTY, START);
	shelf.put_clip("c-1", {"write", "", 0, 0});

	Shelf::CutWord again = shelf.take_cut(cut_of("c-1", "r-0"), PLENTY, START);

	CHECK(again.word == "taken");
	CHECK(again.fresh);
	CHECK(state_at(shelf, 0).clips.size() == 1);
}

OVERLAY_TEST(AClipWhoseFileIsAwayIsGoneAndComesBack)
{
	Shelf shelf = filled(1);

	shelf.take_cut(cut_of("c-1", "r-0"), PLENTY, START);
	shelf.put_clip("c-1", {"", "D:/ACE.mp4", 28000, 1});

	bool same = shelf.see_clips({{"c-1"}, {"c-1"}});
	bool changed = shelf.see_clips({{"c-1"}, {}});
	State gone = state_at(shelf, 0);
	bool back = shelf.see_clips({{"c-1"}, {"c-1"}});

	CHECK(!same);
	CHECK(changed);
	CHECK(!gone.clips.empty() && gone.clips[0].state == "gone");
	CHECK(back);
	CHECK(!state_at(shelf, 0).clips.empty() && state_at(shelf, 0).clips[0].state == "ready");
}

/* Файлы смотрел другой поток: клип, что тем временем режется, пропавшим не назван. */
OVERLAY_TEST(AClipBeingCutIsNeverGone)
{
	Shelf shelf = filled(1);

	shelf.take_cut(cut_of("c-1", "r-0"), PLENTY, START);
	shelf.see_clips({{"c-1"}, {}});

	CHECK(!state_at(shelf, 0).clips.empty() && state_at(shelf, 0).clips[0].state == "cutting");
}

/* Взгляд на файлы ушёл в поток файлов раньше, чем клип был готов: о нём он не судит. */
OVERLAY_TEST(ALookThatBeganBeforeAClipDoesNotCallItGone)
{
	Shelf shelf = filled(1);

	shelf.take_cut(cut_of("c-1", "r-0"), PLENTY, START);
	shelf.put_clip("c-1", {"", "D:/ACE.mp4", 28000, 1});

	bool changed = shelf.see_clips({{}, {}});

	CHECK(!changed);
	CHECK(!state_at(shelf, 0).clips.empty() && state_at(shelf, 0).clips[0].state == "ready");
}

/* Файл стример удалил: тот же клип просят заново — это новая резка, а не «уже есть». */
OVERLAY_TEST(AGoneClipAskedAgainIsCutAnew)
{
	Shelf shelf = filled(1);

	shelf.take_cut(cut_of("c-1", "r-0"), PLENTY, START);
	shelf.put_clip("c-1", {"", "D:/ACE.mp4", 28000, 1});
	shelf.see_clips({{"c-1"}, {}});

	Shelf::CutWord again = shelf.take_cut(cut_of("c-1", "r-0"), PLENTY, START);
	State state = state_at(shelf, 0);

	CHECK(again.word == "taken");
	CHECK(again.fresh);
	CHECK(state.clips.size() == 1);
	CHECK(!state.clips.empty() && state.clips[0].state == "cutting");
}

OVERLAY_TEST(AWriteIsOverdueAfterThirtySeconds)
{
	Shelf shelf = shelf_of();
	std::string nothing = shelf.overdue(at(100));

	save(shelf, "r-1", 0);

	CHECK(nothing.empty());
	CHECK(shelf.overdue(at(29)).empty());
	CHECK(shelf.overdue(at(30)) == "r-1");
}

/* OBS о неудачной записи молчит: срок вышел — сырой назван неудачным один раз, файл уходит, место свободно. */
OVERLAY_TEST(ASilentSaveFailsOnceAndLeavesRoomForTheNext)
{
	Shelf shelf = shelf_of();

	save(shelf, "r-1", 0);

	std::string meanwhile = save(shelf, "r-2", 29);
	bool remove = shelf.put_raw(shelf.overdue(at(30)), {"write", "", 0, 0});
	State named = state_at(shelf, 30);

	shelf.told();

	std::string next = save(shelf, "r-2", 31);
	bool late = shelf.put_raw("r-1", written());

	CHECK(meanwhile == "busy");
	CHECK(remove);
	CHECK(!named.raws.empty() && named.raws[0].state == "failed");
	CHECK(state_at(shelf, 31).raws.size() == 1);
	CHECK(next == "taken");
	CHECK(late);
	CHECK(shelf.writing() == "r-2");
	CHECK(shelf.overdue(at(31)).empty());
}

/* Хвост на медленном диске: буфера уже нет, а сырой пишется до конца или до своих тридцати секунд. */
OVERLAY_TEST(ATailIsWrittenLongerThanItsBufferLives)
{
	Shelf shelf = shelf_of();
	std::string tail = shelf.take_tail(PLENTY, at(0));
	State later = state_at(shelf, 12);

	bool remove = shelf.put_raw(tail, written());

	CHECK(shelf.overdue(at(12)).empty());
	CHECK(!later.raws.empty() && later.raws[0].state == "writing");
	CHECK(!remove);
	CHECK(!state_at(shelf, 13).raws.empty() && state_at(shelf, 13).raws[0].state == "ready");
}

OVERLAY_TEST(ADroppedWriteIsOverdueToo)
{
	Shelf shelf = shelf_of();

	save(shelf, "r-1", 0);
	shelf.drop({"r-1"});

	std::string overdue = shelf.overdue(at(30));
	bool remove = shelf.put_raw(overdue, {"write", "", 0, 0});

	CHECK(overdue == "r-1");
	CHECK(remove);
	CHECK(state_at(shelf, 30).raws.empty());
	CHECK(save(shelf, "r-2", 31) == "taken");
}

OVERLAY_TEST(TheNewestFiftyClipsAreRemembered)
{
	Shelf shelf = filled(1);
	std::set<std::string> named;

	for (int i = 0; i < 60; i++) {
		std::string id = "c-" + std::to_string(i);

		shelf.take_cut(cut_of(id, "r-0"), PLENTY, START + std::chrono::hours(i));
		shelf.put_clip(id, {"", "D:/" + id + ".mp4", 28000, 1});
	}

	State state = state_at(shelf, 0);

	for (const overlay::clip::ClipItem &clip : state.clips) {
		named.insert(clip.id);
	}

	CHECK(state.clips.size() == 50);
	CHECK(!state.clips.empty() && state.clips[0].id == "c-59");
	CHECK(named.count("c-9") == 0);
	CHECK(named.count("c-10") == 1);
	CHECK(shelf.index().clips.size() == 50);
}

OVERLAY_TEST(TheNewestRawComesFirst)
{
	Shelf shelf = filled(3);
	State state = state_at(shelf, 600);

	CHECK(state.raws.size() == 3);
	CHECK(!state.raws.empty() && state.raws[0].id == "r-2");
}

/* OBS закрылся, пока сырой писался: следующий запуск судит файл сам. */
OVERLAY_TEST(TheIndexRemembersAnUnfinishedRaw)
{
	Shelf shelf = shelf_of();

	save(shelf, "r-1", 0);

	Index index = shelf.index();

	CHECK(index.raws.size() == 1);
	CHECK(!index.raws.empty() && !index.raws[0].ready);
	CHECK(!index.raws.empty() && index.raws[0].end_wall_ms == WALL);
}
