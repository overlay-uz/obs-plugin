/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "clip_disk.hpp"

#include <fcntl.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>

#include <csignal>
#include <fstream>
#include <functional>
#include <random>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "testing.hpp"

/*
 * Папка сырых, чей индекс, записку или недописанный сырой держит другая программа: что было, то и осталось, а чтение
 * повторяется.
 *
 * Заметки:
 * - «Держит» здесь — ссылка файла на самого себя: он есть, а открыть его нельзя даже суперпользователю.
 */

namespace {

namespace fs = std::filesystem;

using overlay::clip::Cut;
using overlay::clip::Index;
using overlay::clip::MakeAsk;
using overlay::clip::Probe;
using overlay::clip::RawRow;
using overlay::clip::Shelf;
using overlay::clip::ShelfAsk;
using overlay::clip::ShelfReads;
using overlay::clip::Window;

const long long WALL = 1766480000000;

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

/* LastStream — папки после прошлого эфира: два сырых, готовый клип, индекс о них и половина клипа с запиской. */
struct LastStream {
	fs::path root;
	fs::path shelf;
	fs::path index;
	fs::path note;
	fs::path half;
	fs::path unfinished; // сырой, посреди записи которого OBS закрылся: его нет, пока не позван `cut_short`

	LastStream()
	{
		std::random_device random;

		root = fs::temp_directory_path() / ("clip-held-" + std::to_string(random()));
		shelf = root / "config" / "clips";
		index = shelf / overlay::clip::INDEX_FILE;
		note = shelf / overlay::clip::CUTTING_FILE;
		half = root / fs::u8path("Видео") / "ACE.mp4.part";
		unfinished = shelf / "raw-r-2.mp4";

		Index last;

		last.raws = {{"tail-7", WALL, 119000, 4, true}, {"r-1", WALL, 119000, 4, true}};
		last.clips = {{"c-1", (root / fs::u8path("Видео") / "clutch.mp4").u8string(), 28000, 4, false}};
		put(shelf / "raw-tail-7.mp4");
		put(shelf / "raw-r-1.mp4");
		put(root / fs::u8path("Видео") / "clutch.mp4");
		put(half);
		put(note, half.u8string());
		overlay::clip::write_index(shelf, last);
	}

	~LastStream() { fs::remove_all(root); }

	/* cut_short — OBS закрылся, пока писался `r-2`: файл на месте, а строка в индексе недописанная. */
	void cut_short(long long end_wall_ms = WALL) const
	{
		Index last = overlay::clip::parse_index(read(index));

		last.raws.insert(last.raws.begin(), {"r-2", end_wall_ms, 0, 0, false});
		put(unfinished);
		overlay::clip::write_index(shelf, last);
	}

	/* hold, free — файл держит другая программа и отпускает его. */
	void hold(const fs::path &file) const
	{
		fs::rename(file, root / "held");
		fs::create_symlink(file, file);
	}

	void free(const fs::path &file) const
	{
		fs::remove(file);
		fs::rename(root / "held", file);
	}

	std::set<std::string> names() const
	{
		std::set<std::string> names;

		for (const fs::directory_entry &entry : fs::directory_iterator(shelf)) {
			names.insert(entry.path().filename().u8string());
		}

		return names;
	}

