/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "clip_disk.hpp"

#include <algorithm>
#include <fstream>
#include <new>
#include <random>
#include <set>
#include <sstream>
#include <string>

#include "testing.hpp"

/* Файлы клипов на настоящем диске, во временной папке; резак и длина — подделки. */

namespace {

namespace fs = std::filesystem;

using overlay::clip::ClipRow;
using overlay::clip::Cut;
using overlay::clip::FileFacts;
using overlay::clip::Index;
using overlay::clip::MakeAsk;
using overlay::clip::Probe;
using overlay::clip::Shelf;
using overlay::clip::ShelfAsk;
using overlay::clip::Window;

const long long WALL = 1766480000000;
const long long DAY_MS = 24LL * 60 * 60 * 1000;

/* Home — временная папка теста: в ней «настройки плагина» и «видео» стримера с кириллицей в пути. */
struct Home {
	fs::path root;
	fs::path shelf;
	fs::path videos;

	Home()
	{
		std::random_device random;

		root = fs::temp_directory_path() / ("clip-disk-" + std::to_string(random()));
		shelf = root / "config" / "clips";
		videos = root / fs::u8path("Видео Ölmas");
		fs::create_directories(videos);
	}

	~Home() { fs::remove_all(root); }
};

void put(const fs::path &file, const std::string &text = "film")
{
	fs::create_directories(file.parent_path());
	std::ofstream(file, std::ios::binary) << text;
}

std::string read(const fs::path &file)
{
	std::ifstream stream(file, std::ios::binary);
	std::stringstream text;

	text << stream.rdbuf();

	return text.str();
}

std::set<std::string> names_in(const fs::path &folder)
{
	std::set<std::string> names;

	if (!fs::exists(folder)) {
		return names;
	}

	for (const fs::directory_entry &entry : fs::directory_iterator(folder)) {
		names.insert(entry.path().filename().u8string());
	}

	return names;
}

/* probed — подделка длины: файл со словом `broken` не читается, прочие — 119 с. */
Probe probed(const fs::path &file)
{
	return read(file) == "broken" ? Probe{"format", 0} : Probe{"", 119000};
}

/* looked — взгляд на сырой без повторов: его в этих тестах никто не держит. */
FileFacts looked(const fs::path &file, const overlay::clip::ProbeFile &probe_file = probed)
{
	std::atomic<bool> stop{false};

	return overlay::clip::look_at_raw({file, probe_file}, 1, stop);
}

Cut copied(const fs::path &raw, const fs::path &target, const Window &window, const std::atomic<bool> &)
{
	put(target, read(raw));

	return {"", window.ms, static_cast<long long>(fs::file_size(target))};
}

Index index_of(std::vector<overlay::clip::RawRow> raws, std::vector<overlay::clip::ClipRow> clips = {})
{
	Index index;

	index.raws = std::move(raws);
	index.clips = std::move(clips);

	return index;
}

/* held — резак, чью половину держит чужая программа: папку с файлом внутри удалить не выходит. */
overlay::clip::CutFile held(const fs::path &half)
{
	return [half](const fs::path &, const fs::path &, const Window &, const std::atomic<bool> &) {
		put(half / "held");

		return Cut{"write", 0, 0};
	};
}

/* shelf_ask — просьба запуска прочесть полку: индекс в этих тестах никто не держит. */
ShelfAsk shelf_ask(const Home &home)
{
	ShelfAsk ask;

	ask.folder = home.shelf;
	ask.wall_ms = WALL;
	ask.probe_file = probed;
	ask.pause = [] {
	};

	return ask;
}

/* opened — запуск: полка, какой её помнит индекс, и следом уборка половин. */
Index opened(const Home &home)
{
	std::atomic<bool> stop{false};
	Index index = overlay::clip::read_shelf(shelf_ask(home), stop).value_or(Index());

	overlay::clip::clear_halves(home.shelf);

	return index;
}

/* states_of — какими клипы назовёт событие. */
std::vector<std::string> states_of(const Shelf &shelf)
{
	overlay::clip::State state;
	std::vector<std::string> states;

	shelf.fill(state, {});

	for (const overlay::clip::ClipItem &clip : state.clips) {
		states.push_back(clip.state);
	}

	return states;
}

MakeAsk ask_of(const Home &home)
{
	MakeAsk ask;

	ask.raw.file = home.shelf / "raw-r-1.mp4";
	ask.folder = home.videos / "overlay.uz";
	ask.stem = "2026-12-23 21-40 Клатч";
	ask.window = {1000, 28000};

	return ask;
}

} // namespace

