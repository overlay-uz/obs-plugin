/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "look_converge.hpp"

#include <algorithm>
#include <map>
#include <string>
#include <vector>

#include "testing.hpp"

/*
 * Схождение над подделкой OBS: список переходов с настройками стингеров, текущий переход, идёт ли переход, фильтры
 * источников. Каждый шаг двери пишется в журнал подделки, так что тронутый чужой объект виден.
 */

namespace {

using overlay::look::CameraWord;
using overlay::look::FilterHere;
using overlay::look::OwnTransition;
using overlay::look::StingerSettings;
using overlay::look::TransitionEntry;
using overlay::look::TransitionWord;

/* FakeObs — переходы и фильтры OBS для двери; `touched` — uuid каждого объекта, что дверь правила. */
struct FakeObs {
	std::vector<TransitionEntry> list;
	std::map<std::string, StingerSettings> settings;
	std::string current;
	bool running = false;
	std::map<std::string, std::string> filters; // источник → чей фильтр нашего имени: `ours` или `foreign`
	std::vector<std::string> cameras;
	std::vector<std::string> others = {"window-1"}; // источники, что не камера
	bool effect_works = true;
	std::vector<std::string> touched;
};

FakeObs streamer_obs()
{
	FakeObs obs;
	StingerSettings own_stinger;
	StingerSettings other_stinger;

	own_stinger.path = "";
	other_stinger.path = "C:/intro.webm";
	other_stinger.point = 400;
	obs.list = {
		{"fade-1", "Fade", "fade_transition"},
		{"cut-1", "Cut", "cut_transition"},
		{"other-1", "Intro", "obs_stinger_transition"},
		{"ours-1", "Overlay · Переход", "obs_stinger_transition"},
	};
	obs.settings["ours-1"] = own_stinger;
	obs.settings["other-1"] = other_stinger;
	obs.current = "fade-1";
	obs.cameras = {"cam-1", "cam-2"};

	return obs;
}

overlay::look::TransitionDoor door_of(FakeObs &obs)
{
	overlay::look::TransitionDoor door;

	door.list = [&obs] {
		return obs.list;
	};
	door.current = [&obs] {
		return obs.current;
	};
	door.running = [&obs] {
		return obs.running;
	};
	door.read = [&obs](const std::string &uuid) {
		return obs.settings[uuid];
	};
	door.write = [&obs](const std::string &uuid, const StingerSettings &given) {
		obs.settings[uuid] = given;
		obs.touched.push_back(uuid);
	};
	door.make_current = [&obs](const std::string &uuid) {
		obs.current = uuid;
	};

	return door;
}

overlay::look::CameraDoor camera_door_of(FakeObs &obs)
{
	overlay::look::CameraDoor door;

	door.camera = [&obs](const std::string &uuid) {
		return std::find(obs.cameras.begin(), obs.cameras.end(), uuid) != obs.cameras.end();
	};
	door.filter = [&obs](const std::string &uuid) {
		auto found = obs.filters.find(uuid);
		bool camera = std::find(obs.cameras.begin(), obs.cameras.end(), uuid) != obs.cameras.end();
		bool other = std::find(obs.others.begin(), obs.others.end(), uuid) != obs.others.end();

		if (!camera && !other) {
			return FilterHere::NoSource;
		}

		if (found == obs.filters.end()) {
			return FilterHere::None;
		}

		return found->second == "ours" ? FilterHere::Ours : FilterHere::Foreign;
	};
	door.put = [&obs](const overlay::look::Camera &camera) {
		obs.filters[camera.source_uuid] = "ours";
		obs.touched.push_back(camera.source_uuid);

		return obs.effect_works;
	};
	door.remove = [&obs](const std::string &uuid) {
		obs.filters.erase(uuid);
		obs.touched.push_back(uuid);
	};

	return door;
}

StingerSettings look_file()
{
	StingerSettings wanted;

	wanted.path = "C:/cache/abc.webm";
	wanted.point_type = 0;
	wanted.point = 750;

	return wanted;
}

overlay::look::Camera camera_of(const std::string &uuid)
{
	overlay::look::Camera camera;

	camera.source_uuid = uuid;
	camera.effect = "vhs";
	camera.strength = 0.5;

	return camera;
}

bool touched_only(const FakeObs &obs, const std::string &uuid)
{
	for (const std::string &touched : obs.touched) {
		if (touched != uuid) {
			return false;
		}
	}

	return true;
}

} // namespace

