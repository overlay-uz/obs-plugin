/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "clip_mp4.hpp"

#include <chrono>
#include <thread>

#include "clip_mp4_kit.hpp"
#include "testing.hpp"

/*
 * Файлы вокруг клипа: `<target>.part` живёт только во время работы, после отказа или `stop` не остаётся ни его, ни
 * клипа, а чужой файл с тем же именем цел.
 */

namespace {

namespace fs = std::filesystem;

using namespace overlay::clip_kit;
using overlay::clip::Cut;

const std::atomic<bool> GOING{false};
const size_t LONG_COPY = 1024u * 1024 * 1024; // копия идёт заметно дольше, чем тест замечает `.part`

std::string plain_raw()
{
	VideoShape shape;

	shape.frames = 300;

	return raw_bytes({video_track(shape), sound_track(470)});
}

/* long_raw — исходник, где последний кадр картинки — гигабайт дыры: на диске места он не занимает. */
fs::path long_raw(const Folder &folder)
{
	VideoShape shape;

	shape.frames = 30;
	shape.between = 0;

	std::string raw = raw_bytes({video_track(shape)});
	size_t sizes = box_at(raw, "moov/trak/mdia/minf/stbl/stsz").at + 20;
	size_t offsets = box_at(raw, "moov/trak/mdia/minf/stbl/stco").at + 16;

	put_number(raw, sizes + 29 * 4, uint32_t(LONG_COPY));
	put_number(raw, offsets + 29 * 4, uint32_t(raw.size() + 8));
	raw += std::string("\x40\0\0\x08mdat", 8);

	fs::path file = folder.write("raw.mp4", raw);

	fs::resize_file(file, raw.size() + LONG_COPY);

	return file;
}

} // namespace

OVERLAY_TEST(AFinishedClipLeavesNoPart)
{
	Folder folder;
	fs::path raw = folder.write("raw.mp4", plain_raw());
	Cut cut = overlay::clip::cut(raw, folder.path / "2026-12-23 момент.mp4", {2000, 5000}, GOING);

	CHECK(cut.reason.empty());
	CHECK((folder.names() == std::vector<std::string>{"2026-12-23 момент.mp4", "raw.mp4"}));
	CHECK(folder.read("raw.mp4") == plain_raw());
}

OVERLAY_TEST(AStopBeforeTheWorkLeavesNothing)
{
	Folder folder;
	std::atomic<bool> stop{true};
	Cut cut =
		overlay::clip::cut(folder.write("raw.mp4", plain_raw()), folder.path / "clip.mp4", {2000, 5000}, stop);

	CHECK(cut.reason == "stopped");
	CHECK(folder.names() == std::vector<std::string>{"raw.mp4"});
}

OVERLAY_TEST(AStopInTheMiddleOfAGigabyteLeavesNothingAndTakesNoMemory)
{
	long before = peak_kb();
	Folder folder;
	fs::path raw = long_raw(folder);
	std::atomic<bool> stop{false};
	std::atomic<bool> done{false};
	bool seen = false;
	uintmax_t copied = 0;

	std::thread stopper([&] {
		while (!seen && !done) {
			seen = fs::exists(folder.path / "clip.mp4.part");
			std::this_thread::sleep_for(std::chrono::microseconds(200));
		}

		stop = true;

		while (!done) {
			std::error_code gone;
			uintmax_t size = fs::file_size(folder.path / "clip.mp4.part", gone);

			copied = gone ? copied : size;
		}
	});

	Cut cut = overlay::clip::cut(raw, folder.path / "clip.mp4", {0, 5000}, stop);

	done = true;
	stopper.join();

	CHECK(seen);
	CHECK(copied < LONG_COPY / 2);
	CHECK(cut.reason == "stopped");
	CHECK(peak_kb() - before < MEMORY_LIMIT_KB);
	CHECK(folder.names() == std::vector<std::string>{"raw.mp4"});
}

