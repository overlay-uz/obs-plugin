/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "run_mark_file.hpp"

#include <string>

#include "testing.hpp"

/* Метка запуска, которую держит другая программа: счёт обрывов цел, а запуск, каким начался, таким и остаётся. */

namespace {

using overlay::FileDoor;
using overlay::FileState;
using overlay::FileText;
using overlay::SaveWord;
using overlay::run::Facts;
using overlay::run::Mark;
using overlay::run::MarkFile;
using overlay::run::Stage;

const int HELD_FOR_GOOD = 1'000;

Facts these_facts()
{
	Facts facts;

	facts.plugin = "0.9.0";
	facts.obs = "33.0.3";
	facts.os = "winnt 10.0.26100";

	return facts;
}

/* mark_at — метка сеанса, что оборвался на `stage`, а до него подряд оборвались `failed` загрузок. */
std::string mark_at(Stage stage, int failed)
{
	Mark mark;

	mark.facts = these_facts();
	mark.stage = stage;
	mark.failed_starts = failed;

	return overlay::run::mark_text(mark);
}

/* Disk — подделка `run.json`: сколько ещё чтений его держат, что в нём и сколько раз его писали. */
struct Disk {
	std::string text;
	bool exists = true;
	bool full = false; // запись не выходит
	int held = 0;
	int writes = 0;
	int pauses = 0;

	FileDoor door()
	{
		FileDoor door;

		door.read = [this] {
			if (held > 0) {
				held--;

				return FileText{FileState::Unread, ""};
			}

			return FileText{exists ? FileState::Read : FileState::Absent, exists ? text : ""};
		};
		door.write = [this](const std::string &given) {
			writes += full ? 0 : 1;
			text = full ? text : given;
			exists = exists || !full;

			return !full;
		};
		door.wait = [this] {
			pauses++;

			return true;
		};

		return door;
	}

	Mark stored() const { return overlay::run::parse_mark(text).value_or(Mark()); }
};

/* TwiceDead — OBS дважды подряд умер при загрузке, а метку об этом держит другая программа. */
struct TwiceDead {
	Disk disk;
	MarkFile file;

	TwiceDead()
	{
		disk.text = mark_at(Stage::PostLoad, 1);
		disk.held = HELD_FOR_GOOD;
		file.begin(disk.door(), these_facts());
	}

	void free() { disk.held = 0; }
};

} // namespace

OVERLAY_TEST(TheFirstStartWritesItsMarkAtOnce)
{
	Disk disk;
	MarkFile file;

	disk.exists = false;

	CHECK(file.begin(disk.door(), these_facts()) == SaveWord::Saved);
	CHECK(disk.text == mark_at(Stage::Load, 0));
	CHECK(!file.is_unread());
	CHECK(disk.pauses == 0);
}

OVERLAY_TEST(AMarkHeldForAMomentIsReadByTheRetry)
{
	Disk disk;
	MarkFile file;

	disk.text = mark_at(Stage::PostLoad, 1);
	disk.held = 2;
	file.begin(disk.door(), these_facts());

	CHECK(file.mark().safe);
	CHECK(file.mark().failed_starts == 2);
	CHECK(disk.pauses == 2);
}

OVERLAY_TEST(AMarkThatCannotBeReadKeepsItsCountForTheNextStart)
{
	TwiceDead dead;
	MarkFile next;

	SaveWord word = dead.file.reach(Stage::PostLoad);

	CHECK(dead.file.is_unread());
	CHECK(!dead.file.mark().safe);
	CHECK(dead.disk.pauses == 4);
	CHECK(word == SaveWord::Waits);
	CHECK(dead.disk.writes == 0);
	CHECK(dead.disk.text == mark_at(Stage::PostLoad, 1));

	dead.free();
	next.begin(dead.disk.door(), these_facts());

	CHECK(next.mark().safe);
	CHECK(next.mark().failed_starts == 2);
}