OVERLAY_TEST(AnAbsentShelfIsEmptyAndStaysAbsent)
{
	Home home;

	Index index = opened(home);

	CHECK(index.raws.empty());
	CHECK(index.clips.empty());
	CHECK(!fs::exists(home.shelf));
	CHECK(overlay::clip::write_index(home.shelf, index_of({{"r-1", WALL, 1, 1, true}})).empty());
}

OVERLAY_TEST(TheIndexIsWrittenBesideAndRenamed)
{
	Home home;

	std::string fault = overlay::clip::write_index(home.shelf, index_of({{"r-1", WALL, 119000, 4, true}}));

	put(home.shelf / "raw-r-1.mp4");

	Index index = opened(home);

	CHECK(fault.empty());
	CHECK(names_in(home.shelf) == std::set<std::string>({"index.json", "raw-r-1.mp4"}));
	CHECK(index.raws.size() == 1);
	CHECK(!index.raws.empty() && index.raws[0].ms == 119000);
}

/* Полный диск — `/dev/full` под именем нового индекса: запись туда не проходит, а прежний индекс цел. */
OVERLAY_TEST(AnIndexThatWasNotWrittenLeavesTheOldOne)
{
	Home home;
	fs::path file = home.shelf / "index.json";

	overlay::clip::write_index(home.shelf, index_of({{"r-1", WALL, 119000, 4, true}}));

	std::string before = read(file);

	fs::create_symlink("/dev/full", home.shelf / "index.json.new");

	std::string fault = overlay::clip::write_index(home.shelf, index_of({{"r-2", WALL, 5000, 4, true}}));
	bool plain = fs::is_regular_file(fs::symlink_status(file));

	CHECK(fault == "write");
	CHECK(plain);
	CHECK(plain && !before.empty() && read(file) == before);
	CHECK(names_in(home.shelf) == std::set<std::string>({"index.json"}));
}

/* Закрытый флаг не оставляет на диске ничего: ни индекса, ни пустой папки. */
OVERLAY_TEST(AnEmptyIndexLeavesNoFolderBehind)
{
	Home home;

	overlay::clip::write_index(home.shelf, index_of({{"r-1", WALL, 1, 1, true}}));

	bool there = fs::exists(home.shelf);
	std::string fault = overlay::clip::write_index(home.shelf, Index());

	CHECK(there);
	CHECK(fault.empty());
	CHECK(!fs::exists(home.shelf));
}

/* Файл не убирается: здесь под его именем занятая папка, у Windows — файл, который держит другая программа. */
OVERLAY_TEST(AnEmptyIndexWhoseFileStaysIsNamedSo)
{
	Home home;

	put(home.shelf / "index.json" / "held");

	CHECK(overlay::clip::write_index(home.shelf, Index()) == "remove");
}

/* Индекс пишется после каждой перемены: на полном диске журнал OBS слышит о каждой причине один раз. */
OVERLAY_TEST(EachReasonOfAnUnsavedIndexIsSaidOnce)
{
	overlay::clip::UnsavedLines unsaved;

	std::string saved = unsaved.index("");
	std::string first = unsaved.index("write");
	std::string again = unsaved.index("write");
	std::string saved_later = unsaved.index("");
	std::string later = unsaved.index("write");
	std::string other = unsaved.index("replace");

	CHECK(saved.empty());
	CHECK(first == "the index was not saved (write)");
	CHECK(again.empty());
	CHECK(saved_later.empty());
	CHECK(later.empty());
	CHECK(other == "the index was not saved (replace)");
}

