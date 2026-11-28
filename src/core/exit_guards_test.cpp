/* SPDX-License-Identifier: GPL-2.0-or-later */

#include <fstream>
#include <regex>
#include <sstream>
#include <string>

#include "testing.hpp"

#ifndef OVERLAY_OBS_DIR
#define OVERLAY_OBS_DIR "../obs"
#endif

/*
 * Выход OBS: шаги `App`, что заводят поток (связь, привязка), первым делом смотрят на `shut`. Привязка,
 * что кончилась во время выхода, иначе завела бы поток после `shut_down`, и OBS упал бы на нём.
 */

namespace {

std::string app_source()
{
	std::ifstream file(std::string(OVERLAY_OBS_DIR) + "/app.cpp");
	std::stringstream text;

	text << file.rdbuf();

	return text.str();
}

/* guarded — тело `App::<name>` начинается с `if (shut) { return; }`. */
bool guarded(const std::string &text, const std::string &name)
{
	const std::regex head("void App::" + name + "\\([^)]*\\)\\s*\\{\\s*if \\(shut\\) \\{\\s*return;");

	return std::regex_search(text, head);
}

} // namespace

OVERLAY_TEST(EveryStepThatStartsAThreadStopsAfterTheExit)
{
	const std::string text = app_source();

	CHECK(!text.empty());
	CHECK(guarded(text, "start_link"));
	CHECK(guarded(text, "press_pair"));
	CHECK(guarded(text, "on_paired"));
}
