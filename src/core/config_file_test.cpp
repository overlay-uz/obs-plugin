/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "config_file.hpp"

#include <algorithm>
#include <string>

#include "testing.hpp"

/* Файл настроек, который другая программа держит при запуске: что плагин читает, что пишет и что складывает. */

namespace {

using overlay::Config;
using overlay::ConfigFile;
using overlay::FileDoor;
using overlay::FileState;
using overlay::FileText;
using overlay::SaveWord;
using overlay::local::StoredTarget;

const int HELD_FOR_GOOD = 1'000;

/* Disk — подделка файла: сколько ещё чтений его держат, что в нём и что с ним делал плагин. */
struct Disk {
	std::string text;
	bool exists = true;
	bool full = false; // запись не выходит
	int held = 0;
	int reads = 0;
	int writes = 0;
	int pauses = 0;

	FileDoor door()
	{
		FileDoor door;

		door.read = [this] {
			reads++;

			if (held > 0) {
				held--;

				return FileText{FileState::Unread, ""};
			}

			return FileText{exists ? FileState::Read : FileState::Absent, exists ? text : ""};
		};
		door.write = [this](const std::string &given) {
			writes += full ? 0 : 1;
			text = full ? text : given;
			exists = exists || !full;

			return !full;
		};
		door.wait = [this] {
			pauses++;

			return true;
		};

		return door;
	}

	Config stored() const { return overlay::parse_config(text).config; }
};

StoredTarget target_of(const std::string &id, const std::string &name, const std::string &hint)
{
	StoredTarget target;

	target.id = id;
	target.name = name;
	target.sealed_key = "sealed-" + name;
	target.hint = hint;

	return target;
}

/* saved_text — файл прошлых запусков: привязка с флагом и площадкой, две цели, сигналы дока выключены, чужое поле. */
std::string saved_text()
{
	Config config;

	config.token = "sealed-token";
	config.cues = false;
	config.placed = {"live", "health", "vertical"};
	config.room_flags.multistream = true;
	config.room_links.youtube = true;
	config.targets = {target_of("t1", "Main channel", "aaaa"), target_of("t2", "Second channel", "bbbb")};

	return overlay::config_text(R"({"later": {"kept": true}})", config);
}

/* full_config — настройки, где площадок уже восемь: `Channel 1`…`Channel 8`. */
Config full_config()
{
	Config config;

	for (int i = 1; i <= 8; i++) {
		std::string number = std::to_string(i);

		config.targets.push_back(target_of("t" + number, "Channel " + number, "a00" + number));
	}

	return config;
}

std::vector<std::string> ids_of(const Config &config)
{
	std::vector<std::string> ids;

	for (const StoredTarget &target : config.targets) {
		ids.push_back(target.id);
	}

	return ids;
}

std::string name_of(const Config &config, const std::string &id)
{
	for (const StoredTarget &target : config.targets) {
		if (target.id == id) {
			return target.name;
		}
	}

	return "";
}

/* Blind — запуск, которому файл не прочитался; `free` отпускает файл. */
struct Blind {
	Disk disk;
	ConfigFile file;

	Blind()
	{
		disk.text = saved_text();
		disk.held = HELD_FOR_GOOD;
		file.load(disk.door());
	}

	void free() { disk.held = 0; }
};

} // namespace

OVERLAY_TEST(AConfigThatIsNotThereIsWrittenWithTheDefaults)
{
	Disk disk;
	ConfigFile file;

	disk.exists = false;

	CHECK(file.load(disk.door()) == FileState::Absent);
	CHECK(disk.text == overlay::default_config_text());
	CHECK(file.problem().empty());
	CHECK(disk.pauses == 0);
}

OVERLAY_TEST(AConfigHeldForAMomentIsReadByTheRetry)
{
	Disk disk;
	ConfigFile file;

	disk.text = saved_text();
	disk.held = 2;

	CHECK(file.load(disk.door()) == FileState::Read);
	CHECK(file.config().token == "sealed-token");
	CHECK(disk.pauses == 2);
	CHECK(disk.writes == 0);
}

OVERLAY_TEST(TheStartWaitsForAHeldConfigFourPausesAtMost)
{
	Blind blind;

	CHECK(blind.file.is_unread());
	CHECK(blind.disk.reads == 5);
	CHECK(blind.disk.pauses == 4);
	CHECK(blind.file.config().token.empty());
	CHECK(blind.file.config().targets.empty());
}

OVERLAY_TEST(AnUnreadConfigIsNeverWrittenOver)
{
	Blind blind;

	SaveWord word = blind.file.change([](Config &config) { config.placed = {"live", "health"}; });

	CHECK(word == SaveWord::Waits);
	CHECK(blind.disk.writes == 0);
	CHECK(blind.disk.text == saved_text());
	CHECK(blind.file.config().placed.size() == 2);
}