OVERLAY_TEST(TheListOfHalvesHasReasonsOfItsOwn)
{
	overlay::clip::UnsavedLines unsaved;

	unsaved.index("write");

	std::string first = unsaved.halves("write");
	std::string again = unsaved.halves("write");

	CHECK(first == "the list of halves was not saved (write)");
	CHECK(again.empty());
}

OVERLAY_TEST(ABrokenIndexSweepsOurRawsAndNothingElse)
{
	Home home;

	put(home.shelf / "index.json", "{\"raws\":[");
	put(home.shelf / "raw-r-1.mp4");
	put(home.shelf / "raw-tail-7.mp4");
	put(home.shelf / "raw-R.mp4");
	put(home.shelf / "holiday.mp4");
	put(home.root / "config" / "raw-r-2.mp4");

	Index index = opened(home);
	std::set<std::string> left = names_in(home.shelf);

	CHECK(index.raws.empty());
	CHECK(left.count("raw-r-1.mp4") == 0);
	CHECK(left.count("raw-tail-7.mp4") == 0);
	CHECK(left.count("raw-R.mp4") == 1);
	CHECK(left.count("holiday.mp4") == 1);
	CHECK(fs::exists(home.root / "config" / "raw-r-2.mp4"));
}

OVERLAY_TEST(OldAndMissingRawsLeaveTheShelfAtTheStart)
{
	Home home;

	overlay::clip::write_index(home.shelf, index_of({
						       {"new", WALL - 6 * DAY_MS, 119000, 4, true},
						       {"old", WALL - 7 * DAY_MS, 119000, 4, true},
						       {"lost", WALL, 119000, 4, true},
					       }));
	put(home.shelf / "raw-new.mp4");
	put(home.shelf / "raw-old.mp4");

	Index index = opened(home);

	CHECK(index.raws.size() == 1);
	CHECK(!index.raws.empty() && index.raws[0].id == "new");
	CHECK(names_in(home.shelf).count("raw-old.mp4") == 0);
	CHECK(names_in(home.shelf).count("raw-new.mp4") == 1);
}

/* OBS закрылся посреди записи: файл дописан — он сырой, нет — его нет. */
OVERLAY_TEST(AnUnfinishedRawIsJudgedAtTheNextStart)
{
	Home home;

	overlay::clip::write_index(home.shelf, index_of({{"whole", WALL, 0, 0, false}, {"half", WALL, 0, 0, false}}));
	put(home.shelf / "raw-whole.mp4", "film");
	put(home.shelf / "raw-half.mp4", "broken");

	Index index = opened(home);

	CHECK(index.raws.size() == 1);
	CHECK(!index.raws.empty() && index.raws[0].id == "whole");
	CHECK(!index.raws.empty() && index.raws[0].ready);
	CHECK(!index.raws.empty() && index.raws[0].ms == 119000);
	CHECK(!index.raws.empty() && index.raws[0].bytes == 4);
	CHECK(names_in(home.shelf).count("raw-half.mp4") == 0);
}

/*
 * Пока OBS не работал, один клип стример удалил, а другой вернул на место. Папка с ними бывает сетевой и отвечает
 * секунды, поэтому первое событие говорит по памяти индекса, а поправляет его взгляд на файлы.
 */
OVERLAY_TEST(TheFirstStateRemembersTheClipsAndTheLookCorrectsIt)
{
	Home home;
	Shelf shelf;
	std::atomic<bool> stop{false};
	fs::path back = home.videos / "back.mp4";

	put(back);
	overlay::clip::write_index(home.shelf,
				   index_of({}, {{"c-1", (home.videos / "away.mp4").u8string(), 28000, 4, false},
						 {"c-2", back.u8string(), 28000, 4, true}}));
	shelf.load(opened(home));

	std::vector<std::string> remembered = states_of(shelf);
	bool changed = shelf.see_clips(overlay::clip::look_at_clips(shelf.index().clips, overlay::clip::is_file, stop));

	CHECK(remembered == std::vector<std::string>({"ready", "gone"}));
	CHECK(changed);
	CHECK(states_of(shelf) == std::vector<std::string>({"gone", "ready"}));
}

