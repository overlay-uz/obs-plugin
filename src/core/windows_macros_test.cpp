/* SPDX-License-Identifier: GPL-2.0-or-later */

#include <cstdio>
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
 * Макросы Windows, которые CMake уже передаёт всей сборке (`/D` в CMakeLists.txt): свой `#define` в
 * файле даёт MSVC предупреждение C4005, а предупреждения в релизной сборке — ошибки.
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

/* redefined — файлы плагина, где стоит `#define` макроса из CMake. */
int redefined()
{
	const std::regex define("#\\s*define\\s+(WIN32_LEAN_AND_MEAN|NOMINMAX)\\b");
	const fs::path src = fs::path(OVERLAY_OBS_DIR).parent_path();
	int found = 0;

	for (const fs::directory_entry &entry : fs::recursive_directory_iterator(src)) {
		std::string extension = entry.path().extension().string();
		bool source = extension == ".cpp" || extension == ".hpp" || extension == ".h" || extension == ".c";

		if (!entry.is_regular_file() || !source || entry.path().filename() == "windows_macros_test.cpp") {
			continue;
		}

		if (std::regex_search(read_text(entry.path()), define)) {
			std::fprintf(stderr, "  %s defines a macro CMake already passes\n",
				     entry.path().string().c_str());
			found++;
		}
	}

	return found;
}

} // namespace

OVERLAY_TEST(NoSourceRedefinesTheWindowsMacrosOfCmake)
{
	CHECK(redefined() == 0);
}