OVERLAY_TEST(TheNamedStingerBecomesCurrentWithTheLookFile)
{
	FakeObs obs = streamer_obs();

	overlay::look::TransitionResult result =
		overlay::look::converge_transition(look_file(), std::nullopt, door_of(obs));

	CHECK(result.word == TransitionWord::Set);
	CHECK(result.edited);
	CHECK(obs.current == "ours-1");
	CHECK(obs.settings["ours-1"] == look_file());
	CHECK(result.own.has_value());
	CHECK(result.own->previous_uuid == "fade-1");
	CHECK(result.own->previous_name == "Fade");
	CHECK(result.own->before.path.empty());
	CHECK(touched_only(obs, "ours-1"));
}

OVERLAY_TEST(ClearingRestoresThePreviousTransitionAndTouchesNothingElse)
{
	FakeObs obs = streamer_obs();
	overlay::look::TransitionDoor door = door_of(obs);
	StingerSettings other_before = obs.settings["other-1"];

	overlay::look::TransitionResult set = overlay::look::converge_transition(look_file(), std::nullopt, door);
	overlay::look::TransitionResult cleared = overlay::look::converge_transition(std::nullopt, set.own, door);

	CHECK(cleared.word == TransitionWord::Cleared);
	CHECK(obs.current == "fade-1");
	CHECK(obs.settings["ours-1"].path.empty());
	CHECK(obs.settings["other-1"] == other_before);
	CHECK(!cleared.own.has_value());
	CHECK(touched_only(obs, "ours-1"));
}

OVERLAY_TEST(ARecordedPreviousIsFoundByNameAfterNewUuids)
{
	FakeObs obs = streamer_obs();
	overlay::look::TransitionDoor door = door_of(obs);
	overlay::look::TransitionResult set = overlay::look::converge_transition(look_file(), std::nullopt, door);

	obs.list[0].uuid = "fade-2";

	overlay::look::converge_transition(std::nullopt, set.own, door);

	CHECK(obs.current == "fade-2");
}

OVERLAY_TEST(AStreamersChoiceAfterOursStaysOnClearing)
{
	FakeObs obs = streamer_obs();
	overlay::look::TransitionDoor door = door_of(obs);
	overlay::look::TransitionResult set = overlay::look::converge_transition(look_file(), std::nullopt, door);

	obs.current = "cut-1";

	overlay::look::converge_transition(std::nullopt, set.own, door);

	CHECK(obs.current == "cut-1");
	CHECK(obs.settings["ours-1"].path.empty());
}

OVERLAY_TEST(NothingChangesWhileATransitionRuns)
{
	FakeObs obs = streamer_obs();

	obs.running = true;

	overlay::look::TransitionResult result =
		overlay::look::converge_transition(look_file(), std::nullopt, door_of(obs));

	CHECK(result.word == TransitionWord::Busy);
	CHECK(obs.current == "fade-1");
	CHECK(obs.touched.empty());
	CHECK(!result.own.has_value());
}

OVERLAY_TEST(ClearingWaitsForTheRunningTransition)
{
	FakeObs obs = streamer_obs();
	overlay::look::TransitionDoor door = door_of(obs);
	overlay::look::TransitionResult set = overlay::look::converge_transition(look_file(), std::nullopt, door);

	obs.running = true;
	obs.touched.clear();

	overlay::look::TransitionResult busy = overlay::look::converge_transition(std::nullopt, set.own, door);

	CHECK(busy.word == TransitionWord::Busy);
	CHECK(obs.current == "ours-1");
	CHECK(obs.touched.empty());
	CHECK(busy.own.has_value());
}

