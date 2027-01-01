/* SPDX-License-Identifier: GPL-2.0-or-later */

#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "testing.hpp"

#ifndef OVERLAY_OBS_DIR
#define OVERLAY_OBS_DIR "../obs"
#endif

/*
 * «Клипы из OBS» в слое OBS: пока флаг закрыт, нет ни выхода, ни потока, ни папки; чужие буфер и запись не трогаются;
 * выход из OBS гасит всё. Тесты читают код плагина, как `cover_start_test.cpp`; живое поведение судит настоящий OBS.
 */

namespace {

std::string read_text(const std::string &name)
{
	std::ifstream file(std::string(OVERLAY_OBS_DIR) + "/" + name);
	std::stringstream text;

	text << file.rdbuf();

	return text.str();
}

/* layer_text — весь слой OBS «Клипов из OBS». */
std::string layer_text()
{
	return read_text("clip_buffer.cpp") + read_text("clips.cpp") + read_text("clips_requests.cpp") +
	       read_text("clips_shelf.cpp");
}

/* body_of — тело функции от её заголовка до закрывающей скобки в первой колонке; нет — пусто. */
std::string body_of(const std::string &text, const std::string &head)
{
	size_t start = text.find(head);

	if (start == std::string::npos) {
		return "";
	}

	size_t end = text.find("\n}\n", start);

	return text.substr(start, end == std::string::npos ? std::string::npos : end - start);
}

bool has(const std::string &text, const std::string &part)
{
	return text.find(part) != std::string::npos;
}

size_t count_of(const std::string &text, const std::string &part)
{
	size_t count = 0;

	for (size_t at = text.find(part); at != std::string::npos; at = text.find(part, at + part.size())) {
		count++;
	}

	return count;
}

/* journal_calls — все строки журнала OBS этого текста: от `obs_log(` до `);`. */
std::vector<std::string> journal_calls(const std::string &text)
{
	std::vector<std::string> calls;

	for (size_t at = text.find("obs_log("); at != std::string::npos; at = text.find("obs_log(", at + 1)) {
		calls.push_back(text.substr(at, text.find(");", at) - at));
	}

	return calls;
}

} // namespace

OVERLAY_TEST(TheClipsOutputIsMadeInOnePlace)
{
	std::string buffer = read_text("clip_buffer.cpp");
	std::string start = body_of(buffer, "ClipBuffer::start(");

	CHECK(has(start, "obs_output_create(\"replay_buffer\""));
	CHECK(count_of(buffer, "obs_output_create(") == 1);
	CHECK(count_of(layer_text(), "obs_output_create(") == 1);
}

/* Конструктор и ворота загрузки ничего не заводят: первый поток, папка и выход — только за открытым флагом. */
OVERLAY_TEST(AClosedFlagMakesNoOutputNoThreadAndNoFolder)
{
	std::string clips = read_text("clips.cpp");
	std::string made = body_of(clips, "Clips::Clips(");
	std::string event = body_of(clips, "void Clips::on_frontend_event(");
	std::string turn = body_of(clips, "void Clips::turn(bool open)");
	std::string before = clips.substr(0, clips.find("void Clips::act("));

	CHECK(!made.empty());
	CHECK(!event.empty());
	CHECK(!has(made + event, "files.run("));
	CHECK(!has(layer_text(), "create_directories"));
	CHECK(has(turn, "if (open) {\n\t\topen_shelf();"));
	CHECK(has(body_of(read_text("clips_shelf.cpp"), "void Clips::open_shelf()"), "files.run("));
	CHECK(!has(before, "files.run("));
	CHECK(!has(read_text("clips_requests.cpp"), "files.run("));
}

OVERLAY_TEST(TheStreamersReplayBufferAndRecordingAreNeverTouched)
{
	std::string both = layer_text();

	CHECK(!both.empty());
	CHECK(!has(both, "obs_frontend_replay_buffer"));
	CHECK(!has(both, "obs_frontend_get_replay_buffer_output"));
	CHECK(!has(both, "obs_frontend_recording"));
	CHECK(!has(both, "obs_frontend_get_recording_output"));
}