/* OBS закрывают, пока запуск спрашивает о файлах: выход ждёт одного ответа, а прочие клипы остаются, какими были. */
OVERLAY_TEST(AnExitEndsTheLookOfTheStart)
{
	Home home;
	Shelf shelf;
	std::atomic<bool> stop{false};
	int asked = 0;

	overlay::clip::write_index(home.shelf, index_of({}, {{"c-1", "one.mp4", 28000, 4, false},
							     {"c-2", "two.mp4", 28000, 4, false},
							     {"c-3", "three.mp4", 28000, 4, true}}));
	shelf.load(opened(home));
	shelf.see_clips(overlay::clip::look_at_clips(
		shelf.index().clips,
		[&stop, &asked](const fs::path &) {
			stop = true;
			asked++;

			return false;
		},
		stop));

	CHECK(asked == 1);
	CHECK(states_of(shelf) == std::vector<std::string>({"gone", "ready", "gone"}));
}

OVERLAY_TEST(TheLookAtClipsNamesThoseWhoseFilesAreThere)
{
	Home home;
	std::atomic<bool> stop{false};
	fs::path here = home.videos / "here.mp4";
	std::vector<ClipRow> clips = {{"c-1", here.u8string(), 28000, 4, false},
				      {"c-2", (home.videos / "away.mp4").u8string(), 28000, 4, false}};

	put(here);

	overlay::clip::Shelf::ClipLook look = overlay::clip::look_at_clips(clips, overlay::clip::is_file, stop);

	CHECK(look.asked == std::vector<std::string>({"c-1", "c-2"}));
	CHECK(look.present == std::vector<std::string>({"c-1"}));
}

OVERLAY_TEST(ALookCutShortNamesOnlyTheFilesItReached)
{
	std::atomic<bool> stop{false};
	std::vector<ClipRow> clips = {{"c-1", "one.mp4", 28000, 4, false}, {"c-2", "two.mp4", 28000, 4, false}};
	int checked = 0;

	overlay::clip::Shelf::ClipLook look = overlay::clip::look_at_clips(
		clips,
		[&stop, &checked](const fs::path &) {
			stop = true;
			checked++;

			return true;
		},
		stop);

	CHECK(checked == 1);
	CHECK(look.asked == std::vector<std::string>({"c-1"}));
	CHECK(look.present == std::vector<std::string>({"c-1"}));
}

OVERLAY_TEST(RemovingRawsTouchesOnlyTheNamedOnes)
{
	Home home;

	put(home.shelf / "raw-r-1.mp4");
	put(home.shelf / "raw-r-2.mp4");
	put(home.root / "config" / "x.mp4");

	fs::create_directories(home.shelf / "raw-");

	overlay::clip::remove_raws(home.shelf, {"r-1", "/../../x", "r-9"});

	fs::remove(home.shelf / "raw-");

	CHECK(names_in(home.shelf) == std::set<std::string>({"raw-r-2.mp4"}));
	CHECK(fs::exists(home.root / "config" / "x.mp4"));
}

OVERLAY_TEST(RemovingAllRawsLeavesForeignFiles)
{
	Home home;

	put(home.shelf / "raw-r-1.mp4");
	put(home.shelf / "raw-r-2.mp4");
	put(home.shelf / "notes.txt");

	overlay::clip::remove_all_raws(home.shelf);

	CHECK(names_in(home.shelf) == std::set<std::string>({"notes.txt"}));
}

