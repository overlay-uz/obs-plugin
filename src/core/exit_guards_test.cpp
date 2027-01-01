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
 * Выход OBS: шаги `App`, что заводят поток (связь, привязка), первым делом смотрят на `shut`. Привязка,
 * что кончилась во время выхода, иначе завела бы поток после `shut_down`, и OBS упал бы на нём.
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

std::string app_source()
{
	return read_text(fs::path(OVERLAY_OBS_DIR) / "app.cpp");
}

/* guarded — тело `App::<name>` начинается с `if (shut) { return; }`. */
bool guarded(const std::string &text, const std::string &name)
{
	const std::regex head("void App::" + name + "\\([^)]*\\)\\s*\\{\\s*if \\(shut\\) \\{\\s*return;");

	return std::regex_search(text, head);
}

/* count_of — сколько раз слово стоит в тексте. */
int count_of(const std::string &text, const std::string &word)
{
	int count = 0;

	for (size_t at = text.find(word); at != std::string::npos; at = text.find(word, at + word.size())) {
		count++;
	}

	return count;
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

/*
 * Окна плагина: на выходе и при смене коллекции OBS удаляет их вместе с родителем, а закрытый флаг комнаты — док с его
 * меню, пока крутится их `exec`. Окно на стеке она освободила бы как кучу, и `QMessageBox::warning` держит своё там же.
 */
OVERLAY_TEST(NoWindowOnTheStackRunsItsOwnLoop)
{
	const char *const on_stack[] = {
		".exec(",
		"QMessageBox::about(",
		"QMessageBox::critical(",
		"QMessageBox::information(",
		"QMessageBox::question(",
		"QMessageBox::warning(",
	};
	int found = 0;

	for (const fs::directory_entry &entry : fs::directory_iterator(OVERLAY_OBS_DIR)) {
		const std::string text = read_text(entry.path());

		for (const char *call : on_stack) {
			if (text.find(call) != std::string::npos) {
				std::fprintf(stderr, "  %s: %s\n", entry.path().filename().string().c_str(), call);
				found++;
			}
		}
	}

	CHECK(found == 0);
}

OVERLAY_TEST(TheFormIsReadOnlyIfItOutlivedItsLoop)
{
	const std::string text = read_text(fs::path(OVERLAY_OBS_DIR) / "target_form.cpp");
	size_t loop = text.find("->exec()");
	size_t check = text.find("alive == nullptr", loop);

	CHECK(loop != std::string::npos);
	CHECK(check != std::string::npos);
	CHECK(check < text.find("fields.platform->currentData()", loop));
}

/*
 * Таймеры клипов ждут на `qApp` и переживают `Clips`: новое чтение полки через 5 секунд, событие серверу через секунду.
 * Каждый несёт с собой пометку жизни и первым делом спрашивает её и выход OBS, а поля трогает потом.
 */
OVERLAY_TEST(NoTimerOfTheClipsWorksWithoutThem)
{
	const std::regex asks("QTimer::singleShot\\(\\w+, qApp, \\[this, living = alive\\] \\{\\s*"
			      "if \\((!\\*living \\|\\| left\\) \\{\\s*return;|\\*living && !left\\) \\{)");
	int timers = 0;

	for (const fs::directory_entry &entry : fs::directory_iterator(OVERLAY_OBS_DIR)) {
		if (entry.path().filename().string().rfind("clip", 0) != 0) {
			continue;
		}

		const std::string text = read_text(entry.path());
		int begun = count_of(text, "QTimer::singleShot(");
		auto first = std::sregex_iterator(text.begin(), text.end(), asks);

		timers += begun;
		CHECK(std::distance(first, std::sregex_iterator()) == begun);
	}

	CHECK(timers > 0);
}

/*
 * Сеть плагина: каждая передача libcurl отпускает свой поиск имени. Иначе её обрыв на выходе ждал бы ответа DNS, а с
 * ним и поток окна OBS.
 */
OVERLAY_TEST(EveryTransferLetsItsNameLookupGo)
{
	int transfers = 0;

	for (const fs::directory_entry &entry : fs::directory_iterator(OVERLAY_OBS_DIR)) {
		const std::string text = read_text(entry.path());
		int begun = count_of(text, "curl_easy_init(");

		transfers += begun;
		CHECK(count_of(text, "CURLOPT_QUICK_EXIT, 1L)") == begun);
	}

	CHECK(transfers > 0);
}

/*
 * Дороги к сервисам донатов: их поток встаёт с просьбой сервера, а просьбу несут потоки связи и запросов. На выходе они
 * кончаются раньше него, и просьба, что ещё шла, потока уже не заводит.
 */
OVERLAY_TEST(TheRoadsStopAfterThoseWhoAskForThemAndStartNothingLater)
{
	const std::string app = app_source();
	const std::string roads = read_text(fs::path(OVERLAY_OBS_DIR) / "roads.cpp");
	const std::regex order("link\\.stop\\(\\);\\s*worker\\.stop\\(\\);\\s*roads\\.stop\\(\\);");
	const std::regex refuses("Roads::open\\([^)]*\\)\\s*\\{[^}]*if \\(closed\\) \\{\\s*return");

	CHECK(std::regex_search(app, order));
	CHECK(std::regex_search(roads, refuses));
}

/*
 * Хост дороги — только из списка мест: ни переменной окружения, ни сборки с другим хостом, ни подмены имени у libcurl.
 * Проверка в настоящем OBS меняет имена в самом контейнере, а не в плагине.
 */
OVERLAY_TEST(TheRoadsHaveNoWayToNameAnotherHost)
{
	const fs::path core = fs::path(OVERLAY_OBS_DIR).parent_path() / "core" / "roads.cpp";
	const std::string text = read_text(fs::path(OVERLAY_OBS_DIR) / "roads.cpp") + read_text(core);

	for (const char *way : {"getenv", "#if", "CURLOPT_RESOLVE", "CURLOPT_CONNECT_TO", "CURLOPT_PORT"}) {
		CHECK(text.find(way) == std::string::npos);
	}

	CHECK(count_of(text, "http://") == 1);
	CHECK(text.find("host_of(road.place)") != std::string::npos);
}
