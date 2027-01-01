/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "clip_name.hpp"

#include <cstdlib>
#include <ctime>
#include <fstream>
#include <random>
#include <regex>
#include <string>

#include "testing.hpp"

/* Имя готового клипа: что бы ни прислал сервер, файл остаётся в своей папке, а имя читается. */

namespace {

namespace fs = std::filesystem;

const char *const FORBIDDEN = "/\\:*?\"<>|%"; // чего не должно быть в имени ни под Windows, ни под Linux

/* Folder — пустая временная папка на один тест. */
struct Folder {
	fs::path path;

	Folder()
	{
		std::random_device random;

		path = fs::temp_directory_path() / ("clip-name-" + std::to_string(random()));
		fs::create_directories(path);
	}

	~Folder() { fs::remove_all(path); }

	void put(const std::string &name) const { std::ofstream(path / name) << "x"; }
};

std::string repeated(const std::string &piece, size_t times)
{
	std::string text;

	for (size_t i = 0; i < times; i++) {
		text += piece;
	}

	return text;
}

/* wall_of — местные дата и время → мс от эпохи. */
long long wall_of(int hour, int minute)
{
	std::tm local = {};

	local.tm_year = 126;
	local.tm_mon = 11;
	local.tm_mday = 23;
	local.tm_hour = hour;
	local.tm_min = minute;
	local.tm_isdst = -1;

	return static_cast<long long>(std::mktime(&local)) * 1000;
}

/* tame — в имени нет ничего запретного, знаков управления, точки или пробела на конце. */
bool tame(const std::string &name)
{
	for (char symbol : name) {
		if (static_cast<unsigned char>(symbol) < 0x20) {
			return false;
		}
	}

	bool clean_end = name.empty() || (name.back() != '.' && name.back() != ' ');

	return clean_end && name.find_first_of(FORBIDDEN) == std::string::npos;
}

} // namespace

OVERLAY_TEST(ANameKeepsLatinCyrillicAndOurMarks)
{
	const std::string latin = "ACE Mirage 1-5, +2 (B) it's_ok!";
	const std::string uzbek = "Öyin Ğalaba Şar Çempion oʻyin maʼno";
	const std::string cyrillic = "Клатч · Анубис ёЎқҒҳ";

	CHECK(overlay::clip::clean_name(latin) == latin);
	CHECK(overlay::clip::clean_name(uzbek) == uzbek);
	CHECK(overlay::clip::clean_name(cyrillic) == cyrillic);
	CHECK(overlay::clip::clean_name("a/b") == "a b");
}

OVERLAY_TEST(EverythingElseBecomesOneSpace)
{
	CHECK(overlay::clip::clean_name("ACE\t\n🔥🔥 <Mirage>") == "ACE Mirage");
	CHECK(overlay::clip::clean_name("  a   b  ") == "a b");
	CHECK(overlay::clip::clean_name("../.. ACE") == "ACE");
	CHECK(overlay::clip::clean_name("a\u202Eb\u200Fc") == "a b c");
	CHECK(overlay::clip::clean_name("a×b÷c") == "a b c");
	CHECK(overlay::clip::clean_name("日本") == "");
	CHECK(overlay::clip::clean_name("") == "");
}

OVERLAY_TEST(NoNameOfTheServerLeavesTheFolder)
{
	Folder folder;
	const std::string attacks[] = {
		"../../../etc/passwd",
		"..\\..\\Windows\\System32\\x",
		"C:\\Windows\\win.ini",
		"/etc/passwd",
		"\\\\server\\share",
		"CON",
		"NUL.mp4",
		"name:stream",
		"a%CCYYb",
		"..",
		"....",
		std::string("a\0b", 3),
		repeated("../", 3000),
		repeated("Ы", 5000),
		"\xff\xfe\x80",
	};

	for (const std::string &attack : attacks) {
		std::string stem = overlay::clip::file_stem(wall_of(21, 40), attack);
		fs::path made = overlay::clip::free_path(folder.path, stem);

		CHECK(tame(stem));
		CHECK(made.parent_path() == folder.path);
		CHECK(made.lexically_normal() == made);
		CHECK(made.filename().string().size() <= 255);
		CHECK(made.extension() == ".mp4");
	}
}

OVERLAY_TEST(TheLocalDateStandsInFront)
{
	CHECK(overlay::clip::local_stamp(wall_of(21, 40)) == "2026-12-23 21-40");
	CHECK(overlay::clip::local_stamp(wall_of(3, 5)) == "2026-12-23 03-05");
	CHECK(overlay::clip::file_stem(wall_of(21, 40), "ACE Mirage") == "2026-12-23 21-40 ACE Mirage");
	CHECK(overlay::clip::file_stem(wall_of(21, 40), "CON") == "2026-12-23 21-40 CON");
	CHECK(overlay::clip::file_stem(wall_of(21, 40), "🔥") == "2026-12-23 21-40");
	CHECK(overlay::clip::file_stem(wall_of(21, 40), "end. .") == "2026-12-23 21-40 end");
}

OVERLAY_TEST(ANameIsCutBetweenCharacters)
{
	std::string latin = overlay::clip::clean_name(repeated("a", 200));
	std::string cyrillic = overlay::clip::clean_name(repeated("Ы", 5000));
	std::string at_space = overlay::clip::clean_name(repeated("a", 79) + " " + repeated("b", 50));

	CHECK(latin == repeated("a", 80));
	CHECK(cyrillic == repeated("Ы", 80));
	CHECK(at_space == repeated("a", 79));
}

OVERLAY_TEST(ATakenNameGetsANumber)
{
	Folder folder;

	fs::path first = overlay::clip::free_path(folder.path, "ACE");

	folder.put("ACE.mp4");

	fs::path second = overlay::clip::free_path(folder.path, "ACE");

	folder.put("ACE (2).mp4");

	fs::path third = overlay::clip::free_path(folder.path, "ACE");

	CHECK(first.filename() == "ACE.mp4");
	CHECK(second.filename() == "ACE (2).mp4");
	CHECK(third.filename() == "ACE (3).mp4");
}