OVERLAY_TEST(ARawIsReadyOnlyWhenItReads)
{
	Home home;

	put(home.shelf / "raw-good.mp4", "film!");
	put(home.shelf / "raw-bad.mp4", "broken");

	FileFacts good = looked(home.shelf / "raw-good.mp4");
	FileFacts bad = looked(home.shelf / "raw-bad.mp4");
	FileFacts none = looked(home.shelf / "raw-none.mp4");

	CHECK(good.reason.empty());
	CHECK(good.ms == 119000);
	CHECK(good.bytes == 5);
	CHECK(bad.reason == "format");
	CHECK(none.reason == "missing");
}

OVERLAY_TEST(AClipLandsInTheStreamersFolder)
{
	Home home;
	std::atomic<bool> stop{false};

	put(home.shelf / "raw-r-1.mp4", "film");

	FileFacts first = overlay::clip::make_clip(ask_of(home), copied, stop);
	FileFacts second = overlay::clip::make_clip(ask_of(home), copied, stop);

	CHECK(first.reason.empty());
	CHECK(first.ms == 28000);
	CHECK(first.bytes == 4);
	CHECK(first.path == (home.videos / "overlay.uz" / fs::u8path("2026-12-23 21-40 Клатч.mp4")).u8string());
	CHECK(names_in(home.videos / "overlay.uz") ==
	      std::set<std::string>({"2026-12-23 21-40 Клатч.mp4", "2026-12-23 21-40 Клатч (2).mp4"}));
	CHECK(second.reason.empty());
}

OVERLAY_TEST(TheCuttersReasonReachesTheClip)
{
	Home home;
	std::atomic<bool> stop{false};

	put(home.shelf / "raw-r-1.mp4");

	for (const char *reason : {"read", "format", "write", "empty", "stopped"}) {
		overlay::clip::CutFile failing = [reason](const fs::path &, const fs::path &, const Window &,
							  const std::atomic<bool> &) {
			return Cut{reason, 0, 0};
		};
		FileFacts facts = overlay::clip::make_clip(ask_of(home), failing, stop);

		CHECK(facts.reason == reason);
		CHECK(facts.path.empty());
	}
}

/* Резка стояла в очереди, а OBS уже выходит: резак не зовётся вовсе. */
OVERLAY_TEST(AStoppedCutNeverBegins)
{
	Home home;
	std::atomic<bool> stop{true};
	int cuts = 0;
	overlay::clip::CutFile counting = [&cuts](const fs::path &, const fs::path &, const Window &,
						  const std::atomic<bool> &) {
		cuts++;

		return Cut{"", 1, 1};
	};

	FileFacts facts = overlay::clip::make_clip(ask_of(home), counting, stop);

	CHECK(facts.reason == "stopped");
	CHECK(cuts == 0);
	CHECK(names_in(home.videos).empty());
}

/* Сырой больше, чем свободно на диске: файл разреженный, места он не занимает. */
OVERLAY_TEST(AWriteThatFailsOnAFullDiskIsNamedSpace)
{
	Home home;
	std::atomic<bool> stop{false};
	overlay::clip::CutFile failing = [](const fs::path &, const fs::path &, const Window &,
					    const std::atomic<bool> &) {
		return Cut{"write", 0, 0};
	};

	put(home.shelf / "raw-r-1.mp4");
	fs::resize_file(home.shelf / "raw-r-1.mp4", overlay::clip::free_bytes(home.shelf) + (1LL << 30));

	CHECK(overlay::clip::make_clip(ask_of(home), failing, stop).reason == "space");
}

/* Резка бросила: клип назван неудачным, а не режется вечно. */
OVERLAY_TEST(AThrowingCutIsAFailedClip)
{
	Home home;
	std::atomic<bool> stop{false};
	overlay::clip::CutFile throwing = [](const fs::path &, const fs::path &, const Window &,
					     const std::atomic<bool> &) -> Cut {
		throw std::bad_alloc();
	};

	put(home.shelf / "raw-r-1.mp4");

	CHECK(overlay::clip::make_clip(ask_of(home), throwing, stop).reason == "write");
	CHECK(names_in(home.shelf) == std::set<std::string>({"raw-r-1.mp4"}));
}