OVERLAY_TEST(WithoutTheNamedStingerTheStepIsManual)
{
	FakeObs obs = streamer_obs();

	obs.list.pop_back();

	overlay::look::TransitionResult result =
		overlay::look::converge_transition(look_file(), std::nullopt, door_of(obs));

	CHECK(result.word == TransitionWord::Manual);
	CHECK(obs.current == "fade-1");
	CHECK(obs.touched.empty());
}

OVERLAY_TEST(TheEnglishNameIsAdoptedAndClearedTheSameWay)
{
	FakeObs obs = streamer_obs();
	overlay::look::TransitionDoor door = door_of(obs);

	obs.list.back().name = "Overlay · Transition";

	overlay::look::TransitionResult set = overlay::look::converge_transition(look_file(), std::nullopt, door);

	CHECK(set.word == TransitionWord::Set);
	CHECK(obs.current == "ours-1");
	CHECK(obs.settings["ours-1"] == look_file());
	CHECK(set.own.has_value());
	CHECK(set.own->previous_uuid == "fade-1");

	overlay::look::TransitionResult cleared = overlay::look::converge_transition(std::nullopt, set.own, door);

	CHECK(cleared.word == TransitionWord::Cleared);
	CHECK(obs.current == "fade-1");
	CHECK(obs.settings["ours-1"].path.empty());
	CHECK(touched_only(obs, "ours-1"));
}

OVERLAY_TEST(WithBothNamesTheRussianIsOursAndTheOtherStaysUntouched)
{
	FakeObs obs = streamer_obs();
	overlay::look::TransitionDoor door = door_of(obs);
	StingerSettings english_before;

	english_before.path = "C:/english.webm";
	english_before.point = 300;
	obs.list.insert(obs.list.begin(), {"english-1", "Overlay · Transition", "obs_stinger_transition"});
	obs.settings["english-1"] = english_before;

	overlay::look::TransitionResult set = overlay::look::converge_transition(look_file(), std::nullopt, door);

	CHECK(set.word == TransitionWord::Set);
	CHECK(obs.current == "ours-1");
	CHECK(obs.settings["english-1"] == english_before);

	overlay::look::converge_transition(std::nullopt, set.own, door);

	CHECK(obs.current == "fade-1");
	CHECK(obs.settings["english-1"] == english_before);
	CHECK(touched_only(obs, "ours-1"));
}

OVERLAY_TEST(TheFirstSetRecordsTheAdoptedStinger)
{
	FakeObs obs = streamer_obs();

	overlay::look::TransitionResult set =
		overlay::look::converge_transition(look_file(), std::nullopt, door_of(obs));

	CHECK(set.own.has_value());
	CHECK(set.own->uuid == "ours-1");
}

OVERLAY_TEST(ARussianStingerAddedAfterTheEnglishOneStaysUntouched)
{
	FakeObs obs = streamer_obs();
	overlay::look::TransitionDoor door = door_of(obs);
	StingerSettings russian_own;

	obs.list.back().name = "Overlay · Transition";

	overlay::look::TransitionResult set = overlay::look::converge_transition(look_file(), std::nullopt, door);

	russian_own.path = "C:/mine.webm";
	russian_own.point = 500;
	obs.list.push_back({"russian-1", "Overlay · Переход", "obs_stinger_transition"});
	obs.settings["russian-1"] = russian_own;

	overlay::look::TransitionResult again = overlay::look::converge_transition(look_file(), set.own, door);
	overlay::look::TransitionResult cleared = overlay::look::converge_transition(std::nullopt, again.own, door);

	CHECK(again.word == TransitionWord::Set);
	CHECK(cleared.word == TransitionWord::Cleared);
	CHECK(obs.current == "fade-1");
	CHECK(obs.settings["ours-1"].path.empty());
	CHECK(obs.settings["russian-1"] == russian_own);
	CHECK(touched_only(obs, "ours-1"));
}

