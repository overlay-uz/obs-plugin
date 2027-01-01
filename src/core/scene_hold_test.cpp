/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "scene_hold.hpp"

#include <fstream>
#include <sstream>
#include <string>

#include "testing.hpp"

#ifndef OVERLAY_OBS_DIR
#define OVERLAY_OBS_DIR "../obs"
#endif

/*
 * Когда плагин держит сцены: план по событиям и код слоя OBS, что его слушает (`ready_gate_test.cpp` читает его так
 * же). Саму гонку проигрывает запуск «Обход сцен» в настоящем OBS.
 */

namespace {

using overlay::hold::Moment;
using overlay::hold::Plan;
using overlay::hold::Step;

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

/* moment_of — слово `Moment`, что слой OBS даёт событию `event`; событие не названо — пусто. */
std::string moment_of(const std::string &event)
{
	std::string table = body_of(read_text("scene_hold.cpp"), "hold::Moment moment_of(");
	size_t named = table.find("case OBS_FRONTEND_EVENT_" + event + ":");
	size_t word = table.find("hold::Moment::", named);

	if (named == std::string::npos || word == std::string::npos) {
		return "";
	}

	word += std::string("hold::Moment::").size();

	return table.substr(word, table.find(';', word) - word);
}

} // namespace

OVERLAY_TEST(TheScenesAreTakenBeforeTheWalkAndGivenBackAfterIt)
{
	Plan plan;

	plan.take(Moment::Loaded);

	CHECK(plan.take(Moment::Clearing) == Step::Take);
	CHECK(plan.take(Moment::Other) == Step::Nothing);
	CHECK(plan.take(Moment::Cleared) == Step::GiveBack);
}

OVERLAY_TEST(NothingIsTakenBeforeOBSHasLoaded)
{
	Plan plan;

	CHECK(plan.take(Moment::Clearing) == Step::Nothing);
}

OVERLAY_TEST(AnExitWithoutACleanupStillGivesTheScenesBack)
{
	Plan plan;

	plan.take(Moment::Loaded);
	plan.take(Moment::Clearing);

	CHECK(plan.take(Moment::Exiting) == Step::GiveBack);
}

OVERLAY_TEST(NothingIsTakenAfterTheExit)
{
	Plan plan;

	plan.take(Moment::Loaded);
	plan.take(Moment::Exiting);
	plan.take(Moment::Loaded);

	CHECK(plan.take(Moment::Clearing) == Step::Nothing);
}

OVERLAY_TEST(BothWaysIntoTheWalkAreHeard)
{
	CHECK(moment_of("FINISHED_LOADING") == "Loaded");
	CHECK(moment_of("SCENE_COLLECTION_CHANGING") == "Clearing");
	CHECK(moment_of("SCRIPTING_SHUTDOWN") == "Clearing");
}

OVERLAY_TEST(EveryWayOutOfTheWalkIsHeard)
{
	CHECK(moment_of("SCENE_COLLECTION_CLEANUP") == "Cleared");
	CHECK(moment_of("SCENE_COLLECTION_CHANGED") == "Cleared");
	CHECK(moment_of("EXIT") == "Exiting");
}

/* Второе «перед очисткой» без «после»: прежние ссылки возвращаются, новые их не удваивают. */
OVERLAY_TEST(ScenesTakenTwiceAreNeverHeldTwice)
{
	std::string taken = body_of(read_text("scene_hold.cpp"), "void SceneHold::take()");
	size_t fresh = taken.find("= every_scene()");
	size_t back = taken.find("give_back()");
	size_t kept = taken.find("scenes = std::move(");

	CHECK(fresh != std::string::npos);
	CHECK(back != std::string::npos);
	CHECK(kept != std::string::npos);
	CHECK(fresh < back && back < kept);
}

OVERLAY_TEST(TheAppHandsTheHoldEveryFrontendEvent)
{
	std::string event = body_of(read_text("app.cpp"), "void App::on_frontend_event(");
	size_t heard = event.find("scene_hold.on_frontend_event(event);");
	size_t branch = event.find("if (");

	CHECK(heard != std::string::npos);
	CHECK(heard < branch);
}