	/* read_shelf — запуск: чтение полки и, если она прочитана, уборка половин; `pause` — что случилось, пока он ждал. */
	std::optional<Index> read_shelf(const std::atomic<bool> &stop, std::function<void()> pause = [] {}) const
	{
		ShelfAsk ask;

		ask.folder = shelf;
		ask.wall_ms = WALL;
		ask.probe_file = [](const fs::path &file) {
			return std::ifstream(file).is_open() ? Probe{"", 119000} : Probe{"read", 0};
		};
		ask.pause = std::move(pause);

		std::optional<Index> index = overlay::clip::read_shelf(ask, stop);

		if (index.has_value()) {
			overlay::clip::clear_halves(shelf);
		}

		return index;
	}
};

const std::set<std::string> ALL_OF_IT = {"cutting.txt", "index.json", "raw-r-1.mp4", "raw-tail-7.mp4"};

/* row_of — строка сырого в индексе; её нет — пустая, без имени. */
RawRow row_of(const Index &index, const std::string &id)
{
	for (const RawRow &raw : index.raws) {
		if (raw.id == id) {
			return raw;
		}
	}

	return {};
}

/* KnifeCut — чем кончилась резка: причина неудачи, записка посреди неё и что слышно о записи записки. */
struct KnifeCut {
	std::string reason;
	std::string note;
	std::vector<std::string> unsaved;
};

/* cut_knife — вырезать ещё один клип из `r-1`. */
KnifeCut cut_knife(const LastStream &last, const std::atomic<bool> &stop)
{
	KnifeCut knife;
	MakeAsk ask;

	ask.raw.file = last.shelf / "raw-r-1.mp4";
	ask.folder = last.root / fs::u8path("Видео");
	ask.stem = "Knife";
	ask.window = {1000, 28000};
	ask.unsaved = [&knife](const std::string &fault) {
		knife.unsaved.push_back(fault);
	};

	knife.reason = overlay::clip::make_clip(
			       ask,
			       [&knife, &last](const fs::path &, const fs::path &target, const Window &window,
					       const std::atomic<bool> &) {
				       knife.note = overlay::clip::is_file(last.note) ? read(last.note) : "";
				       put(target);

				       return Cut{"", window.ms, 4};
			       },
			       stop)
			       .reason;

	return knife;
}

/*
 * SmallDisk — пока жив, ни один файл не длиннее `bytes`: место кончилось посреди записи.
 *
 * Заметки:
 * - Печатать, пока он жив, нельзя: файл с выводом прогона тоже не вырос бы.
 */
struct SmallDisk {
	rlimit before = {};

	explicit SmallDisk(rlim_t bytes)
	{
		::getrlimit(RLIMIT_FSIZE, &before);

		rlimit small = before;

		small.rlim_cur = bytes;
		std::signal(SIGXFSZ, SIG_IGN);
		::setrlimit(RLIMIT_FSIZE, &small);
	}

	~SmallDisk()
	{
		::setrlimit(RLIMIT_FSIZE, &before);
		std::signal(SIGXFSZ, SIG_DFL);
	}
};

} // namespace

OVERLAY_TEST(AnIndexThatCannotBeReadLeavesTheShelfAsItWas)
{
	LastStream last;
	std::atomic<bool> stop{false};

	last.hold(last.index);

	std::optional<Index> index = last.read_shelf(stop);

	CHECK(!index.has_value());
	CHECK(last.names() == ALL_OF_IT);
	CHECK(read(last.note) == last.half.u8string());
	CHECK(fs::exists(last.half));
}

OVERLAY_TEST(AnIndexHeldForAMomentIsReadByTheRetry)
{
	LastStream last;
	std::atomic<bool> stop{false};
	int pauses = 0;

	std::function<void()> free_at_the_second = [&last, &pauses] {
		if (++pauses == 2) {
			last.free(last.index);
		}
	};

	last.hold(last.index);

	Index index = last.read_shelf(stop, free_at_the_second).value_or(Index());

	CHECK(pauses == 2);
	CHECK(index.raws.size() == 2);
	CHECK(index.clips.size() == 1);
	CHECK(last.names().count("raw-r-1.mp4") == 1);
	CHECK(last.names().count("raw-tail-7.mp4") == 1);
}

OVERLAY_TEST(TheReadingOfAHeldIndexEndsAfterFourPauses)
{
	LastStream last;
	std::atomic<bool> stop{false};
	int pauses = 0;

	last.hold(last.index);

	CHECK(!last.read_shelf(stop, [&pauses] { pauses++; }).has_value());
	CHECK(pauses == 4);
}

/* OBS закрывают, а индекс держат: выход ждёт не больше одной паузы, и отпущенный индекс ему уже не нужен. */
OVERLAY_TEST(AnExitEndsTheWaitForAHeldIndex)
{
	LastStream last;
	std::atomic<bool> stop{false};
	std::atomic<bool> stopped{true};
	int pauses = 0;
	std::function<void()> exiting = [&last, &stop, &pauses] {
		stop = true;
		pauses++;
		last.free(last.index);
	};

	last.hold(last.index);

	bool read_after_the_exit = last.read_shelf(stopped, exiting).has_value();
	bool read_after_the_pause = last.read_shelf(stop, exiting).has_value();

	CHECK(!read_after_the_exit);
	CHECK(!read_after_the_pause);
	CHECK(pauses == 1);
	CHECK(last.names() == ALL_OF_IT);
}