OVERLAY_TEST(AfterTheAdoptedStingerIsGoneTheOtherNameIsAdoptedAfresh)
{
	FakeObs obs = streamer_obs();
	overlay::look::TransitionDoor door = door_of(obs);
	StingerSettings russian_own;

	obs.list.back().name = "Overlay · Transition";

	overlay::look::TransitionResult set = overlay::look::converge_transition(look_file(), std::nullopt, door);

	russian_own.path = "C:/mine.webm";
	russian_own.point = 500;
	obs.list.pop_back();
	obs.list.push_back({"russian-1", "Overlay · Переход", "obs_stinger_transition"});
	obs.settings["russian-1"] = russian_own;
	obs.current = "cut-1";

	overlay::look::TransitionResult again = overlay::look::converge_transition(look_file(), set.own, door);

	CHECK(again.word == TransitionWord::Set);
	CHECK(obs.current == "russian-1");
	CHECK(again.own->uuid == "russian-1");
	CHECK(again.own->previous_uuid == "cut-1");

	overlay::look::converge_transition(std::nullopt, again.own, door);

	CHECK(obs.current == "cut-1");
	CHECK(obs.settings["russian-1"] == russian_own);
}

OVERLAY_TEST(ANameCloseToOursIsNotAdopted)
{
	FakeObs obs = streamer_obs();

	obs.list.back().name = "Overlay · Transitions";

	overlay::look::TransitionResult result =
		overlay::look::converge_transition(look_file(), std::nullopt, door_of(obs));

	CHECK(result.word == TransitionWord::Manual);
	CHECK(obs.touched.empty());
}

OVERLAY_TEST(OurNameOnAnotherKindIsNotAdopted)
{
	FakeObs obs = streamer_obs();

	obs.list.back().kind = "fade_transition";

	overlay::look::TransitionResult result =
		overlay::look::converge_transition(look_file(), std::nullopt, door_of(obs));

	CHECK(result.word == TransitionWord::Manual);
	CHECK(obs.touched.empty());
}

OVERLAY_TEST(AStingerGoneFromTheListKeepsTheRecord)
{
	FakeObs obs = streamer_obs();
	overlay::look::TransitionDoor door = door_of(obs);
	overlay::look::TransitionResult set = overlay::look::converge_transition(look_file(), std::nullopt, door);

	obs.list.pop_back();
	obs.current = "fade-1";

	overlay::look::TransitionResult again = overlay::look::converge_transition(look_file(), set.own, door);
	overlay::look::TransitionResult cleared = overlay::look::converge_transition(std::nullopt, set.own, door);

	CHECK(again.word == TransitionWord::Manual);
	CHECK(again.own.has_value());
	CHECK(cleared.word == TransitionWord::Cleared);
	CHECK(cleared.own.has_value());
}

OVERLAY_TEST(TheSameLookAgainWritesNothing)
{
	FakeObs obs = streamer_obs();
	overlay::look::TransitionDoor door = door_of(obs);
	overlay::look::TransitionResult set = overlay::look::converge_transition(look_file(), std::nullopt, door);

	obs.touched.clear();

	overlay::look::TransitionResult again = overlay::look::converge_transition(look_file(), set.own, door);

	CHECK(again.word == TransitionWord::Set);
	CHECK(!again.edited);
	CHECK(obs.touched.empty());
	CHECK(again.own->previous_uuid == "fade-1");
}

