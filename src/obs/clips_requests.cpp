/* SPDX-License-Identifier: GPL-2.0-or-later */

/* Пять запросов `OverlayClip…`: слово полки в потоке интерфейса, диск — в потоке запросов. */

#include "clips.hpp"

#include <system_error>

#include <QDesktopServices>
#include <QStandardPaths>
#include <QUrl>

#include <obs-module.h>
#include <plugin-support.h>
#include <util/bmem.h>

#include "../core/clip_disk.hpp"
#include "../core/frame.hpp"
#include "ui_call.hpp"

namespace overlay {

namespace {

const std::chrono::milliseconds UI_WAIT = std::chrono::seconds(5); // сколько запрос ждёт интерфейс OBS
const int PROCESSING_FAILED = 702;                                 // obs-websocket: RequestProcessingFailed

/* Places — где лежат клипы: папка записей OBS, «Видео» и папка самого нового клипа. */
struct Places {
	std::string records;
	std::string videos;
	std::filesystem::path newest;
	bool on_air = false;
};

/* places_now — только поток интерфейса: настройки записи живут там. */
Places places_now(const std::vector<clip::ClipRow> &clips)
{
	Places places;
	char *records = obs_frontend_get_current_record_output_path();

	places.records = records != nullptr ? records : "";
	places.videos = QStandardPaths::writableLocation(QStandardPaths::MoviesLocation).toStdString();
	places.on_air = obs_frontend_streaming_active();
	bfree(records);

	if (!clips.empty()) {
		places.newest = clip::path_of(clips.front().path).parent_path();
	}

	return places;
}

bool is_folder(const std::filesystem::path &path)
{
	std::error_code error;

	return !path.empty() && std::filesystem::is_directory(path, error);
}

Answer show_folder(const std::filesystem::path &folder)
{
	Answer answer = clip::word_answer("folder", "opened");

	if (!QDesktopServices::openUrl(QUrl::fromLocalFile(QString::fromStdString(clip::text_of(folder))))) {
		answer.code = PROCESSING_FAILED;
		answer.comment = "the system did not open the clips";
	}

	return answer;
}

} // namespace

clip::ClipHandlers Clips::handlers()
{
	clip::ClipHandlers handlers;

	handlers.open = [this] {
		return opened.load();
	};
	handlers.want = [this](bool on) {
		return ui_call([this, on] { return want(on); }, UI_WAIT);
	};
	handlers.save = [this](const std::string &raw) {
		return save(raw);
	};
	handlers.drop = [this](const std::vector<std::string> &raws) {
		return ui_call([this, raws] { return drop(raws); }, UI_WAIT);
	};
	handlers.cut = [this](const clip::CutAsk &ask) {
		return cut(ask);
	};
	handlers.folder = [this] {
		return open_folder();
	};

	return handlers;
}

Answer Clips::want(bool on)
{
	act(plan.take_wanted(on));
	look_at_clips();
	tell();

	return clip::word_answer("", "");
}

Answer Clips::save(const std::string &raw)
{
	long long free_bytes = clip::free_bytes(raws_folder);

	return ui_call(
		[this, raw, free_bytes] {
			bool known = shelf.knows_raw(raw);
			std::string word = shelf.take_save({raw, plan.running(), free_bytes}, clips_now());

			if (word == "taken" && !known) {
				order(raw);
			} else if (word != "taken") {
				obs_log(LOG_INFO, "clips: a save is refused: %s", word.c_str());
			}

			return clip::word_answer("save", word);
		},
		UI_WAIT);
}

Answer Clips::drop(const std::vector<std::string> &raws)
{
	remove(shelf.drop(raws));
	tell();

	return clip::word_answer("", "");
}

Answer Clips::cut(const clip::CutAsk &ask)
{
	Places places;
	Answer asked = ui_call(
		[&places] {
			places = places_now({});

			return clip::word_answer("", "");
		},
		UI_WAIT);

	if (asked.code != SUCCESS_CODE) {
		return asked;
	}

	std::filesystem::path folder = clip::clips_folder(places.records, places.videos);
	long long free_bytes = clip::free_bytes(folder);

	return ui_call(
		[this, ask, folder, free_bytes] {
			clip::Shelf::CutWord word = shelf.take_cut(ask, free_bytes, Clock::now());

			if (word.fresh) {
				make(ask, folder, word.start_wall_ms);
			}

			return clip::cut_answer(word.word);
		},
		UI_WAIT);
}

Answer Clips::open_folder()
{
	Places places;
	Answer asked = ui_call(
		[this, &places] {
			places = places_now(shelf.index().clips);

			return clip::word_answer("folder", "air");
		},
		UI_WAIT);

	if (asked.code != SUCCESS_CODE || places.on_air) {
		return asked;
	}

	std::filesystem::path folder = is_folder(places.newest) ? places.newest
								: clip::clips_folder(places.records, places.videos);

	if (!is_folder(folder)) {
		return clip::word_answer("folder", "missing");
	}

	return ui_call([folder] { return show_folder(folder); }, UI_WAIT);
}

} // namespace overlay