OVERLAY_TEST(AMarkReadAtTheNextStageGoesOnWithItsCount)
{
	TwiceDead dead;

	dead.free();

	SaveWord word = dead.file.reach(Stage::PostLoad);

	CHECK(word == SaveWord::Saved);
	CHECK(dead.disk.stored().stage == Stage::PostLoad);
	CHECK(dead.disk.stored().failed_starts == 2);
	CHECK(dead.disk.pauses == 4);
}

/* Всё уже загружено: безопасная ветка `post_load` и выгрузки оставила бы `App` наполовину живым. */
OVERLAY_TEST(AMarkReadLateNeverMakesARunningStartSafe)
{
	TwiceDead dead;

	dead.free();
	dead.file.reach(Stage::PostLoad);

	CHECK(!dead.file.mark().safe);
	CHECK(!dead.disk.stored().safe);
}

OVERLAY_TEST(AStartWithoutItsMarkThatReachesReadyBeginsTheCountAnew)
{
	TwiceDead dead;

	dead.file.reach(Stage::PostLoad);

	SaveWord word = dead.file.reach(Stage::Ready);

	CHECK(word == SaveWord::Saved);
	CHECK(dead.disk.stored().stage == Stage::Ready);
	CHECK(dead.disk.stored().failed_starts == 0);
	CHECK(dead.file.reach(Stage::Exiting) == SaveWord::Saved);
	CHECK(dead.file.reach(Stage::Clean) == SaveWord::Saved);
	CHECK(dead.disk.stored().stage == Stage::Clean);
}

/* OBS закрыли раньше, чем окно ожило: загрузка себя не показала, и счёт остаётся. */
OVERLAY_TEST(AnExitBeforeReadyKeepsTheCountOfALateMark)
{
	TwiceDead dead;

	dead.file.reach(Stage::PostLoad);
	dead.free();
	dead.file.reach(Stage::Exiting);
	dead.file.reach(Stage::Clean);

	CHECK(dead.disk.stored().stage == Stage::Clean);
	CHECK(dead.disk.stored().failed_starts == 2);
}

OVERLAY_TEST(ABrokenMarkIsReadAndReplaced)
{
	Disk disk;
	MarkFile file;

	disk.text = "{ not json";

	CHECK(file.begin(disk.door(), these_facts()) == SaveWord::Saved);
	CHECK(!file.is_unread());
	CHECK(disk.text == mark_at(Stage::Load, 0));
	CHECK(disk.pauses == 0);
}

OVERLAY_TEST(TheSameStageIsWrittenOnce)
{
	Disk disk;
	MarkFile file;

	disk.exists = false;
	file.begin(disk.door(), these_facts());
	file.reach(Stage::PostLoad);
	file.reach(Stage::PostLoad);

	CHECK(disk.writes == 2);
}

OVERLAY_TEST(TryAgainReachesTheDiskAtOnce)
{
	Disk disk;
	MarkFile file;

	disk.text = mark_at(Stage::PostLoad, 1);
	file.begin(disk.door(), these_facts());
	file.reach(Stage::PostLoad);

	CHECK(file.mark().safe);
	CHECK(file.try_again() == SaveWord::Saved);
	CHECK(disk.stored().failed_starts == 0);
	CHECK(disk.stored().stage == Stage::PostLoad);
}

OVERLAY_TEST(AMarkThatDidNotReachTheDiskSaysSo)
{
	Disk disk;
	MarkFile file;

	disk.text = mark_at(Stage::Clean, 0);
	disk.full = true;

	CHECK(file.begin(disk.door(), these_facts()) == SaveWord::Failed);
	CHECK(file.reach(Stage::PostLoad) == SaveWord::Failed);

	disk.full = false;

	CHECK(file.reach(Stage::Ready) == SaveWord::Saved);
	CHECK(disk.stored().stage == Stage::Ready);
}