OVERLAY_TEST(ANewFileKeepsTheFirstRecord)
{
	FakeObs obs = streamer_obs();
	overlay::look::TransitionDoor door = door_of(obs);
	overlay::look::TransitionResult set = overlay::look::converge_transition(look_file(), std::nullopt, door);
	StingerSettings next = look_file();

	next.path = "C:/cache/def.webm";

	overlay::look::TransitionResult again = overlay::look::converge_transition(next, set.own, door);
	overlay::look::converge_transition(std::nullopt, again.own, door);

	CHECK(again.edited);
	CHECK(again.own->previous_uuid == "fade-1");
	CHECK(obs.current == "fade-1");
	CHECK(obs.settings["ours-1"].path.empty());
}

OVERLAY_TEST(NothingOwnedClearsWithoutTouching)
{
	FakeObs obs = streamer_obs();

	obs.current = "ours-1";

	overlay::look::TransitionResult result =
		overlay::look::converge_transition(std::nullopt, std::nullopt, door_of(obs));

	CHECK(result.word == TransitionWord::Cleared);
	CHECK(obs.current == "ours-1");
	CHECK(obs.touched.empty());
}

OVERLAY_TEST(TheCameraFilterIsPutAndRecorded)
{
	FakeObs obs = streamer_obs();

	overlay::look::CameraResult result =
		overlay::look::converge_camera(camera_of("cam-1"), "", camera_door_of(obs));

	CHECK(result.word == CameraWord::Set);
	CHECK(result.own == "cam-1");
	CHECK(obs.filters["cam-1"] == "ours");
}

OVERLAY_TEST(AnotherCameraMovesOurFilter)
{
	FakeObs obs = streamer_obs();

	obs.filters["cam-1"] = "ours";

	overlay::look::CameraResult result =
		overlay::look::converge_camera(camera_of("cam-2"), "cam-1", camera_door_of(obs));

	CHECK(result.word == CameraWord::Set);
	CHECK(result.own == "cam-2");
	CHECK(obs.filters.count("cam-1") == 0);
	CHECK(obs.filters["cam-2"] == "ours");
}

OVERLAY_TEST(AMissingCameraTakesOurFilterOffTheFormerOne)
{
	FakeObs obs = streamer_obs();

	obs.filters["cam-1"] = "ours";

	overlay::look::CameraResult result =
		overlay::look::converge_camera(camera_of("window-1"), "cam-1", camera_door_of(obs));

	CHECK(result.word == CameraWord::Missing);
	CHECK(result.own.empty());
	CHECK(obs.filters.count("cam-1") == 0);
}

OVERLAY_TEST(ACameraAbsentFromTheCollectionKeepsItsRecord)
{
	FakeObs obs = streamer_obs();

	obs.cameras = {"cam-2"};

	overlay::look::CameraResult cleared =
		overlay::look::converge_camera(std::nullopt, "cam-1", camera_door_of(obs));
	overlay::look::CameraResult missing =
		overlay::look::converge_camera(camera_of("cam-1"), "cam-1", camera_door_of(obs));

	CHECK(cleared.word == CameraWord::Cleared);
	CHECK(cleared.own == "cam-1");
	CHECK(missing.word == CameraWord::Missing);
	CHECK(missing.own == "cam-1");
	CHECK(obs.touched.empty());
}

OVERLAY_TEST(AnEffectThatDidNotCompileAnswersFailed)
{
	FakeObs obs = streamer_obs();

	obs.effect_works = false;

	overlay::look::CameraResult result =
		overlay::look::converge_camera(camera_of("cam-1"), "", camera_door_of(obs));

	CHECK(result.word == CameraWord::Failed);
	CHECK(result.own == "cam-1");
}

OVERLAY_TEST(AForeignFilterOfOurNameIsNeverTouched)
{
	FakeObs obs = streamer_obs();

	obs.filters["cam-1"] = "foreign";

	overlay::look::CameraResult put = overlay::look::converge_camera(camera_of("cam-1"), "", camera_door_of(obs));
	overlay::look::CameraResult cleared =
		overlay::look::converge_camera(std::nullopt, "cam-1", camera_door_of(obs));

	CHECK(put.word == CameraWord::Missing);
	CHECK(cleared.word == CameraWord::Cleared);
	CHECK(obs.filters["cam-1"] == "foreign");
	CHECK(obs.touched.empty());
}

