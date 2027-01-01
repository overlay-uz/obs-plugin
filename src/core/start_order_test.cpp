/* SPDX-License-Identifier: GPL-2.0-or-later */

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include "testing.hpp"

#ifndef OVERLAY_OBS_DIR
#define OVERLAY_OBS_DIR "../obs"
#endif

/*
 * Порядок старта цели в слое OBS: заслон (`start_hold`) решается раньше печати ключа и выхода, а старт заново
 * своей картинки идёт как `StartWay::Restart`. Тесты читают код плагина, как `ready_gate_test.cpp`.
 */

namespace {

namespace fs = std::filesystem;

std::string read_text(const std::string &name)
{
	std::ifstream file(fs::path(OVERLAY_OBS_DIR) / name);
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

/* in_order — есть ли в тексте обе строки, и второй нет раньше первой. */
bool in_order(const std::string &text, const std::string &first, const std::string &second)
{
	size_t before = text.find(first);
	size_t after = text.find(second);

	return before != std::string::npos && after != std::string::npos && before < after;
}

} // namespace

OVERLAY_TEST(TheHoldComesBeforeTheKeyAndTheOutput)
{
	std::string body = body_of(read_text("multistream.cpp"), "void Multistream::start_stored(");
	size_t hold = body.find("start_hold(");
	size_t key = body.find("unseal(");
	size_t output = body.find("start_one(");

	CHECK(hold != std::string::npos);
	CHECK(key != std::string::npos);
	CHECK(output != std::string::npos);
	CHECK(hold < key);
	CHECK(hold < output);
}

OVERLAY_TEST(TheOwnPictureFallbackRestartsAsALiveTarget)
{
	std::string restart = body_of(read_text("multistream_picture.cpp"), "void Multistream::restart_shared(");
	std::string on_air = body_of(read_text("multistream.cpp"), "void Multistream::start_on_air(");

	CHECK(restart.find("start_stored(*stored, StartWay::Restart)") != std::string::npos);
	CHECK(on_air.find("start_stored(*stored, StartWay::OnAir)") != std::string::npos);
}

/*
 * Настройки, не прочитанные при загрузке модуля, читаются ещё раз раньше частей, что их берут.
 */
OVERLAY_TEST(AHeldConfigIsReadAgainBeforeThePartsTakeIt)
{
	std::string app = read_text("app.cpp");
	std::string post_load = body_of(app, "void App::post_load()");
	std::string event = body_of(app, "void App::on_frontend_event(");
	size_t after_load = post_load.find("store.read_again()");
	size_t loaded = event.find("take_late_settings(event)");

	CHECK(after_load != std::string::npos);
	CHECK(after_load < post_load.find("add_dock()"));
	CHECK(loaded != std::string::npos);
	CHECK(loaded < event.find("streams.on_frontend_event(event)"));
}

OVERLAY_TEST(AConfigReadLateBringsItsServerToTheFilterAndTheLimits)
{
	std::string app = read_text("app.cpp");
	std::string server = body_of(app, "void App::take_server()");
	std::string late = body_of(app, "void App::take_late_settings(");
	std::string post_load = body_of(app, "void App::post_load()");
	std::string event = body_of(app, "void App::on_frontend_event(");
	std::string built = "\n\torigin = app_origin(store.config().server);\n"
			    "\tfilter = std::make_unique<EventFilter>(origin);\n"
			    "\tlimits = std::make_unique<Limits>(obs_facts(), origin);";

	CHECK(in_order(server, "lock(filter_mutex);", built));
	CHECK(in_order(post_load, "if (store.read_again()) {\n\t\ttake_server();\n\t}", "listen_events("));
	CHECK(in_order(late, "store.read_again()", "take_server();"));
	CHECK(in_order(event, "take_late_settings(event);", "finished_loading();"));
}

/* Родной док заведён в `post_load` с умолчаниями: прочитанное позже он получает там же, где остальные части. */
OVERLAY_TEST(AConfigReadLateReachesTheNativeDock)
{
	std::string late = body_of(read_text("app.cpp"), "void App::take_late_settings(");
	std::string taken = body_of(read_text("dock_native.cpp"), "void NativeDocks::take_settings(");

	CHECK(in_order(late, "store.read_again()", "Config config = store.config();"));
	CHECK(in_order(late, "Config config = store.config();", "native.take_settings(config.docks, config.cues);"));
	CHECK(taken.find("\tremembered = known;") != std::string::npos);
	CHECK(taken.find("\tcues = cues_on;") != std::string::npos);
	CHECK(taken.find("obs_") == std::string::npos);
}

/* Адрес сервера бывает прочитан позже кнопки: запомнив его при запуске, она вела бы на сервер из умолчаний. */
OVERLAY_TEST(TheConfigureButtonAsksForItsPageWhenItIsPressed)
{
	std::string docks = body_of(read_text("app.cpp"), "void App::add_native_docks()");
	std::string button = body_of(read_text("dock_panel.cpp"), "void ViewPanel::add_configure(");
	std::string asked = "setup.configure_url = [this] {\n"
			    "\t\treturn dashboard_url(store.config().server, DashboardPage::Dock);\n\t};";

	CHECK(docks.find(asked) != std::string::npos);
	CHECK(button.find("QUrl(QString::fromStdString(page()))") > button.find("&QPushButton::clicked"));
	CHECK(button.find("QUrl(QString::fromStdString(page()))") != std::string::npos);
}

OVERLAY_TEST(ThePartsAskWhoseServerItIsWhenTheyNeedIt)
{
	std::string post_load = body_of(read_text("app.cpp"), "void App::post_load()");

	CHECK(in_order(post_load, "ours = [this] {\n\t\treturn origin;\n\t};", "cover.start(ours);"));
	CHECK(in_order(post_load, "ours = [this] {", "streams_options.origin = ours;"));
}

OVERLAY_TEST(ACanvasOfAnotherPluginBeforeOurStartAsksNobody)
{
	std::string find = body_of(read_text("vertical_canvas.cpp"), "void VerticalCanvas::find()");

	CHECK(in_order(find, "if (options.origin) {\n", "quiet_ours(options.origin());"));
}

/* До `FINISHED_LOADING` профиль и сервис эфира спрашивать нельзя: выпуск 0.7.0 ронял на этом OBS при каждом старте. */
OVERLAY_TEST(TheProfileFollowsTheCanvasOnlyAfterLoading)
{
	std::string follow = body_of(read_text("vertical_canvas.cpp"), "void VerticalCanvas::follow_dual()");

	CHECK(in_order(follow, "if (clearing || !frontend_gate().open()) {\n\t\treturn;", "dual_facts("));
}

/* Сверка с холстом пишет в профиль: что застали выходы OBS, читается раньше неё. */
OVERLAY_TEST(WhatObsPickedUpIsReadBeforeTheProfileIsWritten)
{
	std::string event = body_of(read_text("streams.cpp"), "void Streams::multistream_event(");

	CHECK(in_order(event, "vertical.outputs_built(", "vertical.refresh_wanted();"));
	CHECK(in_order(body_of(read_text("streams.cpp"), "void Streams::on_frontend_event("),
		       "multistream_event(event);", "vertical_event(event);"));
}

OVERLAY_TEST(AConfigReadByAWriteDoesNotPromiseTheLink)
{
	std::string store = read_text("store.cpp");
	std::string started = body_of(store, "bool Store::read_again()");
	std::string written = body_of(store, "void Store::change(");

	CHECK(in_order(started, "file.read_again()", "its settings are back"));
	CHECK(in_order(written, "!file.is_unread()", "only a start of OBS raises the link by them"));
	CHECK(written.find("are back") == std::string::npos);
	CHECK(body_of(store, "void Store::tell_read_late(").find("are back") == std::string::npos);
}

OVERLAY_TEST(TheJournalNamesTheTargetsWithoutRoom)
{
	std::string late = body_of(read_text("store.cpp"), "void Store::tell_read_late(");
	size_t left = late.find("file.left_out()");

	CHECK(left != std::string::npos);
	CHECK(late.find("obs_log(LOG_WARNING", left) != std::string::npos);
}
