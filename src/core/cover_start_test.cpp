/* SPDX-License-Identifier: GPL-2.0-or-later */

#include <fstream>
#include <sstream>
#include <string>

#include "testing.hpp"

#ifndef OVERLAY_OBS_DIR
#define OVERLAY_OBS_DIR "../obs"
#endif

/*
 * Слежка «что закрыто игрой» в слое OBS: до конца загрузки и после выхода она не зовёт OBS, а перед очисткой
 * коллекции отпускает сцены. Плагин 0.7.0 ронял OBS 33 на каждом старте ровно таким вызовом. Тесты читают код
 * плагина, как `ready_gate_test.cpp`.
 */

namespace {

std::string read_text(const std::string &name)
{
	std::ifstream file(std::string(OVERLAY_OBS_DIR) + "/" + name);
	std::stringstream text;

	text << file.rdbuf();

	return text.str();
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

} // namespace

OVERLAY_TEST(ALookAsksObsOnlyBehindTheGate)
{
	std::string look = body_of(read_text("cover_watch.cpp"), "void CoverWatch::look()");
	size_t gate = look.find("if (!gate.open() || !allowed)");
	size_t first_call = look.find("obs_");

	CHECK(!look.empty());
	CHECK(gate != std::string::npos);
	CHECK(first_call == std::string::npos || gate < first_call);
}

OVERLAY_TEST(TheWatchLetsItsScenesGoWhenItsGateCloses)
{
	std::string taken = body_of(read_text("cover_watch.cpp"), "void CoverWatch::on_frontend_event(");

	CHECK(has(taken, "gate.take("));
	CHECK(has(taken, "if (!gate.open())"));
	CHECK(has(taken, "drop()"));
}

/* Подписки и таймер живут не дольше слежки: иначе OBS позвал бы уже убранную. */
OVERLAY_TEST(TheWatchLetsEverythingGoWhenItIsGone)
{
	std::string gone = body_of(read_text("cover_watch.cpp"), "CoverWatch::~CoverWatch()");

	CHECK(has(gone, "drop()"));
	CHECK(has(gone, "delete timer"));
}

/* Комната без флага `background-rest` за слежку не платит: каждая связь начинается закрытой. */
OVERLAY_TEST(TheWatchWorksOnlyWhileTheRoomFlagOfThisLinkIsOpen)
{
	std::string watch = read_text("cover_watch.cpp");
	std::string hello = body_of(watch, "void CoverWatch::after_hello()");
	std::string ended = body_of(watch, "void CoverWatch::link_ended()");
	std::string closed = body_of(watch, "void CoverWatch::close()");

	CHECK(!hello.empty());
	CHECK(!has(hello, "sink("));
	CHECK(!has(hello, "timer"));
	CHECK(!has(hello, "look()"));
	CHECK(has(ended, "close()"));
	CHECK(has(closed, "allowed = false"));
	CHECK(has(closed, "timer->stop()"));
	CHECK(has(closed, "drop()"));
	CHECK(has(closed, "forget()"));
	CHECK(has(read_text("app_own.cpp"), "cover.take_flag(flags.background_rest)"));
}

OVERLAY_TEST(UnpairingClosesTheWatch)
{
	std::string link = body_of(read_text("app.cpp"), "void App::start_link(");
	size_t revoked = link.find("options.revoked");
	size_t closed = link.find("cover.take_flag(false)");

	CHECK(closed != std::string::npos);
	CHECK(revoked < closed);
}

OVERLAY_TEST(TheAppHandsTheWatchEveryFrontendEventAndNeverStartsItItself)
{
	std::string app = read_text("app.cpp");

	CHECK(has(body_of(app, "void App::on_frontend_event("), "cover.on_frontend_event(event)"));
	CHECK(!has(body_of(app, "void App::load()"), "cover."));
	CHECK(!has(body_of(app, "void App::post_load()"), "cover.look"));
}

OVERLAY_TEST(TheWatchHearsOfEveryHelloAndEveryEndOfALink)
{
	std::string link = body_of(read_text("app.cpp"), "void App::start_link(");
	size_t greeted = link.find("options.greeted");
	size_t linked = link.find("cover.after_hello()");
	size_t offer = link.find("options.offer");
	size_t ended = link.find("options.ended");
	size_t silent = link.find("cover.link_ended()");
	size_t due = link.find("options.due");

	CHECK(linked != std::string::npos);
	CHECK(greeted < linked && linked < offer);
	CHECK(silent != std::string::npos);
	CHECK(ended < silent && silent < due);
}

/* В студийном режиме в эфире — частная копия сцены, а фронтенд отдаёт оригинал, который стример правит. */
OVERLAY_TEST(TheWatchReadsWhatChannelZeroDrawsAndNotTheEditedScene)
{
	std::string watch = read_text("cover_watch.cpp");
	std::string facts = read_text("cover_facts.cpp");

	CHECK(has(facts, "obs_get_output_source(0)"));
	CHECK(has(facts, "drawn_by(output)"));
	CHECK(has(facts, "obs_enum_canvases("));
	CHECK(!has(watch + facts, "obs_frontend_get_current_scene("));
}

OVERLAY_TEST(TheProgramIsReadInOneSharedPlace)
{
	CHECK(has(read_text("on_air.cpp"), "obs_source_t *program_now()\n{"));
	CHECK(!has(read_text("youtube_canvas.cpp"), "obs_source_t *program_now()\n{"));
}

OVERLAY_TEST(EverySignalThatMayOpenTheBackgroundIsHeard)
{
	std::string watch = read_text("cover_watch.cpp");

	for (const char *signal : {"transition_start", "channel_change", "item_visible", "item_add", "item_remove",
				   "reorder", "item_transform", "hooked", "unhooked"}) {
		CHECK(has(watch, std::string("\"") + signal + "\""));
	}
}

/* Сигнал приходит из любого потока, порой под замком сцены: он только просит один взгляд потока интерфейса. */
OVERLAY_TEST(ASignalOnlyAsksForALook)
{
	std::string watch = read_text("cover_watch.cpp");

	for (const char *head : {"void on_change(void *param", "void on_start(void *param"}) {
		std::string handler = body_of(watch, head);

		CHECK(!handler.empty());
		CHECK(!has(handler, "obs_"));
		CHECK(!has(handler, "look()"));
	}

	std::string asked = body_of(watch, "void CoverWatch::ask()");

	CHECK(has(asked, "asked.exchange(true)"));
	CHECK(has(asked, "Qt::QueuedConnection"));
}
