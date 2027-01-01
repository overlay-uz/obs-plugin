/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "clip_disk.hpp"

#include <atomic>
#include <filesystem>
#include <fstream>
#include <optional>
#include <random>
#include <string>

#include "file_door.hpp"
#include "testing.hpp"

/*
 * Сколько раз плагин смотрит на сырой, который держит другая программа. Каждый взгляд — пауза в 50 мс на потоке файлов, а
 * его ждёт и выход из OBS: недописанному при запуске хватает пяти, а только что записанный и тот, из которого сейчас
 * режут, стоят десяти секунд — второго такого не будет.
 */

namespace {

namespace fs = std::filesystem;

using overlay::clip::Cut;
using overlay::clip::FileFacts;
using overlay::clip::HELD_TRIES;
using overlay::clip::MakeAsk;
using overlay::clip::Probe;
using overlay::clip::RawAsk;
using overlay::clip::UNREAD_REASON;
using overlay::clip::Window;

const int NEVER = 1'000'000;

/* Held — сырой на диске, пока жив тест: первые `free_after` взглядов его держит другая программа. */
struct Held {
	fs::path folder;
	std::string reason = UNREAD_REASON; // чем отвечает взгляд, пока файл держат
	int free_after = NEVER;
	int exit_after = NEVER; // после скольких пауз выходит OBS
	int seen = 0;
	int pauses = 0;
	std::atomic<bool> stop{false};

	Held()
	{
		std::random_device random;

		folder = fs::temp_directory_path() / ("clip-look-" + std::to_string(random()));
		fs::create_directories(folder);
		std::ofstream(raw(), std::ios::binary) << "film";
	}

	~Held() { fs::remove_all(folder); }

	fs::path raw() const { return folder / "raw-r-1.mp4"; }

	RawAsk ask()
	{
		return {
			raw(),
			[this](const fs::path &) { return seen++ < free_after ? Probe{reason, 0} : Probe{"", 119000}; },
			[this] { stop = ++pauses >= exit_after; },
		};
	}

	/* cut — вырезать клип из этого сырого; `cuts` считает, звали ли резак. */
	FileFacts cut(int &cuts)
	{
		MakeAsk wanted;

		wanted.raw = ask();
		wanted.folder = folder / "overlay.uz";
		wanted.stem = "ACE";
		wanted.window = {1000, 28000};

		return overlay::clip::make_clip(
			wanted,
			[&cuts](const fs::path &, const fs::path &, const Window &window, const std::atomic<bool> &) {
				cuts++;

				return Cut{"", window.ms, 4};
			},
			stop);
	}
};

} // namespace

OVERLAY_TEST(AHeldRawIsLookedAtAsManyTimesAsAsked)
{
	Held held;

	FileFacts facts = overlay::clip::look_at_raw(held.ask(), overlay::READ_TRIES, held.stop);

	CHECK(facts.reason == UNREAD_REASON);
	CHECK(held.seen == overlay::READ_TRIES);
	CHECK(held.pauses == overlay::READ_TRIES - 1);
}

/* Прочитался и сломан — это ответ: повтор его не изменит. */
OVERLAY_TEST(ABrokenRawIsLookedAtOnce)
{
	Held held;

	held.reason = "format";

	CHECK(overlay::clip::look_at_raw(held.ask(), HELD_TRIES, held.stop).reason == "format");
	CHECK(held.seen == 1);
}

/* OBS закрывается: на файл больше не смотрят. */
OVERLAY_TEST(AnExitEndsTheLooksAtAHeldRaw)
{
	Held held;

	held.exit_after = 2;
	overlay::clip::look_at_raw(held.ask(), HELD_TRIES, held.stop);

	CHECK(held.seen == 2);
	CHECK(held.pauses == 2);
}

/* Антивирус держит новый файл секунды: сырой, что освободился на последнем взгляде, цел. */
OVERLAY_TEST(ARawJustSavedIsWaitedForTenSeconds)
{
	Held held;

	held.free_after = HELD_TRIES - 1;

	std::optional<FileFacts> facts = overlay::clip::look_at_saved(held.ask(), held.stop);

	CHECK(facts.has_value());
	CHECK(facts.value_or(FileFacts()).reason.empty());
	CHECK(facts.value_or(FileFacts()).ms == 119000);
	CHECK(held.pauses == HELD_TRIES - 1);
}

OVERLAY_TEST(ARawHeldForGoodIsNamedUnread)
{
	Held held;

	std::optional<FileFacts> facts = overlay::clip::look_at_saved(held.ask(), held.stop);

	CHECK(facts.has_value());
	CHECK(facts.value_or(FileFacts()).reason == UNREAD_REASON);
	CHECK(held.seen == HELD_TRIES);
}

/* Стример закрыл OBS сразу после эфира, а хвост ещё держат: итога нет, и судит его следующий запуск. */
OVERLAY_TEST(AnExitLeavesAHeldRawWithoutAWord)
{
	Held held;

	held.exit_after = 3;

	CHECK(!overlay::clip::look_at_saved(held.ask(), held.stop).has_value());
	CHECK(held.pauses == 3);
}

/* Очередь дошла до файла, когда OBS уже выходит, а он читается: его длина известна. */
OVERLAY_TEST(AnExitStillReadsAFreeRaw)
{
	Held held;

	held.free_after = 0;
	held.stop = true;

	std::optional<FileFacts> facts = overlay::clip::look_at_saved(held.ask(), held.stop);

	CHECK(facts.value_or(FileFacts()).ms == 119000);
	CHECK(held.pauses == 0);
}

OVERLAY_TEST(ACutWaitsForAHeldRaw)
{
	Held held;
	int cuts = 0;

	held.free_after = HELD_TRIES - 1;

	CHECK(held.cut(cuts).reason.empty());
	CHECK(cuts == 1);
}

OVERLAY_TEST(ACutOfARawHeldForGoodIsNamedUnread)
{
	Held held;
	int cuts = 0;

	CHECK(held.cut(cuts).reason == UNREAD_REASON);
	CHECK(cuts == 0);
	CHECK(!fs::exists(held.folder / "overlay.uz"));
}

OVERLAY_TEST(AnExitEndsTheWaitBeforeACut)
{
	Held held;
	int cuts = 0;

	held.exit_after = 1;

	CHECK(held.cut(cuts).reason == "stopped");
	CHECK(cuts == 0);
	CHECK(held.pauses == 1);
}