OVERLAY_TEST(TheExitEndsTheBufferBeforeTheFiles)
{
	std::string event = body_of(read_text("clips.cpp"), "void Clips::on_frontend_event(");
	std::string leave = body_of(read_text("clips.cpp"), "void Clips::leave()");
	size_t output = leave.find("buffer.close()");
	size_t files = leave.find("files.stop()");

	CHECK(has(event, "OBS_FRONTEND_EVENT_EXIT"));
	CHECK(has(event, "leave()"));
	CHECK(output != std::string::npos);
	CHECK(files != std::string::npos);
	CHECK(output < files);
}

OVERLAY_TEST(AnUnlinkAndAClosedFlagEndTheClips)
{
	std::string app = read_text("app.cpp");
	std::string own = read_text("app_own.cpp");
	size_t revoked = app.find("options.revoked");

	CHECK(revoked != std::string::npos);
	CHECK(has(app.substr(revoked, 600), "clips.take_flag(false)"));
	CHECK(has(own, "clips.take_flag(flags.obs_clips)"));
	CHECK(has(body_of(app, "void App::on_frontend_event("), "clips.on_frontend_event(event)"));
}

OVERLAY_TEST(TheJournalOfObsNamesNoPathAndNoClip)
{
	std::vector<std::string> calls = journal_calls(layer_text());

	CHECK(calls.size() >= 4);

	for (const std::string &call : calls) {
		for (const char *word : {"path", "folder", "file", "name", "get_last_error"}) {
			CHECK(!has(call, word));
		}
	}
}

/* Полка ещё не прочитана — события нет: пустое сказало бы серверу, что все сырые и клипы пропали. */
OVERLAY_TEST(NoStateLeavesBeforeTheShelfIsRead)
{
	std::string tell = body_of(read_text("clips.cpp"), "void Clips::tell()");
	size_t guard = tell.find("if (!shelf.loaded()");
	size_t expired = tell.find("shelf.expire(");
	size_t sent = tell.find("say(");

	CHECK(guard != std::string::npos);
	CHECK(expired != std::string::npos);
	CHECK(sent != std::string::npos);
	CHECK(guard < expired);
	CHECK(expired < sent);
	CHECK(count_of(read_text("clips.cpp"), "\tsink(") == 1);
	CHECK(has(body_of(read_text("clips.cpp"), "void Clips::say()"), "sink("));
}

/* Индекс есть, но не прочитался: полка не открыта, и пустой индекс поверх него не ляжет. */
OVERLAY_TEST(AnUnreadShelfIsNeitherLoadedNorStored)
{
	std::string shelf = read_text("clips_shelf.cpp");
	std::string read = body_of(shelf, "void Clips::shelf_read(");
	std::string stored = body_of(shelf, "void Clips::store_index()");
	size_t is_read = read.find("if (index.has_value())");
	size_t loaded = read.find("shelf.load(");
	size_t guard = stored.find("if (!shelf.loaded())");
	size_t written = stored.find("files.run(");

	CHECK(is_read != std::string::npos);
	CHECK(loaded != std::string::npos);
	CHECK(is_read < loaded);
	CHECK(count_of(layer_text(), "shelf.load(") == 1);
	CHECK(guard != std::string::npos);
	CHECK(written != std::string::npos);
	CHECK(guard < written);
	CHECK(count_of(layer_text(), "clip::write_index(") == 1);
}

/* Непрочитанный индекс читают ещё раз: таймером — пока открыт флаг, и перед хвостом — раньше, чем о нём решат. */
OVERLAY_TEST(AnUnreadShelfIsReadAgainByATimerAndBeforeTheTail)
{
	std::string read = body_of(read_text("clips_shelf.cpp"), "void Clips::shelf_read(");
	std::string later = body_of(read_text("clips_shelf.cpp"), "void Clips::open_shelf_later()");
	std::string act = body_of(read_text("clips.cpp"), "void Clips::act(");
	std::string tail = act.substr(act.find("case clip::Step::WriteTail:"));
	size_t due = later.find("reads.due()");
	size_t opened = later.find("if (opened)");
	size_t again = later.find("open_shelf()");

	CHECK(has(read, "if (reads.end(index.has_value())) {\n\t\topen_shelf_later();"));
	CHECK(has(later, "QTimer::singleShot(READ_AGAIN_MS"));
	CHECK(due != std::string::npos);
	CHECK(due < opened);
	CHECK(opened < again);
	CHECK(again != std::string::npos);
	CHECK(tail.find("open_shelf()") < tail.find("files.run("));
}