OVERLAY_TEST(TheFirstWriteAfterAHeldStartKeepsThePairingAndTheTargets)
{
	Blind blind;

	blind.free();

	SaveWord word = blind.file.change([](Config &config) { config.placed = {"live", "health"}; });
	Config stored = blind.disk.stored();

	CHECK(word == SaveWord::Saved);
	CHECK(stored.token == "sealed-token");
	CHECK(stored.room_flags.multistream);
	CHECK((ids_of(stored) == std::vector<std::string>{"t1", "t2"}));
	CHECK((stored.placed == std::vector<std::string>{"live", "health", "vertical"}));
	CHECK(blind.disk.text.find("\"later\"") != std::string::npos);
	CHECK(blind.file.config().token == "sealed-token");
}

OVERLAY_TEST(AHeldConfigReadBeforeTheFirstWriteIsTakenWhole)
{
	Blind blind;

	CHECK(!blind.file.read_again());

	blind.free();

	CHECK(blind.file.read_again());
	CHECK(blind.file.config().token == "sealed-token");
	CHECK(!blind.file.config().cues);
	CHECK(blind.disk.writes == 0);
	CHECK(!blind.file.read_again());
}

OVERLAY_TEST(WhatChangedInAHeldRunWinsOverTheConfig)
{
	Blind blind;

	blind.file.change([](Config &config) { config.cues = false; });
	blind.file.change([](Config &config) { config.cues = true; });
	blind.free();
	blind.file.change([](Config &config) { config.mic.channel = 4; });

	Config stored = blind.disk.stored();

	CHECK(stored.cues);
	CHECK(stored.mic.channel == 4);
	CHECK(stored.token == "sealed-token");
	CHECK(stored.room_flags.multistream);
	CHECK(stored.room_links.youtube);
}

OVERLAY_TEST(AnUnpairingInAHeldRunLeavesNothingOfTheOldPairing)
{
	Blind blind;

	blind.file.change([](Config &config) { config.token = "sealed-new"; });
	blind.file.change([](Config &config) { overlay::forget_pairing(config); });
	blind.free();
	blind.file.change([](Config &config) { config.mic.channel = 4; });

	Config stored = blind.disk.stored();

	CHECK(stored.token.empty());
	CHECK(!stored.room_flags.multistream);
	CHECK(!stored.room_links.youtube);
	CHECK((ids_of(stored) == std::vector<std::string>{"t1", "t2"}));
}

OVERLAY_TEST(ANewPairingInAHeldRunTakesNoFlagsOfTheOldOne)
{
	Blind blind;

	blind.file.change([](Config &config) { config.token = "sealed-new"; });
	// комната новой привязки закрыта: её флаги равны умолчанию
	blind.file.change([](Config &config) { config.room_flags = overlay::RoomFlags(); });
	blind.free();
	blind.file.change([](Config &config) { config.mic.channel = 4; });

	Config stored = blind.disk.stored();

	CHECK(stored.token == "sealed-new");
	CHECK(!stored.room_flags.multistream);
	CHECK(!stored.room_links.youtube);
}

OVERLAY_TEST(ATargetAddedInAHeldRunKeepsItsIdAndThePreviousOneMoves)
{
	Blind blind;

	blind.file.change([](Config &config) { config.targets = {target_of("t1", "New channel", "cccc")}; });
	blind.free();
	blind.file.read_again();

	const Config &config = blind.file.config();

	CHECK((ids_of(config) == std::vector<std::string>{"t3", "t2", "t1"}));
	CHECK(name_of(config, "t1") == "New channel");
	CHECK(name_of(config, "t2") == "Second channel");
	CHECK(name_of(config, "t3") == "Main channel");
}

OVERLAY_TEST(ATargetTypedAgainInAHeldRunStaysOne)
{
	Blind blind;

	blind.file.change([](Config &config) { config.targets = {target_of("t1", "Typed again", "bbbb")}; });
	blind.free();
	blind.file.read_again();

	const Config &config = blind.file.config();

	CHECK(config.targets.size() == 2);
	CHECK(name_of(config, "t1") == "Typed again");
	CHECK(name_of(config, "t3") == "Main channel");
}

OVERLAY_TEST(TwinsOfATargetTypedAgainBecomeOne)
{
	overlay::RunConfig run;
	Config file;

	file.targets = {target_of("t1", "Main channel", "aaaa"), target_of("t2", "Main channel twice", "aaaa")};
	run.config.targets = {target_of("t1", "Typed again", "aaaa")};
	run.changed = {"targets"};

	CHECK((ids_of(overlay::with_run(file, run)) == std::vector<std::string>{"t1"}));
}

OVERLAY_TEST(TargetsWithoutAKeyHintAreNeverTakenForOne)
{
	overlay::RunConfig run;
	Config file;

	file.targets = {target_of("t1", "Short key", "")};
	run.config.targets = {target_of("t2", "Another short key", "")};
	run.changed = {"targets"};

	CHECK(overlay::with_run(file, run).targets.size() == 2);
}

OVERLAY_TEST(ATargetOfAHeldRunFindsNoRoomInAFullConfig)
{
	overlay::RunConfig run;

	run.config.targets = {target_of("t1", "Ninth", "cccc")};
	run.changed = {"targets"};

	Config joined = overlay::with_run(full_config(), run);

	CHECK(joined.targets.size() == 8);
	CHECK(joined.targets.front().name == "Channel 1");
	CHECK(joined.targets.back().name == "Channel 8");
}

