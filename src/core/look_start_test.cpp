/* SPDX-License-Identifier: GPL-2.0-or-later */

#include <fstream>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

#include "testing.hpp"

#ifndef OVERLAY_OBS_DIR
#define OVERLAY_OBS_DIR "../obs"
#endif

/*
 * Окно старта частей оформления: при загрузке модуля — только вид фильтра, а интерфейс OBS части спрашивают после
 * `FINISHED_LOADING`. Плагин 0.7.0 закрывал OBS 33 на каждом старте вызовом интерфейса из `post_load`; тесты читают
 * код плагина, как `ready_gate_test.cpp`.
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

/* calls_outside — вызовы `converge(` самого класса (не `look::converge_…` и не определение) вне этих тел. */
int calls_outside(const std::string &text, const std::vector<std::string> &bodies)
{
	const std::string call = "converge(";
	int found = 0;

	for (size_t at = text.find(call); at != std::string::npos; at = text.find(call, at + 1)) {
		char before = at > 0 ? text[at - 1] : ' ';
		bool own_call = before != ':' && before != '_';
		bool inside = false;

		for (const std::string &body : bodies) {
			size_t body_at = text.find(body);

			inside = inside || (body_at <= at && at < body_at + body.size());
		}

		if (own_call && !inside) {
			found++;
		}
	}

	return found;
}

} // namespace

OVERLAY_TEST(TheFilterAndTheFilesNeverAskTheOBSInterface)
{
	std::string filter = read_text("look_filter.cpp");
	std::string files = read_text("look_files.cpp");

	CHECK(!filter.empty());
	CHECK(!files.empty());
	CHECK(filter.find("obs_frontend_") == std::string::npos);
	CHECK(files.find("obs_frontend_") == std::string::npos);
}

OVERLAY_TEST(ModuleLoadOnlyRegistersTheFilter)
{
	std::string app = read_text("app.cpp");
	std::string load = body_of(app, "void App::load()");
	std::string post_load = body_of(app, "void App::post_load()");

	CHECK(load.find("look::register_filter();") != std::string::npos);
	CHECK(load.find("looks.") == std::string::npos);
	CHECK(post_load.find("looks.") == std::string::npos);
	CHECK(post_load.find("register_filter") == std::string::npos);
}

OVERLAY_TEST(EveryLookStepWaitsForTheEndOfLoading)
{
	std::string parts = read_text("look_parts.cpp");
	std::string apply = body_of(parts, "Answer LookParts::apply(");
	std::string clear = body_of(parts, "void LookParts::clear_if_due()");
	std::string follow = body_of(parts, "void LookParts::follow_collection()");
	const std::regex apply_guard("Answer LookParts::apply\\([^)]*\\)\\s*\\{\\s*if \\(!loaded\\) \\{");
	const std::regex clear_guard("void LookParts::clear_if_due\\(\\)\\s*\\{\\s*if \\(!loaded\\) \\{");
	const std::regex follow_guard("void LookParts::follow_collection\\(\\)\\s*\\{\\s*if \\(!loaded\\) \\{");

	CHECK(std::regex_search(parts, apply_guard));
	CHECK(std::regex_search(parts, clear_guard));
	CHECK(std::regex_search(parts, follow_guard));
	CHECK(apply.find("converge(") != std::string::npos);
	CHECK(calls_outside(parts, {apply, clear, follow}) == 0);
}

OVERLAY_TEST(TheRequestThreadNeverDownloadsAndTheExitStopsTheDownload)
{
	std::string parts = read_text("look_parts.cpp");
	std::string apply = body_of(parts, "Answer LookParts::apply(");
	std::string events = body_of(parts, "void LookParts::on_frontend_event(");
	size_t exit_at = events.find("OBS_FRONTEND_EVENT_EXIT");
	std::string exit = exit_at == std::string::npos ? "" : events.substr(exit_at);

	CHECK(apply.find("downloads->ask(") != std::string::npos);
	CHECK(apply.find("fetch(") == std::string::npos);
	CHECK(parts.find("curl_") == std::string::npos);
	CHECK(exit.substr(0, exit.find("}")).find("downloads->stop();") != std::string::npos);
}
