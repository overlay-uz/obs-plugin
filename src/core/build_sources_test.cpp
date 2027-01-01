/* SPDX-License-Identifier: GPL-2.0-or-later */

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <regex>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "testing.hpp"

#ifndef OVERLAY_OBS_DIR
#define OVERLAY_OBS_DIR "../obs"
#endif

/*
 * Сборка плагина берёт каждый модуль: `test.sh` собирает каждый модуль `src/core` сам, а CMake — только названные в
 * `CMakeLists.txt`, так что забытый модуль проходит тесты ядра и роняет загрузку в OBS неразрешённым символом. Файл,
 * который слой OBS открывает по имени из `data/` (`obs_module_file("…")`), лежит там: без него эффект молча не
 * соберётся.
 */

namespace {

namespace fs = std::filesystem;

const std::set<std::string> TEST_ONLY = {"testing.cpp", "dock_testing.cpp"}; // помощники тестов, не плагин

/* plugin_dir — папка `apps/plugin`; путь `OVERLAY_OBS_DIR` из `test.sh` идёт через `..`. */
fs::path plugin_dir()
{
	return fs::path(OVERLAY_OBS_DIR).lexically_normal().parent_path().parent_path();
}

std::string read_text(const fs::path &path)
{
	std::ifstream file(path);
	std::stringstream text;

	text << file.rdbuf();

	return text.str();
}

/* unlisted — модули `src/core` и `src/obs`, которых нет в `CMakeLists.txt`. */
int unlisted()
{
	const fs::path src = plugin_dir() / "src";
	const std::string cmake = read_text(plugin_dir() / "CMakeLists.txt");
	int found = 0;

	for (const char *folder : {"core", "obs"}) {
		for (const fs::directory_entry &entry : fs::directory_iterator(src / folder)) {
			std::string name = entry.path().filename().string();
			bool module = entry.path().extension() == ".cpp" && name.find("_test.cpp") == std::string::npos;

			if (!module || TEST_ONLY.count(name) > 0) {
				continue;
			}

			if (cmake.find("src/" + std::string(folder) + "/" + name + "\n") == std::string::npos) {
				std::fprintf(stderr, "  src/%s/%s is not in CMakeLists.txt\n", folder, name.c_str());
				found++;
			}
		}
	}

	return found;
}

/* data_names — имена `obs_module_file("…")` в слое OBS. */
std::vector<std::string> data_names()
{
	const std::regex named("obs_module_file\\(\"([^\"]+)\"\\)");
	std::vector<std::string> names;

	for (const fs::directory_entry &entry : fs::directory_iterator(plugin_dir() / "src" / "obs")) {
		std::string text = read_text(entry.path());

		for (std::sregex_iterator match(text.begin(), text.end(), named); match != std::sregex_iterator();
		     ++match) {
			names.push_back((*match)[1].str());
		}
	}

	return names;
}

} // namespace

OVERLAY_TEST(EveryDataFileTheOBSLayerOpensShipsInData)
{
	std::vector<std::string> names = data_names();

	CHECK(!names.empty());

	for (const std::string &name : names) {
		if (!fs::exists(plugin_dir() / "data" / name)) {
			std::fprintf(stderr, "  data/%s is missing\n", name.c_str());
		}

		CHECK(fs::exists(plugin_dir() / "data" / name));
	}
}

OVERLAY_TEST(EveryModuleIsInThePluginBuild)
{
	CHECK(!read_text(plugin_dir() / "CMakeLists.txt").empty());
	CHECK(unlisted() == 0);
}