OVERLAY_TEST(ANoteThatCannotBeReadIsLeftForTheNextStart)
{
	LastStream last;
	std::atomic<bool> stop{false};

	last.hold(last.note);

	bool is_read = last.read_shelf(stop).has_value();
	bool kept_at_the_start = last.names() == ALL_OF_IT;
	KnifeCut knife = cut_knife(last, stop);
	bool kept_by_the_cut = last.names() == ALL_OF_IT;

	last.free(last.note);
	last.read_shelf(stop);

	CHECK(is_read);
	CHECK(kept_at_the_start);
	CHECK(knife.reason.empty());
	CHECK(knife.unsaved == std::vector<std::string>({"read", "read"}));
	CHECK(kept_by_the_cut);
	CHECK(!fs::exists(last.half));
	CHECK(!fs::exists(last.note));
}

/*
 * Чьи половины в записке, резка не узнала: новая поверх стёрла бы их. Записка здесь — труба: прочесть её как файл
 * нельзя, а что её подменили или в неё написали, видно.
 */
OVERLAY_TEST(ACutNeverWritesOverANoteItCouldNotRead)
{
	LastStream last;
	std::atomic<bool> stop{false};
	char written = 0;

	fs::remove(last.note);

	bool made = ::mkfifo(last.note.c_str(), 0600) == 0;
	int pipe = ::open(last.note.c_str(), O_RDWR | O_NONBLOCK);
	KnifeCut knife = cut_knife(last, stop);
	bool is_written = ::read(pipe, &written, 1) == 1;
	bool is_replaced = !fs::is_fifo(fs::status(last.note));

	::close(pipe);

	CHECK(made);
	CHECK(knife.reason.empty());
	CHECK(!is_written);
	CHECK(!is_replaced);
}

/* Место кончилось посреди записки: прежние половины целы, резка идёт дальше, а о неудаче есть кому сказать. */
OVERLAY_TEST(ANoteThatWasNotWrittenKeepsTheHalvesItHad)
{
	LastStream last;
	std::atomic<bool> stop{false};
	KnifeCut knife;

	fs::remove(last.half);
	put(last.half / "held");

	{
		SmallDisk disk(16);

		knife = cut_knife(last, stop);
	}

	CHECK(knife.reason.empty());
	CHECK(knife.note == last.half.u8string());
	CHECK(knife.unsaved == std::vector<std::string>({"write", "write"}));
	CHECK(read(last.note) == last.half.u8string());
	CHECK(last.names() == ALL_OF_IT);
}

/* Что записано целиком, о том журнал молчит. */
OVERLAY_TEST(ACutWhoseNoteIsSavedSaysNothingOfIt)
{
	LastStream last;
	std::atomic<bool> stop{false};

	KnifeCut knife = cut_knife(last, stop);

	CHECK(knife.note == last.half.u8string() + "\n" + (last.half.parent_path() / "Knife.mp4.part").u8string());
	CHECK(knife.unsaved == std::vector<std::string>({"", ""}));
}

OVERLAY_TEST(AReadShelfIsNeverReadAgain)
{
	ShelfReads reads;

	bool unread_before_the_flag = reads.unread();
	bool first = reads.begin();
	bool meanwhile = reads.begin();
	bool timer = reads.end(true);

	CHECK(!unread_before_the_flag);
	CHECK(first);
	CHECK(!meanwhile);
	CHECK(!timer);
	CHECK(!reads.unread());
	CHECK(!reads.begin());
}

/* Между двумя срабатываниями таймера полку читает ещё и хвост эфира: второго таймера он не заводит. */
OVERLAY_TEST(AnUnreadShelfIsReadAgainByOneTimer)
{
	ShelfReads reads;

	reads.begin();

	bool timer = reads.end(false);
	bool unread = reads.unread();
	bool by_the_tail = reads.begin();
	bool second_timer = reads.end(false);

	reads.due();

	bool by_the_timer = reads.begin();
	bool next_timer = reads.end(false);

	reads.due();
	reads.begin();

	bool last_timer = reads.end(true);

	CHECK(timer);
	CHECK(unread);
	CHECK(by_the_tail);
	CHECK(!second_timer);
	CHECK(by_the_timer);
	CHECK(next_timer);
	CHECK(!last_timer);
	CHECK(!reads.unread());
	CHECK(!reads.begin());
}