OVERLAY_TEST(ClearingTheCameraRemovesOnlyOurFilter)
{
	FakeObs obs = streamer_obs();

	obs.filters["cam-1"] = "ours";
	obs.filters["cam-2"] = "foreign";

	overlay::look::CameraResult result = overlay::look::converge_camera(std::nullopt, "cam-1", camera_door_of(obs));

	CHECK(result.word == CameraWord::Cleared);
	CHECK(result.own.empty());
	CHECK(obs.filters.count("cam-1") == 0);
	CHECK(obs.filters["cam-2"] == "foreign");
	CHECK(touched_only(obs, "cam-1"));
}

OVERLAY_TEST(AStreamersPickAfterOursBecomesThePreviousOnReapply)
{
	FakeObs obs = streamer_obs();
	overlay::look::TransitionDoor door = door_of(obs);
	overlay::look::TransitionResult set = overlay::look::converge_transition(look_file(), std::nullopt, door);

	obs.current = "cut-1";

	overlay::look::TransitionResult again = overlay::look::converge_transition(look_file(), set.own, door);

	overlay::look::converge_transition(std::nullopt, again.own, door);

	CHECK(again.own->previous_uuid == "cut-1");
	CHECK(again.own->before.path.empty());
	CHECK(obs.current == "cut-1");
}

OVERLAY_TEST(AGonePreviousFallsBackToFadeThenCut)
{
	FakeObs obs = streamer_obs();
	OwnTransition held;

	held.previous_uuid = "luma-1";
	held.previous_name = "Luma Wipe";

	std::optional<TransitionEntry> fade = overlay::look::pick_previous(obs.list, held);

	obs.list.erase(obs.list.begin());

	std::optional<TransitionEntry> cut = overlay::look::pick_previous(obs.list, held);

	CHECK(fade.has_value());
	CHECK(fade->uuid == "fade-1");
	CHECK(cut.has_value());
	CHECK(cut->uuid == "cut-1");
}

OVERLAY_TEST(SwitchingCollectionsAndBackClearsTheFirstOneRight)
{
	FakeObs first = streamer_obs();
	FakeObs second = streamer_obs();
	overlay::look::Own own;

	second.list = {{"fade-b", "Fade", "fade_transition"}, {"cut-b", "Cut", "cut_transition"}};
	second.current = "cut-b";
	second.cameras = {"cam-b"};

	overlay::look::CollectionOwn in_first;
	overlay::look::TransitionResult set =
		overlay::look::converge_transition(look_file(), std::nullopt, door_of(first));

	in_first.transition = set.own;
	in_first.camera_source = overlay::look::converge_camera(camera_of("cam-1"), "", camera_door_of(first)).own;
	own = overlay::look::with_own(own, "A", in_first);

	overlay::look::CollectionOwn in_second = overlay::look::own_in(own, "B");
	overlay::look::TransitionResult manual =
		overlay::look::converge_transition(look_file(), in_second.transition, door_of(second));
	overlay::look::CameraResult missing =
		overlay::look::converge_camera(camera_of("cam-1"), in_second.camera_source, camera_door_of(second));

	in_second.transition = manual.own;
	in_second.camera_source = missing.own;
	own = overlay::look::with_own(own, "B", in_second);

	overlay::look::CollectionOwn back = overlay::look::own_in(own, "A");

	overlay::look::converge_transition(std::nullopt, back.transition, door_of(first));
	overlay::look::converge_camera(std::nullopt, back.camera_source, camera_door_of(first));

	CHECK(manual.word == TransitionWord::Manual);
	CHECK(missing.word == CameraWord::Missing);
	CHECK(second.touched.empty());
	CHECK(second.current == "cut-b");
	CHECK(first.current == "fade-1");
	CHECK(first.settings["ours-1"].path.empty());
	CHECK(first.filters.count("cam-1") == 0);
}
