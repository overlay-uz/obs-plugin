/* SPDX-License-Identifier: GPL-2.0-or-later */

/* Полка сырых на диске: чтение индекса, его запись и удаления; решает поток интерфейса, диск трогает поток файлов. */

#include "clips.hpp"

#include <algorithm>

#include <QCoreApplication>

#include <obs-module.h>
#include <plugin-support.h>

#include "../core/clip_disk.hpp"
#include "../core/clip_mp4.hpp"
#include "../core/file_door.hpp"

namespace overlay {

namespace {

const int READ_AGAIN_MS = 5'000; // до нового чтения индекса, который держит другая программа

/* unread_in — сколько сырых есть, но не прочитались: их судит следующий запуск. */
size_t unread_in(const clip::Index &index)
{
	return static_cast<size_t>(std::count_if(index.raws.begin(), index.raws.end(),
						 [](const clip::RawRow &raw) { return !raw.ready; }));
}

} // namespace

/*
 * open_shelf — поток файлов читает полку прошлого запуска: по первому открытому флагу, а непрочитанную — снова, по
 * таймеру и перед хвостом эфира.
 */
void Clips::open_shelf()
{
	if (!reads.begin()) {
		return;
	}

	clip::ShelfAsk ask;

	ask.folder = raws_folder;
	ask.wall_ms = clips_now().wall_ms;
	ask.probe_file = clip::probe;
	ask.pause = rest_between_reads;

	files.run([this, ask](const std::atomic<bool> &stop) {
		std::optional<clip::Index> index = clip::read_shelf(ask, stop);

		return [this, index] {
			shelf_read(index);
		};
	});
}

/*
 * shelf_read — полка прочитана; пусто — индекс есть, но не прочитался: диск не тронут, сервер не слышит ничего.
 *
 * Заметки:
 * - Сначала событие, где клипы такие, какими их помнит индекс, и только потом папка стримера: пропавшая сетевая
 *   отвечает секунды на файл, и всё это время сервер не слышал бы полку. Что переменилось, скажет второе событие.
 */
void Clips::shelf_read(const std::optional<clip::Index> &index)
{
	bool known_unread = reads.unread();

	if (reads.end(index.has_value())) {
		open_shelf_later();
	}

	if (index.has_value()) {
		remove(shelf.load(*index));
		obs_log(LOG_INFO, "clips: %zu raws and %zu clips are kept, %zu raws are not read yet",
			index->raws.size(), index->clips.size(), unread_in(*index));
	} else if (!known_unread) {
		obs_log(LOG_WARNING, "clips: the index is there but cannot be read: nothing is saved or removed");
	}

	if (!opened) {
		empty_shelf();
	}

	tell();

	if (index.has_value()) {
		clear_halves();
		store_index();
		look_at_clips();
	}
}

/* open_shelf_later — ещё одно чтение через `READ_AGAIN_MS`, если флаг к тому времени открыт. */
void Clips::open_shelf_later()
{
	QTimer::singleShot(READ_AGAIN_MS, qApp, [this, living = alive] {
		if (!*living || left) {
			return;
		}

		reads.due();

		if (opened) {
			open_shelf();
		}
	});
}

/* empty_shelf — флаг закрыт или устройство отвязано: сырых больше нет, готовые клипы — стримера. */
void Clips::empty_shelf()
{
	shelf.drop_all();

	files.run([this](const std::atomic<bool> &) {
		clip::remove_all_raws(raws_folder);

		return nullptr;
	});
	store_index();
}

/* clear_halves — половины клипов, что остались в папке стримера; OBS выходит — их уберёт следующий запуск. */
void Clips::clear_halves()
{
	files.run([this](const std::atomic<bool> &stop) {
		if (!stop) {
			warn(unsaved.halves(clip::clear_halves(raws_folder)));
		}

		return nullptr;
	});
}

/*
 * look_at_clips — не убрал ли стример файлы клипов; спрашивается после чтения полки и по `OverlayClips`, часов у этого
 * нет.
 *
 * Заметки:
 * - Взгляд один: `OverlayClips` приходит сразу после запуска OBS, и второй взгляд на пропавшую сетевую папку, пока
 *   идёт первый, удвоил бы ожидание всему, что стоит в потоке файлов за ним.
 */
void Clips::look_at_clips()
{
	std::vector<clip::ClipRow> clips = shelf.index().clips;

	if (clips.empty() || looking) {
		return;
	}

	looking = true;

	files.run([this, clips](const std::atomic<bool> &stop) {
		clip::Shelf::ClipLook look = clip::look_at_clips(clips, clip::is_file, stop);

		return [this, look] {
			looking = false;

			if (shelf.see_clips(look)) {
				store_index();
				tell();
			}
		};
	});
}

void Clips::remove(const std::vector<std::string> &raws)
{
	if (raws.empty()) {
		return;
	}

	files.run([this, raws](const std::atomic<bool> &) {
		clip::remove_raws(raws_folder, raws);

		return nullptr;
	});
	store_index();
}

/* store_index — что пережить закрытию OBS; полка не прочитана — на диске лежит вернее. */
void Clips::store_index()
{
	if (!shelf.loaded()) {
		return;
	}

	files.run([this, index = shelf.index()](const std::atomic<bool> &) {
		warn(unsaved.index(clip::write_index(raws_folder, index)));

		return nullptr;
	});
}

/* warn — строка журнала о записи, что не вышла; говорит сам поток файлов: последнюю запись кончает уже выход OBS. */
void Clips::warn(const std::string &line)
{
	if (!line.empty()) {
		obs_log(LOG_WARNING, "clips: %s", line.c_str());
	}
}

} // namespace overlay
