/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "run_mark_file.hpp"

#include <utility>

namespace overlay::run {

SaveWord MarkFile::begin(FileDoor given, const Facts &facts)
{
	door = std::move(given);

	FileText file = read_patiently(door.read, door.wait);

	unread = file.state == FileState::Unread;
	now = run::begin(parse_mark(file.text), facts);

	return save();
}

SaveWord MarkFile::reach(Stage stage)
{
	if (now.stage == stage) {
		return SaveWord::Saved;
	}

	if (stage == Stage::Ready) {
		unread = false;
	}

	read_late();
	now = run::reach(now, stage);

	return save();
}

SaveWord MarkFile::try_again()
{
	now = run::try_again(now);

	return save();
}

/* read_late — метка, что в начале не прочиталась, ещё раз, без ожидания; прочиталась — счёт этого запуска с неё. */
void MarkFile::read_late()
{
	if (!unread) {
		return;
	}

	FileText file = door.read();

	unread = file.state == FileState::Unread;

	if (!unread) {
		now = run::begin(parse_mark(file.text), now.facts);
		now.safe = false;
	}
}

SaveWord MarkFile::save()
{
	if (unread) {
		return SaveWord::Waits;
	}

	return door.write(mark_text(now)) ? SaveWord::Saved : SaveWord::Failed;
}

} // namespace overlay::run