OVERLAY_TEST(ATargetTypedAgainKeepsItsPlaceInAFullConfig)
{
	overlay::RunConfig run;

	run.config.targets = {target_of("t1", "Ninth", "cccc"), target_of("t2", "Typed again", "a003")};
	run.changed = {"targets"};

	Config joined = overlay::with_run(full_config(), run);

	CHECK(joined.targets.size() == 8);
	CHECK(joined.targets.at(2).name == "Typed again");
	CHECK(joined.targets.back().name == "Channel 8");
}

OVERLAY_TEST(ATargetWithoutRoomIsNamedByItsPlatformAlone)
{
	Blind blind;

	blind.disk.text = overlay::config_text("", full_config());
	blind.file.change([](Config &config) {
		StoredTarget ninth = target_of("t1", "Ninth", "cccc");

		ninth.platform = overlay::stream::Platform::Custom;
		ninth.url = "rtmps://ingest.example.com/app";
		config.targets = {ninth};
	});
	blind.free();
	blind.file.change([](Config &config) { config.cues = true; });

	CHECK((blind.file.left_out() == std::vector<std::string>{"t1 (custom)"}));
}

OVERLAY_TEST(AConfigWithRoomLeavesNoTargetOut)
{
	Blind blind;

	blind.file.change([](Config &config) { config.targets = {target_of("t1", "New channel", "cccc")}; });
	blind.free();
	blind.file.read_again();

	CHECK(blind.file.config().targets.size() == 3);
	CHECK(blind.file.left_out().empty());
}

OVERLAY_TEST(TheConfigKnowsBetterWhatStoodInObsBeforeUs)
{
	overlay::RunConfig run;
	overlay::look::OwnTransition real;
	overlay::look::OwnTransition ours;
	Config file;

	real.previous_name = "Fade";
	file.look_own.collections["Main"].transition = real;
	run.config.look_own.collections["Main"].transition = ours;
	run.config.look_own.collections["Main"].camera_source = "cam-1";
	run.config.look_own.collections["Second"].camera_source = "cam-2";
	run.changed = {"lookOwn"};

	overlay::look::Own own = overlay::with_run(file, run).look_own;

	CHECK(own.collections["Main"].transition->previous_name == "Fade");
	CHECK(own.collections["Main"].camera_source == "cam-1");
	CHECK(own.collections["Second"].camera_source == "cam-2");
}

OVERLAY_TEST(TheCameraInTheConfigWinsOverTheOneOfAHeldRun)
{
	overlay::RunConfig run;
	Config file;

	file.look_own.collections["Main"].camera_source = "cam-before";
	run.config.look_own.collections["Main"].camera_source = "cam-now";
	run.changed = {"lookOwn"};

	CHECK(overlay::with_run(file, run).look_own.collections["Main"].camera_source == "cam-before");
}

OVERLAY_TEST(ADockPlacedInAHeldRunIsNotPlacedAgainAtTheNextStart)
{
	Blind blind;

	blind.file.change([](Config &config) { config.placed = {"live", "health", "goals"}; });
	blind.free();
	blind.file.change([](Config &config) { config.cues = true; });

	overlay::dock::PlacementInput next;

	next.docks = {{"vertical", "", true}, {"goals", "", true}};
	next.placed = blind.disk.stored().placed;
	next.restored = [](const std::string &) {
		return false;
	};

	CHECK(overlay::dock::plan_placement(next).show.empty());
	CHECK((next.placed == std::vector<std::string>{"live", "health", "vertical", "goals"}));
}

OVERLAY_TEST(ASaveOfAConfigHeldLaterKeepsItsForeignFields)
{
	Disk disk;
	ConfigFile file;

	disk.text = saved_text();
	file.load(disk.door());
	disk.held = HELD_FOR_GOOD;

	CHECK(file.change([](Config &config) { config.cues = true; }) == SaveWord::Saved);
	CHECK(disk.stored().cues);
	CHECK(disk.stored().token == "sealed-token");
	CHECK(disk.text.find("\"later\"") != std::string::npos);
}

OVERLAY_TEST(AChangeThatDidNotReachTheDiskGoesWithTheNextOne)
{
	Disk disk;
	ConfigFile file;

	disk.text = saved_text();
	file.load(disk.door());
	disk.full = true;

	CHECK(file.change([](Config &config) { config.cues = true; }) == SaveWord::Failed);

	disk.full = false;
	file.change([](Config &config) { config.mic.channel = 2; });

	CHECK(disk.stored().cues);
	CHECK(disk.stored().mic.channel == 2);
}

OVERLAY_TEST(ABrokenConfigIsReadAndSaysSo)
{
	Disk disk;
	ConfigFile file;

	disk.text = "{ not json";

	CHECK(file.load(disk.door()) == FileState::Read);
	CHECK(!file.problem().empty());
	CHECK(disk.reads == 1);
}
