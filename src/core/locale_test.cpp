/* SPDX-License-Identifier: GPL-2.0-or-later */

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <string>

#include "testing.hpp"

#ifndef OVERLAY_OBS_DIR
#define OVERLAY_OBS_DIR "../obs"
#endif

/* Слова плагина в `data/locale`: одни ключи в обоих языках, и каждое слово окна площадок в них есть. */

namespace {

namespace fs = std::filesystem;

std::set<std::string> keys_of(const std::string &name)
{
	std::ifstream file(fs::path(OVERLAY_OBS_DIR) / "../../data/locale" / name);
	std::set<std::string> keys;
	std::string line;

	while (std::getline(file, line)) {
		size_t equals = line.find("=\"");

		if (equals != std::string::npos) {
			keys.insert(line.substr(0, equals));
		}
	}

	return keys;
}

/* asked_in — ключи `Targets.*`, которые называет файл слоя OBS. */
std::set<std::string> asked_in(const std::string &name)
{
	std::ifstream file(fs::path(OVERLAY_OBS_DIR) / name);
	std::stringstream stream;
	std::set<std::string> keys;

	stream << file.rdbuf();

	std::string text = stream.str();
	const std::string head = "\"Targets.";

	for (size_t at = text.find(head); at != std::string::npos; at = text.find(head, at + 1)) {
		keys.insert(text.substr(at + 1, text.find('"', at + 1) - at - 1));
	}

	return keys;
}

} // namespace

OVERLAY_TEST(BothLanguagesHaveTheSameWords)
{
	CHECK(!keys_of("en-US.ini").empty());
	CHECK(keys_of("ru-RU.ini") == keys_of("en-US.ini"));
}

OVERLAY_TEST(EveryWordOfTheTargetsWindowHasItsLine)
{
	std::set<std::string> asked = asked_in("targets_window.cpp");
	std::set<std::string> known = keys_of("en-US.ini");

	CHECK(!asked.empty());
	CHECK(std::includes(known.begin(), known.end(), asked.begin(), asked.end()));
}