/* Паузы между чтениями — только в потоке файлов: поток окна OBS индекса не ждёт. */
OVERLAY_TEST(TheIndexIsReadOnTheThreadOfTheFiles)
{
	std::string open = body_of(read_text("clips_shelf.cpp"), "void Clips::open_shelf()");
	size_t once = open.find("if (!reads.begin())");
	size_t queued = open.find("files.run(");
	size_t read = open.find("clip::read_shelf(");

	CHECK(once != std::string::npos);
	CHECK(read != std::string::npos);
	CHECK(once < queued);
	CHECK(queued < read);
	CHECK(count_of(layer_text(), "clip::read_shelf(") == 1);
}

/* Забытое поле просьбы молчит у компилятора, а без часов просроченным стал бы каждый сырой. */
OVERLAY_TEST(TheLayerHandsTheReadingAllItAsksFor)
{
	std::string open = body_of(read_text("clips_shelf.cpp"), "void Clips::open_shelf()");

	CHECK(has(open, "ask.folder = raws_folder;"));
	CHECK(has(open, "ask.wall_ms = clips_now().wall_ms;"));
	CHECK(has(open, "ask.probe_file = clip::probe;"));
	CHECK(has(open, "ask.pause = rest_between_reads;"));
}

/* Папка стримера бывает сетевой, и пропавшая отвечает секунды на файл: сначала событие, потом половины и взгляд. */
OVERLAY_TEST(TheShelfIsToldBeforeTheStreamersFolderIsTouched)
{
	std::string shelf = read_text("clips_shelf.cpp");
	std::string open = body_of(shelf, "void Clips::open_shelf()");
	std::string read = body_of(shelf, "void Clips::shelf_read(");
	size_t loaded = read.find("shelf.load(");
	size_t told = read.find("\ttell();");
	size_t halves = read.find("\tclear_halves();");
	size_t looked = read.find("\tlook_at_clips();");

	CHECK(loaded != std::string::npos);
	CHECK(loaded < told);
	CHECK(told < halves);
	CHECK(halves < looked);
	CHECK(looked != std::string::npos);
	CHECK(!has(open, "look_at_clips("));
	CHECK(!has(open, "clear_halves("));
}

/* Полка не прочитана — о половинах и клипах она ничего не знает: до их папки дело не доходит. */
OVERLAY_TEST(AnUnreadShelfTouchesNoFolderOfTheStreamer)
{
	std::string read = body_of(read_text("clips_shelf.cpp"), "void Clips::shelf_read(");
	size_t guard = read.rfind("if (index.has_value()) {");

	CHECK(guard != std::string::npos);
	CHECK(guard < read.find("\tclear_halves();"));
	CHECK(count_of(read, "clear_halves();") == 1);
	CHECK(count_of(read, "look_at_clips();") == 1);
}

/* `OverlayClips` приходит сразу после запуска: второй взгляд удвоил бы ожидание на пропавшей сетевой папке. */
OVERLAY_TEST(OneLookAtTheClipsGoesAtATime)
{
	std::string look = body_of(read_text("clips_shelf.cpp"), "void Clips::look_at_clips()");
	size_t guard = look.find("if (clips.empty() || looking) {\n\t\treturn;");
	size_t begun = look.find("looking = true;");
	size_t queued = look.find("files.run(");
	size_t ended = look.find("looking = false;");
	size_t seen = look.find("shelf.see_clips(");

	CHECK(guard != std::string::npos);
	CHECK(guard < begun);
	CHECK(begun < queued);
	CHECK(queued < ended);
	CHECK(ended < seen);
	CHECK(seen != std::string::npos);
}

/* Половина на пропавшей папке отвечает секунды, а выход из OBS их не ждёт: её уберёт следующий запуск. */
OVERLAY_TEST(AnExitLeavesTheHalvesToTheNextStart)
{
	std::string clear = body_of(read_text("clips_shelf.cpp"), "void Clips::clear_halves()");

	CHECK(has(clear, "if (!stop) {\n\t\t\twarn(unsaved.halves(clip::clear_halves(raws_folder)));"));
	CHECK(count_of(layer_text(), "clip::clear_halves(") == 1);
}

