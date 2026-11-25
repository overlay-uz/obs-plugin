/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "theme_text.hpp"

#include <cstdio>
#include <fstream>
#include <regex>
#include <set>
#include <sstream>

#include "testing.hpp"

#ifndef OVERLAY_OBS_DIR
#define OVERLAY_OBS_DIR "../obs"
#endif

namespace {

/* Файлы Qt родного дока: каждый класс темы, что они ставят, стоит в них строкой. */
const char *DOCK_SOURCES[] = {"dock_elements.cpp", "dock_lists.cpp", "dock_native.cpp", "dock_native_press.cpp",
			      "dock_panel.cpp"};

std::string read_source(const std::string &name)
{
	std::ifstream file(std::string(OVERLAY_OBS_DIR) + "/" + name);
	std::stringstream text;

	text << file.rdbuf();

	return text.str();
}

std::set<std::string> dock_classes()
{
	const std::regex literal("\"((text|button)-[a-z-]+)\"");
	std::set<std::string> found;

	for (const char *name : DOCK_SOURCES) {
		const std::string text = read_source(name);

		for (std::sregex_iterator it(text.begin(), text.end(), literal), end; it != end; ++it) {
			found.insert((*it)[1].str());
		}
	}

	return found;
}

} // namespace

OVERLAY_TEST(DockSourcesSetThemeClasses)
{
	const std::set<std::string> found = dock_classes();

	CHECK(found.count("text-muted") == 1);
	CHECK(found.count("text-danger") == 1);
	CHECK(found.count("button-primary") == 1);
}

OVERLAY_TEST(DockSetsOnlyClassesThatKeepTheBaseSize)
{
	for (const std::string &name : dock_classes()) {
		const bool keeps = overlay::dock::keeps_base_size(name);

		CHECK(keeps);

		if (!keeps) {
			std::fprintf(stderr, "  class %s changes the font size in an OBS theme\n", name.c_str());
		}
	}
}

OVERLAY_TEST(HeadingAndLargeChangeTheSize)
{
	CHECK(!overlay::dock::keeps_base_size("text-heading"));
	CHECK(!overlay::dock::keeps_base_size("text-title"));
	CHECK(!overlay::dock::keeps_base_size("text-large"));
	CHECK(!overlay::dock::keeps_base_size("text-unknown"));
}

OVERLAY_TEST(YamiRulesCarryTheThemeFileSizes)
{
	const std::string rules = overlay::dock::yami_text_rules();

	CHECK(rules.find("QLabel[class~=\"text-heading\"] { font-size: 25pt; font-weight: bold; }") !=
	      std::string::npos);
	CHECK(rules.find("QLabel[class~=\"text-title\"] { font-size: 11pt; font-weight: bold; }") != std::string::npos);
	CHECK(rules.find("QLabel[class~=\"text-large\"] { font-size: 11pt; }") != std::string::npos);
	CHECK(rules.find("text-muted") == std::string::npos);
}