/* Кончилась память — о самом файле это ничего не говорит: он не прочитан, а не негоден. */
OVERLAY_TEST(AThrowingProbeLeavesTheRawUnread)
{
	Home home;

	put(home.shelf / "raw-r-1.mp4");

	FileFacts facts = looked(home.shelf / "raw-r-1.mp4", [](const fs::path &) -> Probe { throw std::bad_alloc(); });

	CHECK(facts.reason == overlay::clip::UNREAD_REASON);
}

/*
 * OBS убили посреди резки: `.part` остался у стримера. Записка в папке сырых называет именно его, и следующий запуск
 * убирает только его.
 */
OVERLAY_TEST(AHalfOfAClipLeftByAKilledObsGoesAtTheNextStart)
{
	Home home;
	std::atomic<bool> stop{false};
	fs::path clips = home.videos / "overlay.uz";
	fs::path half = clips / fs::u8path("2026-12-23 21-40 Клатч.mp4.part");
	std::string note;
	overlay::clip::CutFile noting = [&note, &home](const fs::path &, const fs::path &target, const Window &window,
						       const std::atomic<bool> &) {
		note = read(home.shelf / overlay::clip::CUTTING_FILE);
		put(target);

		return Cut{"", window.ms, 4};
	};

	put(home.shelf / "raw-r-1.mp4");
	overlay::clip::make_clip(ask_of(home), noting, stop);

	bool cleared = !fs::exists(home.shelf / overlay::clip::CUTTING_FILE);

	put(home.shelf / overlay::clip::CUTTING_FILE, note);
	put(half);
	put(clips / "download.mp4.part");
	opened(home);

	CHECK(cleared);
	CHECK(!fs::exists(half));
	CHECK(!fs::exists(home.shelf / overlay::clip::CUTTING_FILE));
	CHECK(names_in(clips) == std::set<std::string>({"2026-12-23 21-40 Клатч.mp4", "download.mp4.part"}));
}

OVERLAY_TEST(AHalfThatCannotBeRemovedStaysInTheNoteUntilItIsGone)
{
	Home home;
	std::atomic<bool> stop{false};
	fs::path half = home.videos / "overlay.uz" / fs::u8path("2026-12-23 21-40 Клатч.mp4.part");

	put(home.shelf / "raw-r-1.mp4");
	overlay::clip::make_clip(ask_of(home), held(half), stop);

	std::string after_cut = read(home.shelf / overlay::clip::CUTTING_FILE);

	opened(home);

	std::string after_start = read(home.shelf / overlay::clip::CUTTING_FILE);

	fs::remove(half / "held");
	opened(home);

	CHECK(after_cut == half.u8string());
	CHECK(after_start == half.u8string());
	CHECK(!fs::exists(half));
	CHECK(!fs::exists(home.shelf / overlay::clip::CUTTING_FILE));
}

OVERLAY_TEST(TheNextCutRemembersAnEarlierHalf)
{
	Home home;
	std::atomic<bool> stop{false};
	fs::path half = home.videos / "overlay.uz" / fs::u8path("2026-12-23 21-40 Клатч.mp4.part");
	std::string during;
	overlay::clip::CutFile noting = [&during, &home](const fs::path &, const fs::path &target, const Window &window,
							 const std::atomic<bool> &) {
		during = read(home.shelf / overlay::clip::CUTTING_FILE);
		put(target);

		return Cut{"", window.ms, 4};
	};
	MakeAsk other = ask_of(home);

	other.stem = "2026-12-23 21-50 ACE";
	put(home.shelf / "raw-r-1.mp4");
	overlay::clip::make_clip(ask_of(home), held(half), stop);
	overlay::clip::make_clip(other, noting, stop);

	std::string both = during;
	std::string after = read(home.shelf / overlay::clip::CUTTING_FILE);

	fs::remove(half / "held");
	overlay::clip::make_clip(other, noting, stop);

	CHECK(both == half.u8string() + "\n" + (half.parent_path() / "2026-12-23 21-50 ACE.mp4.part").u8string());
	CHECK(after == half.u8string());
	CHECK(!fs::exists(half));
	CHECK(!fs::exists(home.shelf / overlay::clip::CUTTING_FILE));
}