OVERLAY_TEST(ATargetInAMissingFolderIsAWriteFailure)
{
	Folder folder;
	Cut cut = overlay::clip::cut(folder.write("raw.mp4", plain_raw()), folder.path / "nowhere" / "clip.mp4",
				     {2000, 5000}, GOING);

	CHECK(cut.reason == "write");
	CHECK(folder.names() == std::vector<std::string>{"raw.mp4"});
}

OVERLAY_TEST(AFullDiskIsAWriteFailureAndLeavesNoPart)
{
	Folder folder;
	fs::path raw = folder.write("raw.mp4", plain_raw());

	fs::create_symlink("/dev/full", folder.path / "clip.mp4.part"); // каждая запись отвечает «нет места»

	Cut cut = overlay::clip::cut(raw, folder.path / "clip.mp4", {2000, 5000}, GOING);

	CHECK(cut.reason == "write");
	CHECK(folder.names() == std::vector<std::string>{"raw.mp4"});
}

/* Готовый файл держит чужая программа, и имени клипа он не получает: здесь это имя занимает папка с папкой внутри. */
OVERLAY_TEST(ABusyClipGetsItsNameOnceItIsFree)
{
	Folder folder;
	fs::path raw = folder.write("raw.mp4", plain_raw());
	fs::path target = folder.path / "clip.mp4";
	int pauses = 0;
	auto pause = [&pauses, &target] {
		pauses++;

		if (pauses == 3) {
			fs::remove_all(target);
		}
	};

	fs::create_directories(target / "inside");

	Cut cut = overlay::clip::cut_with(raw, target, {2000, 5000}, {GOING, pause});

	CHECK(cut.reason.empty());
	CHECK(pauses == 3);
	CHECK(fs::is_regular_file(target));
	CHECK((folder.names() == std::vector<std::string>{"clip.mp4", "raw.mp4"}));
}

OVERLAY_TEST(ATargetThatCannotBeReplacedIsAWriteFailureAndLeavesNoPart)
{
	Folder folder;
	fs::path raw = folder.write("raw.mp4", plain_raw());
	int pauses = 0;

	fs::create_directories(folder.path / "clip.mp4" / "inside");

	Cut cut = overlay::clip::cut_with(raw, folder.path / "clip.mp4", {2000, 5000}, {GOING, [&pauses] {
												pauses++;
											}});

	CHECK(cut.reason == "write");
	CHECK(pauses == overlay::clip::NAME_RETRIES);
	CHECK((folder.names() == std::vector<std::string>{"clip.mp4", "raw.mp4"}));
}

OVERLAY_TEST(TheWaitForABusyClipEndsWithObs)
{
	Folder folder;
	fs::path raw = folder.write("raw.mp4", plain_raw());
	std::atomic<bool> stop{false};
	int pauses = 0;
	auto pause = [&stop, &pauses] {
		pauses++;
		stop = true;
	};

	fs::create_directories(folder.path / "clip.mp4" / "inside");

	Cut cut = overlay::clip::cut_with(raw, folder.path / "clip.mp4", {2000, 5000}, {stop, pause});

	CHECK(cut.reason == "stopped");
	CHECK(pauses == 1);
	CHECK((folder.names() == std::vector<std::string>{"clip.mp4", "raw.mp4"}));
}

OVERLAY_TEST(AFailedCutLeavesAnOlderFileOfThatNameAlone)
{
	Folder folder;
	fs::path raw = folder.write("raw.mp4", plain_raw().substr(0, 5000));
	fs::path target = folder.write("clip.mp4", "an older clip");
	Cut cut = overlay::clip::cut(raw, target, {2000, 5000}, GOING);

	CHECK(cut.reason == "format");
	CHECK(folder.read("clip.mp4") == "an older clip");
}

OVERLAY_TEST(AMissingRawIsAReadFailure)
{
	Folder folder;
	Cut cut = overlay::clip::cut(folder.path / "raw.mp4", folder.path / "clip.mp4", {2000, 5000}, GOING);

	CHECK(cut.reason == "read");
	CHECK(folder.names().empty());
}
