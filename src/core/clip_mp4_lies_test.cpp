/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "clip_mp4.hpp"

#include <cstdio>

#include "clip_mp4_kit.hpp"
#include "testing.hpp"

/*
 * Лживые файлы: обрезанная таблица, счётчик без строк, размер бокса 0, 1 или больше родителя, место за концом файла.
 * Ответ всегда — причина, без падения, без файла и в памяти обычного файла; чтение за буфером ловит прогон с
 * `-fsanitize=address,undefined`.
 */

namespace {

using namespace overlay::clip_kit;
using overlay::clip::Cut;

const std::atomic<bool> GOING{false};
const uint32_t HUGE_COUNT = 0xFFFFFFFF;
const std::string STBL = "moov/trak/mdia/minf/stbl/";

std::string small_raw()
{
	VideoShape shape;

	shape.frames = 90;

	Track video = video_track(shape);
	Track sound = sound_track(140);

	video.chunks = {1, 2, 1, 3};
	sound.chunks = {2, 1};

	return raw_bytes({video, sound});
}

/* refused — резак и проба назвали одну причину, и рядом с исходником ничего не осталось. */
bool refused(const std::string &raw, const std::string &reason)
{
	Folder folder;
	std::filesystem::path file = folder.write("raw.mp4", raw);
	Cut cut = overlay::clip::cut(file, folder.path / "clip.mp4", {1500, 1000}, GOING);
	std::string probed = overlay::clip::probe(file).reason;
	bool alone = folder.names() == std::vector<std::string>{"raw.mp4"};

	if (cut.reason != reason || probed != reason || !alone) {
		std::printf("  cut «%s», probe «%s», wanted «%s»\n", cut.reason.c_str(), probed.c_str(),
			    reason.c_str());
	}

	return cut.reason == reason && probed == reason && alone;
}

/* with — файл, где в боксе `path` по сдвигу `inside` стоит `value`. */
std::string with(const std::string &path, size_t inside, uint32_t value)
{
	std::string raw = small_raw();
	Box box = box_at(raw, path);

	CHECK(box.size > inside + 3);
	put_number(raw, box.at + inside, value);

	return raw;
}

/* without — файл, где бокса `path` нет: на его месте `free` того же размера. */
std::string without(const std::string &path)
{
	return with(path, 4, 0x66726565);
}

const std::vector<std::string> COUNTED = {"stts", "ctts", "stss", "stsc", "stco"};

} // namespace

OVERLAY_TEST(TheSmallRawOfTheLiesIsGoodItself)
{
	Folder folder;
	Cut cut =
		overlay::clip::cut(folder.write("raw.mp4", small_raw()), folder.path / "clip.mp4", {1500, 1000}, GOING);

	CHECK(cut.reason.empty());
	CHECK(cut.ms == 1500);
}

