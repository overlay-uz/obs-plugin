/* SPDX-License-Identifier: GPL-2.0-or-later */

#include <filesystem>
#include <fstream>
#include <regex>
#include <sstream>
#include <string>

#include "testing.hpp"

#ifndef OVERLAY_OBS_DIR
#define OVERLAY_OBS_DIR "../obs"
#endif

/*
 * Безопасный запуск в точках входа модуля: метка пишется раньше всего, кроме поиска второй копии, а безопасный
 * запуск уходит раньше, чем `App` что-то загрузит. Тесты читают код плагина, как `ready_gate_test.cpp`.
 */

namespace {

namespace fs = std::filesystem;

std::string read_text(const fs::path &path)
{
	std::ifstream file(path);
	std::stringstream text;

	text << file.rdbuf();

	return text.str();
}

std::string plugin_main()
{
	return read_text(fs::path(OVERLAY_OBS_DIR) / ".." / "plugin-main.cpp");
}

std::string safe_start()
{
	return read_text(fs::path(OVERLAY_OBS_DIR) / "safe_start.cpp");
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

/* safe_exit — где в теле стоит `if (run.safe()) { … return …; }`; нет — `npos`. */
size_t safe_exit(const std::string &body)
{
	const std::regex branch("if \\(run\\.safe\\(\\)\\) \\{[^}]*return");
	std::smatch found;

	if (!std::regex_search(body, found, branch)) {
		return std::string::npos;
	}

	return static_cast<size_t>(found.position(0));
}

} // namespace

OVERLAY_TEST(TheMarkIsWrittenRightAfterTheTwinCheck)
{
	std::string body = body_of(plugin_main(), "bool obs_module_load(");
	size_t twin = body.find("has_twin()");
	size_t mark = body.find("run.begin(");
	size_t curl = body.find("curl_global_init(");

	CHECK(twin != std::string::npos);
	CHECK(mark != std::string::npos);
	CHECK(twin < mark);
	CHECK(mark < curl);
}

/* Непрочитанная метка и непрочитанные настройки ждут вместе: поток окна OBS они держат не дольше, чем одна из них. */
OVERLAY_TEST(TheMarkAndTheSettingsWaitForTheirFilesTogether)
{
	std::string store = read_text(fs::path(OVERLAY_OBS_DIR) / "store.cpp");
	std::string door = body_of(store, "FileDoor module_file_door(");
	std::string mark = body_of(read_text(fs::path(OVERLAY_OBS_DIR) / "run_mark.cpp"), "void RunMark::begin()");

	CHECK(door.find("static StartPauses pauses(rest_between_reads);") != std::string::npos);
	CHECK(door.find("return pauses.wait();") != std::string::npos);
	CHECK(body_of(store, "void Store::load()").find("module_file_door(\"config.json\")") != std::string::npos);
	CHECK(mark.find("module_file_door(\"run.json\")") != std::string::npos);
}

OVERLAY_TEST(SafeStartLoadsNothingOfTheApp)
{
	std::string body = body_of(plugin_main(), "bool obs_module_load(");
	size_t safe = safe_exit(body);
	size_t app = body.find("app.load()");

	CHECK(safe != std::string::npos);
	CHECK(app != std::string::npos);
	CHECK(safe < app);
}

OVERLAY_TEST(SafeStartPostLoadsOnlyItsDock)
{
	std::string body = body_of(plugin_main(), "void obs_module_post_load(");
	size_t stage = body.find("run.reach(overlay::run::Stage::PostLoad)");
	size_t safe = safe_exit(body);
	size_t app = body.find("app.post_load()");

	CHECK(stage != std::string::npos);
	CHECK(safe != std::string::npos);
	CHECK(app != std::string::npos);
	CHECK(stage < safe);
	CHECK(safe < app);
}

OVERLAY_TEST(TheSafeDockIsShownOnlyOnceOBSHasLoaded)
{
	std::string text = safe_start();
	std::string add = body_of(text, "void SafeDock::add(");
	std::string event = body_of(text, "void SafeDock::on_frontend_event(");
	size_t loaded = event.find("OBS_FRONTEND_EVENT_FINISHED_LOADING");
	size_t show = event.find("->show()");

	CHECK(!add.empty());
	CHECK(add.find("show()") == std::string::npos);
	CHECK(add.find("addDockWidget(") == std::string::npos);
	CHECK(add.find("QTimer") == std::string::npos);
	CHECK(loaded != std::string::npos);
	CHECK(show != std::string::npos);
	CHECK(loaded < show);
}

/* Первую минуту док прячет раскладка профиля: взгляд показывает его снова, а возврат не считает это рукой стримера. */
OVERLAY_TEST(TheFirstMinuteRuleBindsTheLookAndTheReturn)
{
	std::string text = safe_start();

	CHECK(body_of(text, "void SafeDock::on_frontend_event(").find("->watch()") != std::string::npos);
	CHECK(body_of(text, "void SafeDock::watch()").find("safe::shows_again(") != std::string::npos);
	CHECK(body_of(text, "void SafeDock::put_back()").find("now.hidden && !safe::shows_again(") !=
	      std::string::npos);
}

/* Убранный на время записи док помечен до того, как его возврат встал в очередь, и пометку снимает показ. */
OVERLAY_TEST(TheSafeDockPutAwayForTheSaveIsMarkedUntilItIsShown)
{
	std::string text = safe_start();
	std::string put_back = body_of(text, "void SafeDock::put_back()");
	size_t away = put_back.find("shown.away = true;");

	CHECK(away != std::string::npos);
	CHECK(away < put_back.find("QMetaObject::invokeMethod("));
	CHECK(body_of(text, "void SafeDock::show()").find("shown.away = false;") != std::string::npos);
}

OVERLAY_TEST(TheSafeDockGoesBackBeforeOBSSavesTheLayout)
{
	std::string text = safe_start();

	CHECK(body_of(text, "void SafeDock::on_frontend_event(").find("obs_frontend_add_save_callback(on_save") !=
	      std::string::npos);
	CHECK(body_of(text, "void SafeDock::on_save(").find("->put_back()") != std::string::npos);
}