/* Половина лежит в папке стримера, а та бывает сетевой: чтение полки её не трогает, уборка — отдельный шаг. */
OVERLAY_TEST(TheReadingOfTheShelfLeavesTheHalvesToTheirOwnStep)
{
	Home home;
	std::atomic<bool> stop{false};
	fs::path half = home.videos / "ACE.mp4.part";

	put(half);
	put(home.shelf / overlay::clip::CUTTING_FILE, half.u8string());
	overlay::clip::read_shelf(shelf_ask(home), stop);

	bool left_by_the_reading = fs::exists(half) && fs::exists(home.shelf / overlay::clip::CUTTING_FILE);

	overlay::clip::clear_halves(home.shelf);

	CHECK(left_by_the_reading);
	CHECK(!fs::exists(half));
	CHECK(!fs::exists(home.shelf / overlay::clip::CUTTING_FILE));
}

/* Диск с записями вынут посреди резки: где половина, неизвестно, и записка ждёт, пока он вернётся. */
OVERLAY_TEST(AHalfOnADiskThatIsAwayStaysInTheNote)
{
	Home home;
	fs::path half = home.videos / "usb" / "overlay.uz" / "ACE.mp4.part";

	put(home.shelf / overlay::clip::CUTTING_FILE, half.u8string());
	opened(home);

	bool kept = fs::exists(home.shelf / overlay::clip::CUTTING_FILE);

	put(half);
	opened(home);

	CHECK(kept);
	CHECK(!fs::exists(half));
	CHECK(!fs::exists(home.shelf / overlay::clip::CUTTING_FILE));
}

/* Записка испорчена или подменена: удаляется только половина клипа, готовый файл — никогда. */
OVERLAY_TEST(ANoteAboutAnythingButAHalfDeletesNothing)
{
	Home home;
	fs::path film = home.videos / "film.mp4";

	put(film);
	put(home.shelf / overlay::clip::CUTTING_FILE, film.u8string());
	opened(home);

	CHECK(fs::exists(film));
	CHECK(!fs::exists(home.shelf / overlay::clip::CUTTING_FILE));
}

OVERLAY_TEST(AFolderThatCannotBeMadeIsAWriteFailure)
{
	Home home;
	std::atomic<bool> stop{false};
	MakeAsk ask = ask_of(home);

	put(home.shelf / "raw-r-1.mp4");
	put(home.videos / "file");
	ask.folder = home.videos / "file" / "overlay.uz";

	CHECK(overlay::clip::make_clip(ask, copied, stop).reason == "write");
}

OVERLAY_TEST(TheFreeSpaceIsKnownBeforeTheFolderExists)
{
	Home home;

	long long there = overlay::clip::free_bytes(home.videos);
	long long absent = overlay::clip::free_bytes(home.shelf / "deeper");

	CHECK(there > 0);
	CHECK(absent > 0);
	CHECK(overlay::clip::free_bytes("") == 0);
}

OVERLAY_TEST(ClipsLieBesideTheRecordingsOrInVideos)
{
	Home home;
	fs::path records = home.root / fs::u8path("Записи");
	std::string videos = home.videos.u8string();

	fs::create_directories(records);

	CHECK(overlay::clip::clips_folder(records.u8string(), videos) == records / "overlay.uz");
	CHECK(overlay::clip::clips_folder("", videos) == home.videos / "overlay.uz");
	CHECK(overlay::clip::clips_folder("rtmp://live.example/app", videos) == home.videos / "overlay.uz");
	CHECK(overlay::clip::clips_folder((home.root / "away").u8string(), videos) == home.videos / "overlay.uz");
	CHECK(overlay::clip::clips_folder(".", videos) == home.videos / "overlay.uz");
}