/* OBS закрыли посреди записи, а при запуске файл держат: что в нём, неизвестно, и судит его следующее чтение. */
OVERLAY_TEST(AnUnfinishedRawThatCannotBeReadWaitsForTheNextReading)
{
	LastStream last;
	Shelf shelf;
	std::atomic<bool> stop{false};

	last.cut_short();
	last.hold(last.unfinished);

	Index held = last.read_shelf(stop).value_or(Index());
	bool kept = last.names().count("raw-r-2.mp4") == 1;

	shelf.load(held);
	overlay::clip::write_index(last.shelf, shelf.index());
	last.free(last.unfinished);

	Index freed = last.read_shelf(stop).value_or(Index());

	CHECK(kept);
	CHECK(row_of(held, "r-2").id == "r-2");
	CHECK(!row_of(held, "r-2").ready);
	CHECK(row_of(held, "r-1").ready);
	CHECK(row_of(freed, "r-2").ready);
	CHECK(row_of(freed, "r-2").ms == 119000);
	CHECK(row_of(freed, "r-2").bytes == 4);
}

OVERLAY_TEST(AnUnfinishedRawHeldForAMomentIsJudgedByTheRetry)
{
	LastStream last;
	std::atomic<bool> stop{false};
	int pauses = 0;

	std::function<void()> free_at_the_second = [&last, &pauses] {
		if (++pauses == 2) {
			last.free(last.unfinished);
		}
	};

	last.cut_short();
	last.hold(last.unfinished);

	Index index = last.read_shelf(stop, free_at_the_second).value_or(Index());

	CHECK(pauses == 2);
	CHECK(row_of(index, "r-2").ready);
}

OVERLAY_TEST(TheLookAtAHeldRawEndsAfterFourPauses)
{
	LastStream last;
	std::atomic<bool> stop{false};
	int pauses = 0;

	last.cut_short();
	last.hold(last.unfinished);

	Index index = last.read_shelf(stop, [&pauses] { pauses++; }).value_or(Index());

	CHECK(pauses == 4);
	CHECK(row_of(index, "r-2").id == "r-2");
}

OVERLAY_TEST(AnExitEndsTheWaitForAHeldRaw)
{
	LastStream last;
	std::atomic<bool> stop{false};
	int pauses = 0;

	last.cut_short();
	last.hold(last.unfinished);

	Index index = last.read_shelf(stop, [&stop, &pauses] {
				  stop = true;
				  pauses++;
			  }).value_or(Index());

	CHECK(pauses == 1);
	CHECK(row_of(index, "r-2").id == "r-2");
	CHECK(last.names().count("raw-r-2.mp4") == 1);
}

/* Готовый, что в этот миг не отдаёт и своих свойств, — не пропавший: уборка удалила бы целый сырой. */
OVERLAY_TEST(AReadyRawThatCannotBeLookedAtStaysReady)
{
	LastStream last;
	std::atomic<bool> stop{false};

	last.hold(last.shelf / "raw-r-1.mp4");

	Index index = last.read_shelf(stop).value_or(Index());

	CHECK(row_of(index, "r-1").ready);
	CHECK(last.names().count("raw-r-1.mp4") == 1);
}

/* Файла нет вовсе — ждать нечего: это не «держат», и строка уходит сразу. */
OVERLAY_TEST(AnUnfinishedRawWhoseFileIsAbsentLeavesTheShelf)
{
	LastStream last;
	std::atomic<bool> stop{false};
	int pauses = 0;

	last.cut_short();
	fs::remove(last.unfinished);

	Index index = last.read_shelf(stop, [&pauses] { pauses++; }).value_or(Index());

	CHECK(index.raws.size() == 2);
	CHECK(row_of(index, "r-2").id.empty());
	CHECK(pauses == 0);
}

/* Его держат всегда: через неделю он уходит по сроку, как любой сырой, и файл вместе с ним. */
OVERLAY_TEST(AnUnfinishedRawThatIsNeverReadLeavesByItsAge)
{
	LastStream last;
	std::atomic<bool> stop{false};

	last.cut_short(WALL - 7LL * 24 * 60 * 60 * 1000);
	last.hold(last.unfinished);

	Index index = last.read_shelf(stop).value_or(Index());

	CHECK(index.raws.size() == 2);
	CHECK(row_of(index, "r-2").id.empty());
	CHECK(last.names().count("raw-r-2.mp4") == 0);
}