/* Индекс или записка не записались — журнал OBS говорит почему; слова и «раз на причину» — у `UnsavedLines`. */
OVERLAY_TEST(NoWriteOfTheShelfFailsInSilence)
{
	std::string stored = body_of(read_text("clips_shelf.cpp"), "void Clips::store_index()");
	std::string warn = body_of(read_text("clips_shelf.cpp"), "void Clips::warn(");
	std::string make = body_of(read_text("clips.cpp"), "void Clips::make(");
	size_t heard =
		make.find("wanted.unsaved = [this](const std::string &fault) {\n\t\twarn(unsaved.halves(fault));");

	CHECK(has(stored, "warn(unsaved.index(clip::write_index(raws_folder, index)));"));
	CHECK(heard != std::string::npos);
	CHECK(heard < make.find("files.run("));
	CHECK(has(warn, "if (!line.empty()) {\n\t\tobs_log(LOG_WARNING, \"clips: %s\", line.c_str());"));
}

/* Закрытый флаг и отвязка удаляют сырые, даже если о полке ничего не известно: это прямая просьба, а не догадка. */
OVERLAY_TEST(AClosedFlagEmptiesAnUnreadShelfToo)
{
	std::string turn = body_of(read_text("clips.cpp"), "void Clips::turn(bool open)");
	std::string empty = body_of(read_text("clips_shelf.cpp"), "void Clips::empty_shelf()");

	CHECK(has(turn, "} else if (shelf.loaded() || reads.unread()) {\n\t\tempty_shelf();"));
	CHECK(has(empty, "clip::remove_all_raws("));
}

/*
 * Стоп освобождает кодировщик, но `saved` остаётся подписан: хвост на медленном диске дописывается. Отпускается выход
 * потом — в потоке интерфейса он ждал бы конца записи.
 */
OVERLAY_TEST(AStoppedOutputIsReleasedOnlyAfterItsWrite)
{
	std::string buffer = read_text("clip_buffer.cpp");
	std::string stop = body_of(buffer, "void ClipBuffer::stop()");
	std::string tidy = body_of(buffer, "void ClipBuffer::tidy()");
	std::string let_go = body_of(buffer, "void ClipBuffer::let_go(");
	size_t unhooked = let_go.find("hook(");
	size_t released = let_go.find("obs_output_release(");

	CHECK(has(stop, "obs_output_stop("));
	CHECK(!has(stop, "let_go("));
	CHECK(!has(stop, "hook("));
	CHECK(has(tidy, "may_go("));
	CHECK(tidy.find("may_go(") < tidy.find("let_go("));
	CHECK(unhooked != std::string::npos);
	CHECK(released != std::string::npos);
	CHECK(unhooked < released);
	CHECK(count_of(buffer, "obs_output_release(") == 1 + count_of(buffer, "obs_output_release(streaming)"));
}

/*
 * Отказавший кодировщик освобождает пакеты погашенного выхода под своим замком. Отцепка от кодировщиков ждёт этот
 * замок, поэтому стоит до отпускания; в `let_go` её нет: у `close` выход ещё активен.
 */
OVERLAY_TEST(ARetiredOutputLeavesItsEncodersBeforeItIsReleased)
{
	std::string buffer = read_text("clip_buffer.cpp");
	std::string tidy = body_of(buffer, "void ClipBuffer::tidy()");
	size_t video = tidy.find("obs_output_set_video_encoder(held->output, nullptr)");
	size_t audio = tidy.find("obs_output_set_audio_encoder(held->output, nullptr, 0)");
	size_t released = tidy.find("let_go(");

	CHECK(video != std::string::npos);
	CHECK(audio != std::string::npos);
	CHECK(video < released);
	CHECK(audio < released);
	CHECK(!has(body_of(buffer, "void ClipBuffer::let_go("), "_encoder("));
}

OVERLAY_TEST(AnOutputGoesOnlyWhenItIsStoppedSettledAndSilent)
{
	std::string rule = body_of(read_text("clip_buffer.cpp"), "bool ClipBuffer::may_go(");

	CHECK(has(rule, "raw.empty()"));
	CHECK(has(rule, "obs_output_active("));
	CHECK(has(rule, "muxing("));
}