OVERLAY_TEST(ACountWithoutItsRowsIsRefusedWithoutTakingMemory)
{
	long before = peak_kb();

	for (const std::string &name : COUNTED) {
		CHECK(refused(with(STBL + name, 12, HUGE_COUNT), "format"));
		CHECK(refused(with(STBL + name, 12, 0x2000'0001), "format"));
	}

	CHECK(refused(with(STBL + "stsz", 16, HUGE_COUNT), "format"));
	CHECK(refused(with("moov/trak/edts/elst", 12, HUGE_COUNT), "format"));
	CHECK(peak_kb() - before < MEMORY_LIMIT_KB);
}

OVERLAY_TEST(SamplesOfOneSizeAreCountedAgainstTheCap)
{
	long before = peak_kb();

	for (uint32_t count : {HUGE_COUNT, 0x0800'0000u, 1'000'001u}) {
		std::string sizes = std::string(4, '\0') + std::string("\0\0\0\x01", 4) + std::string(4, '\0');

		put_number(sizes, 8, count); // общий размер вместо таблицы: байтов под строки ложь не требует
		CHECK(refused(replaced(small_raw(), STBL + "stsz", sizes), "format"));
	}

	CHECK(peak_kb() - before < MEMORY_LIMIT_KB);
}

OVERLAY_TEST(ATableOneRowShortIsRefused)
{
	for (const std::string &name : COUNTED) {
		std::string raw = small_raw();
		Box box = box_at(raw, STBL + name);
		uint32_t rows = uint32_t(number_at(raw, box.at + 12, 4));

		CHECK(refused(with(STBL + name, 12, rows + 1), "format"));

		if (name != "stss") {
			CHECK(refused(with(STBL + name, 12, rows - 1), "format"));
		}
	}

	CHECK(refused(with(STBL + "stsz", 16, 91), "format"));
	CHECK(refused(with(STBL + "stsz", 16, 89), "format"));
}

OVERLAY_TEST(ARunOfAbsurdLengthIsRefused)
{
	CHECK(refused(with(STBL + "stts", 16, HUGE_COUNT), "format"));
	CHECK(refused(with(STBL + "ctts", 16, HUGE_COUNT), "format"));
	CHECK(refused(with(STBL + "stsc", 20, HUGE_COUNT), "format"));
	CHECK(refused(with(STBL + "stsc", 20, 0), "format"));
	CHECK(refused(with(STBL + "stsc", 16, 0), "format"));
	CHECK(refused(with(STBL + "stsc", 28, 1), "format"));
}

OVERLAY_TEST(AKeyframeNumberOutsideTheTrackIsRefused)
{
	CHECK(refused(with(STBL + "stss", 16, 0), "format"));
	CHECK(refused(with(STBL + "stss", 24, 91), "format"));
	CHECK(refused(with(STBL + "stss", 24, HUGE_COUNT), "format"));
	CHECK(refused(with(STBL + "stss", 12, 0), "format"));
}

OVERLAY_TEST(ASampleOutsideTheFileIsRefused)
{
	CHECK(refused(with(STBL + "stco", 16 + 40 * 4, HUGE_COUNT), "format"));
	CHECK(refused(with(STBL + "stsz", 20 + 40 * 4, HUGE_COUNT), "format"));
}

OVERLAY_TEST(SamplesThatShareBytesAreRefused)
{
	std::string raw = small_raw();
	size_t offsets = box_at(raw, STBL + "stco").at + 16;

	size_t chunks = size_t(number_at(raw, offsets - 4, 4));

	for (size_t i = 0; i < chunks; i++) {
		put_number(raw, offsets + i * 4, 60); // один кусок файла много раз раздул бы клип
	}

	Folder folder;
	Cut cut = overlay::clip::cut(folder.write("raw.mp4", raw), folder.path / "clip.mp4", {1500, 1000}, GOING);

	CHECK(cut.reason == "format");
	CHECK(folder.names() == std::vector<std::string>{"raw.mp4"});
}

OVERLAY_TEST(ABoxOfAFalseSizeIsRefusedAtEveryDepth)
{
	for (const char *path : {"moov", "moov/mvhd", "moov/trak", "moov/trak/mdia", "moov/trak/mdia/mdhd",
				 "moov/trak/mdia/minf", "moov/trak/mdia/minf/stbl", "moov/trak/mdia/minf/stbl/stsd",
				 "moov/trak/mdia/minf/stbl/stts", "moov/trak/mdia/minf/stbl/stco"}) {
		uint32_t size = uint32_t(box_at(small_raw(), path).size);

		for (uint32_t lie : {1u, 2u, 7u, 8u, 15u, HUGE_COUNT, 0x8000'0000u}) {
			CHECK(refused(with(path, 0, lie), "format"));
		}

		CHECK(refused(with(path, 0, size + 0x10'0000), "format"));

		if (std::string(path) != "moov") {
			CHECK(refused(with(path, 0, 0), "format"));
		}
	}
}

OVERLAY_TEST(AFileBoxOfAFalseSizeIsRefused)
{
	for (const char *path : {"ftyp", "free", "mdat"}) {
		for (uint32_t lie : {0u, 1u, 2u, 7u, HUGE_COUNT}) {
			CHECK(refused(with(path, 0, lie), "format"));
		}
	}
}

OVERLAY_TEST(AMissingBoxIsRefused)
{
	for (const char *path : {"moov", "moov/mvhd", "moov/trak/mdia", "moov/trak/tkhd", "moov/trak/mdia/mdhd",
				 "moov/trak/mdia/hdlr", "moov/trak/mdia/minf", "moov/trak/mdia/minf/stbl"}) {
		CHECK(refused(without(path), "format"));
	}

	for (const char *name : {"stsd", "stts", "stsc", "stsz", "stco"}) {
		CHECK(refused(without(STBL + name), "format"));
	}
}

OVERLAY_TEST(AZeroOrAbsurdClockIsRefused)
{
	CHECK(refused(with("moov/mvhd", 20, 0), "format"));
	CHECK(refused(with("moov/trak/mdia/mdhd", 20, 0), "format"));
	CHECK(refused(with("moov/trak/mdia/mdhd", 20, HUGE_COUNT), "format"));
	CHECK(refused(with(STBL + "stts", 20, HUGE_COUNT), "format"));
	CHECK(refused(with("moov/trak/edts/elst", 20, 0x7FFF'FFFF), "format"));
}

OVERLAY_TEST(ACutShortFileIsRefusedAtEveryLength)
{
	std::string raw = small_raw();

	for (size_t size = 0; size < raw.size(); size += size < 64 ? 1 : 37) {
		CHECK(refused(raw.substr(0, size), "format"));
	}

	CHECK(refused(raw.substr(0, raw.size() - 1), "format"));
}

OVERLAY_TEST(AMovieBoxOverTheCapIsRefusedUnread)
{
	Folder folder;
	std::string raw = small_raw();
	long before = peak_kb();

	put_number(raw, box_at(raw, "moov").at, 0x1000'0000); // 256 МиБ, и файл их вправду держит дырой

	std::filesystem::path file = folder.write("raw.mp4", raw);

	std::filesystem::resize_file(file, box_at(small_raw(), "moov").at + 0x1000'0000);
	CHECK(overlay::clip::probe(file).reason == "format");
	CHECK(peak_kb() - before < MEMORY_LIMIT_KB);
}

OVERLAY_TEST(AFileOfTinyBoxesIsRefused)
{
	std::string raw = small_raw().substr(0, box_at(small_raw(), "free").at);
	std::string tiny = std::string("\0\0\0\x08", 4) + "free";

	for (int i = 0; i < 1'000'000; i++) {
		raw += tiny;
	}

	CHECK(refused(raw, "format"));
}

OVERLAY_TEST(AnyByteOfTheTablesMayLie)
{
	std::string good = small_raw();
	Box movie = box_at(good, "moov");
	Folder folder;
	int odd = 0;

	for (size_t at = movie.at; at < movie.at + movie.size; at++) {
		for (int lie : {0x00, 0x7F, 0xFF}) {
			std::string raw = good;

			raw[at] = static_cast<char>(lie);

			Cut cut = overlay::clip::cut(folder.write("raw.mp4", raw), folder.path / "clip.mp4",
						     {1500, 1000}, GOING);
			bool made = folder.names().size() == 2;

			odd += made != cut.reason.empty() ? 1 : 0;
			odd += cut.reason != "" && cut.reason != "format" && cut.reason != "empty" ? 1 : 0;
			std::filesystem::remove(folder.path / "clip.mp4");
		}
	}

	CHECK(odd == 0);
}
