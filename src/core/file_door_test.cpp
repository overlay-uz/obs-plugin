/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "file_door.hpp"

#include <filesystem>
#include <fstream>
#include <random>
#include <set>
#include <string>

#include "testing.hpp"

/* Свои файлы: чего нет, что есть, но не читается, сколько раз плагин пробует ещё и что остаётся от неудачной записи. */

namespace {

namespace fs = std::filesystem;

using overlay::FileState;
using overlay::FileText;

/* Home — временная папка с кириллицей в пути. */
struct Home {
	fs::path root;

	Home()
	{
		std::random_device random;

		root = fs::temp_directory_path() / fs::u8path("настройки-" + std::to_string(random()));
		fs::create_directories(root);
	}

	~Home() { fs::remove_all(root); }
};

/* names_in — что лежит в папке. */
std::set<std::string> names_in(const fs::path &folder)
{
	std::set<std::string> names;

	for (const fs::directory_entry &entry : fs::directory_iterator(folder)) {
		names.insert(entry.path().filename().u8string());
	}

	return names;
}

/* Held — файл, который другая программа держит первые `held` чтений. */
struct Held {
	int held = 0;
	int reads = 0;
	int waits = 0;
	bool patient = true; // ждать ещё есть когда

	FileText read()
	{
		return read_with([this] {
			waits++;

			return patient;
		});
	}

	FileText read_with(const std::function<bool()> &wait)
	{
		return overlay::read_patiently(
			[this] {
				reads++;

				return reads > held ? FileText{FileState::Read, "text"}
						    : FileText{FileState::Unread, ""};
			},
			wait);
	}
};

} // namespace

OVERLAY_TEST(AFileOnTheDiskIsReadWhole)
{
	Home home;
	fs::path path = home.root / "config.json";

	std::ofstream(path, std::ios::binary) << "{\"token\": \"печать\"}\r\n";

	FileText file = overlay::read_file(path.u8string());

	CHECK(file.state == FileState::Read);
	CHECK(file.text == "{\"token\": \"печать\"}\r\n");
}

OVERLAY_TEST(AFileThatIsNotOnTheDiskIsAbsent)
{
	Home home;

	CHECK(overlay::read_file((home.root / "config.json").u8string()).state == FileState::Absent);
	CHECK(overlay::read_file((home.root / "gone" / "config.json").u8string()).state == FileState::Absent);
}

OVERLAY_TEST(APathThatCannotBeReadIsUnreadAndNotAbsent)
{
	Home home;
	fs::path path = home.root / "config.json";

	fs::create_directories(path);

	CHECK(overlay::read_file(path.u8string()).state == FileState::Unread);
}

/*
 * Файл ядра в `/sys`: размер у него — страница, а текста меньше. Так же читается файл, который в этот миг обрезали:
 * начало пришло, а конца нет.
 */
OVERLAY_TEST(AFileThatEndsBeforeItsSizeIsUnread)
{
	const char *const path = "/sys/devices/system/cpu/online";
	std::string text;

	std::getline(std::ifstream(path), text);

	FileText file = overlay::read_file(path);

	CHECK(!text.empty());
	CHECK(text.size() + 1 < fs::file_size(path));
	CHECK(file.state == FileState::Unread);
	CHECK(file.text.empty());
}

OVERLAY_TEST(AFileIsWrittenWholeAndNothingIsLeftBeside)
{
	Home home;
	fs::path path = home.root / "index.json";

	std::string first = overlay::write_file(path.u8string(), "a longer text of the first write");
	std::string second = overlay::write_file(path.u8string(), "второй\r\n");

	CHECK(first.empty());
	CHECK(second.empty());
	CHECK(overlay::read_file(path.u8string()).text == "второй\r\n");
	CHECK(names_in(home.root) == std::set<std::string>({"index.json"}));
}

/* Полный диск — `/dev/full` под именем нового файла: запись туда не проходит. */
OVERLAY_TEST(AWriteThatFailsLeavesTheOldFileWhole)
{
	Home home;
	fs::path path = home.root / "index.json";

	overlay::write_file(path.u8string(), "old");
	fs::create_symlink("/dev/full", home.root / "index.json.new");

	std::string fault = overlay::write_file(path.u8string(), "new");

	CHECK(fault == "write");
	CHECK(overlay::read_file(path.u8string()).text == "old");
	CHECK(names_in(home.root) == std::set<std::string>({"index.json"}));
}

/* Прежний файл не отдаёт места: здесь под его именем папка, у Windows — файл, который держит другая программа. */
OVERLAY_TEST(AFileThatCannotTakeItsPlaceLeavesNothingBeside)
{
	Home home;
	fs::path path = home.root / "index.json";

	fs::create_directories(path / "held");

	std::string fault = overlay::write_file(path.u8string(), "new");

	CHECK(fault == "replace");
	CHECK(names_in(home.root) == std::set<std::string>({"index.json"}));
}

OVERLAY_TEST(AFileInAFolderThatIsNotThereIsNotWritten)
{
	Home home;

	CHECK(overlay::write_file((home.root / "gone" / "index.json").u8string(), "new") == "write");
}

OVERLAY_TEST(AFileHeldForAMomentIsReadAsSoonAsItIsFree)
{
	Held file;

	file.held = 2;

	FileText read = file.read();

	CHECK(read.state == FileState::Read);
	CHECK(read.text == "text");
	CHECK(file.reads == 3);
	CHECK(file.waits == 2);
}

OVERLAY_TEST(AFileThatReadsAtOnceIsNeverWaitedFor)
{
	Held file;

	CHECK(file.read().state == FileState::Read);
	CHECK(file.reads == 1);
	CHECK(file.waits == 0);
}

/* Чтение при запуске держит окно OBS: пять чтений и четыре паузы — весь срок. */
OVERLAY_TEST(AHeldFileIsReadFiveTimesAndNoMore)
{
	Held file;

	file.held = 1'000;

	CHECK(file.read().state == FileState::Unread);
	CHECK(file.reads == 5);
	CHECK(file.waits == 4);
}

OVERLAY_TEST(NobodyReadsAHeldFileAgainWhenThereIsNoTimeToWait)
{
	Held file;

	file.held = 1'000;
	file.patient = false;

	CHECK(file.read().state == FileState::Unread);
	CHECK(file.reads == 1);
	CHECK(file.waits == 1);
}

/* Окно OBS ждёт оба файла запуска вместе: пока плагин ждал первый, время шло и у второго. */
OVERLAY_TEST(TwoHeldFilesOfAStartTakeThePausesOfOne)
{
	Held first;
	Held second;
	int rests = 0;
	overlay::StartPauses pauses([&rests] { rests++; });
	std::function<bool()> wait = [&pauses] {
		return pauses.wait();
	};

	first.held = 1'000;
	second.held = 1'000;

	CHECK(first.read_with(wait).state == FileState::Unread);
	CHECK(first.reads == 5);
	CHECK(rests == 4);
	CHECK(second.read_with(wait).state == FileState::Unread);
	CHECK(second.reads == 1);
	CHECK(rests == 4);
}

OVERLAY_TEST(AFileOfAStartThatReadsAtOnceLeavesThePausesToTheNext)
{
	Held first;
	Held second;
	int rests = 0;
	overlay::StartPauses pauses([&rests] { rests++; });
	std::function<bool()> wait = [&pauses] {
		return pauses.wait();
	};

	second.held = 4;

	CHECK(first.read_with(wait).state == FileState::Read);
	CHECK(second.read_with(wait).state == FileState::Read);
	CHECK(second.reads == 5);
	CHECK(rests == 4);
}
