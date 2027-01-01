/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "config.hpp"

#include "testing.hpp"

OVERLAY_TEST(DefaultConfigPointsAtProduction)
{
	overlay::ConfigRead read = overlay::parse_config(overlay::default_config_text());

	CHECK(read.problem.empty());
	CHECK(read.config.server == "wss://app.overlay.uz/ws");
	CHECK(read.config.mic.uuid.empty());
	CHECK(read.config.mic.channel == 3);
	CHECK(read.config.token.empty());
}

OVERLAY_TEST(ConfigTakesEveryField)
{
	overlay::ConfigRead read =
		overlay::parse_config("{\"server\":\"ws://127.0.0.1:5191/ws\",\"mic\":{\"uuid\":\"m-1\",\"channel\":4},"
				      "\"token\":\"c2VhbGVk\",\"extra\":1}");

	CHECK(read.problem.empty());
	CHECK(read.config.server == "ws://127.0.0.1:5191/ws");
	CHECK(read.config.mic.uuid == "m-1");
	CHECK(read.config.mic.channel == 4);
	CHECK(read.config.token == "c2VhbGVk");
}

OVERLAY_TEST(AFileOfAnOldBuildReadsWithItsOwnFieldsLeftAlone)
{
	std::string older = "{\"server\":\"wss://app.overlay.uz/ws\",\"mic\":\"Микрофон\","
			    "\"dock\":\"https://app.overlay.uz/dock/?key=k\",\"token\":\"c2VhbGVk\"}";
	overlay::ConfigRead read = overlay::parse_config(older);
	std::string text = overlay::config_text(older, read.config);

	CHECK(read.config.server == overlay::DEFAULT_SERVER);
	CHECK(read.config.mic.uuid.empty());
	CHECK(read.config.mic.channel == 3);
	CHECK(read.config.token == "c2VhbGVk");
	CHECK(read.problem == "mic is not {uuid, channel}, the general input is used");
	CHECK(overlay::parse_config(text).problem.empty());
	CHECK(overlay::parse_config(text).config.token == "c2VhbGVk");
}

OVERLAY_TEST(ChannelOutOfRangeIsTheGeneralInput)
{
	CHECK(overlay::parse_config("{\"mic\":{\"channel\":9}}").config.mic.channel == 3);
	CHECK(overlay::parse_config("{\"mic\":{\"channel\":0}}").config.mic.channel == 3);
	CHECK(overlay::parse_config("{\"mic\":{\"channel\":\"1\"}}").config.mic.channel == 3);
	CHECK(overlay::parse_config("{\"mic\":{\"channel\":6}}").config.mic.channel == 6);
}

OVERLAY_TEST(SavedConfigReadsBackAndKeepsForeignFields)
{
	overlay::Config config;

	config.server = "ws://127.0.0.1:5191/ws";
	config.mic.uuid = "m-1";
	config.token = "c2VhbGVk";

	std::string text = overlay::config_text("{\"extra\":1,\"token\":\"old\"}", config);
	overlay::ConfigRead read = overlay::parse_config(text);

	CHECK(read.problem.empty());
	CHECK(read.config.server == config.server);
	CHECK(read.config.mic.uuid == "m-1");
	CHECK(read.config.token == "c2VhbGVk");
	CHECK(text.find("\"extra\": 1") != std::string::npos);
	CHECK(text.find("old") == std::string::npos);
}

OVERLAY_TEST(SavingOverABrokenFileStartsClean)
{
	overlay::Config config;

	config.token = "c2VhbGVk";

	CHECK(overlay::parse_config(overlay::config_text("{broken", config)).config.token == "c2VhbGVk");
}

OVERLAY_TEST(ConfigWithAnotherSchemeKeepsTheDefaultServer)
{
	overlay::ConfigRead read = overlay::parse_config("{\"server\":\"http://overlay.uz\"}");

	CHECK(!read.problem.empty());
	CHECK(read.config.server == overlay::DEFAULT_SERVER);
}

OVERLAY_TEST(ConfigWithAPlainServerOffTheLoopbackKeepsTheDefaultServer)
{
	overlay::ConfigRead read = overlay::parse_config("{\"server\":\"ws://192.168.1.5:5191/ws\"}");

	CHECK(read.problem == "server is not wss:// or ws://127.0.0.1, the default is used");
	CHECK(read.config.server == overlay::DEFAULT_SERVER);
}

OVERLAY_TEST(PlainServerIsTakenOnlyOnTheLoopback)
{
	CHECK(overlay::is_allowed_server("ws://127.0.0.1:5191/ws", false));
	CHECK(!overlay::is_allowed_server("ws://192.168.1.5:5191/ws", false));
	CHECK(!overlay::is_allowed_server("ws://127.0.0.1.evil.example/ws", false));
	CHECK(!overlay::is_allowed_server("ws://127.0.0.1@evil.example/ws", false));
	CHECK(!overlay::is_allowed_server("ws://localhost:5191/ws", false));
}

OVERLAY_TEST(SecureServerIsTakenOnAnyHost)
{
	CHECK(overlay::is_allowed_server("wss://app.overlay.uz/ws", false));
	CHECK(overlay::is_allowed_server("wss://staging.example/ws", false));
}

OVERLAY_TEST(DevelopmentBuildTakesAPlainServerOnAnyHost)
{
	CHECK(overlay::is_allowed_server("ws://192.168.1.5:5191/ws", true));
	CHECK(!overlay::is_allowed_server("http://192.168.1.5:5191/ws", true));
}

OVERLAY_TEST(BrokenConfigKeepsTheDefaults)
{
	overlay::ConfigRead read = overlay::parse_config("{\"server\":");

	CHECK(!read.problem.empty());
	CHECK(read.config.server == overlay::DEFAULT_SERVER);
}

OVERLAY_TEST(WhereShowsOnlySchemeHostAndPort)
{
	CHECK(overlay::where("ws://127.0.0.1:5191/plugin?token=abc") == "ws://127.0.0.1:5191");
	CHECK(overlay::where("wss://user:pass@overlay.uz/plugin") == "wss://overlay.uz");
	CHECK(overlay::where("wss://overlay.uz") == "wss://overlay.uz");
	CHECK(overlay::where("overlay.uz") == "?");
}

OVERLAY_TEST(SavedConfigKeepsDocksPlacedAndCues)
{
	overlay::Config config;

	config.docks = {{"mic", "Микрофон", true}};
	config.placed = {"live", "mic"};
	config.cues = false;

	overlay::ConfigRead read = overlay::parse_config(overlay::config_text("", config));

	CHECK(read.config.docks.size() == 1);
	CHECK(read.config.docks[0].title == "Микрофон");
	CHECK(read.config.docks[0].show);
	CHECK(read.config.placed.size() == 2);
	CHECK(!read.config.cues);
}

OVERLAY_TEST(SavedConfigKeepsThePreviewZones)
{
	overlay::Config config;

	config.preview_zones = overlay::zones::Pick::Reels;

	overlay::ConfigRead read = overlay::parse_config(overlay::config_text("", config));
	overlay::ConfigRead strange = overlay::parse_config(R"({"previewZones":"vk"})");
	overlay::ConfigRead older = overlay::parse_config("{}");

	CHECK(read.config.preview_zones == overlay::zones::Pick::Reels);
	CHECK(strange.config.preview_zones == overlay::zones::Pick::Off);
	CHECK(older.config.preview_zones == overlay::zones::Pick::Off);
}

OVERLAY_TEST(SavedConfigKeepsTheTargets)
{
	overlay::Config config;
	overlay::local::StoredTarget target;

	target.id = "t1";
	target.name = "YouTube";
	target.canvas = overlay::stream::Canvas::Vertical;
	target.sealed_key = "c2VhbGVk";
	target.hint = "k3F9";
	config.targets = {target};

	overlay::ConfigRead read = overlay::parse_config(overlay::config_text("", config));

	CHECK(read.config.targets.size() == 1);
	CHECK(read.config.targets[0].canvas == overlay::stream::Canvas::Vertical);
	CHECK(read.config.targets[0].sealed_key == "c2VhbGVk");
}

OVERLAY_TEST(SavedConfigDropsTheOldPrintStore)
{
	overlay::Config config;

	std::string text = overlay::config_text(R"({"targetsSecret":"x","targetPrints":["p"],"extra":1})", config);

	CHECK(text.find("targetsSecret") == std::string::npos);
	CHECK(text.find("targetPrints") == std::string::npos);
	CHECK(text.find("extra") != std::string::npos);
}

OVERLAY_TEST(SavedConfigDropsTheServersOldVerticalWord)
{
	std::string old_text = R"({"verticalOn":false,"roomFlags":{"multistream":true,"vertical":true}})";

	overlay::ConfigRead read = overlay::parse_config(old_text);
	std::string text = overlay::config_text(old_text, read.config);

	CHECK(read.problem.empty());
	CHECK(read.config.room_flags.vertical);
	CHECK(text.find("verticalOn") == std::string::npos);
}

OVERLAY_TEST(OlderConfigHasCuesOnAndNoDocks)
{
	overlay::ConfigRead read = overlay::parse_config("{\"token\":\"x\"}");

	CHECK(read.config.cues);
	CHECK(read.config.docks.empty());
	CHECK(read.config.placed.empty());
}

OVERLAY_TEST(RememberedDockWithBadIdIsSkipped)
{
	overlay::ConfigRead read = overlay::parse_config(
		"{\"docks\":[{\"id\":\"../x\"},{\"id\":\"mic\"}],\"placed\":[\"Live\",\"live\",3]}");

	CHECK(read.config.docks.size() == 1);
	CHECK(read.config.placed.size() == 1);
}

OVERLAY_TEST(SavedConfigKeepsTheRoomFlags)
{
	overlay::Config config;

	config.room_flags.multistream = true;

	overlay::ConfigRead read = overlay::parse_config(overlay::config_text("", config));

	CHECK(read.config.room_flags.multistream);
	CHECK(!read.config.room_flags.vertical);
}

OVERLAY_TEST(SavedConfigKeepsWhatTheLookOwns)
{
	overlay::Config config;
	overlay::look::OwnTransition held;

	held.previous_uuid = "fade-1";
	config.room_flags.look_obs = true;
	config.look_own.collections["Main"].transition = held;
	config.look_own.collections["Main"].camera_source = "cam-1";

	overlay::ConfigRead read = overlay::parse_config(overlay::config_text("", config));
	overlay::look::CollectionOwn main = overlay::look::own_in(read.config.look_own, "Main");

	CHECK(read.config.room_flags.look_obs);
	CHECK(main.transition.has_value());
	CHECK(main.transition->previous_uuid == "fade-1");
	CHECK(main.camera_source == "cam-1");
}

OVERLAY_TEST(UnpairingKeepsTheRecordOfWhatTheLookOwns)
{
	overlay::Config config;

	config.room_flags.look_obs = true;
	config.look_own.collections["Main"].camera_source = "cam-1";

	overlay::forget_pairing(config);

	CHECK(!config.room_flags.look_obs);
	CHECK(overlay::look::own_in(config.look_own, "Main").camera_source == "cam-1");
}

OVERLAY_TEST(SavedConfigKeepsTheBackgroundRestFlagUntilUnpairing)
{
	overlay::Config config;

	config.room_flags.background_rest = true;

	overlay::ConfigRead read = overlay::parse_config(overlay::config_text("", config));

	CHECK(read.config.room_flags.background_rest);

	overlay::forget_pairing(config);

	CHECK(!config.room_flags.background_rest);
}

OVERLAY_TEST(SavedConfigKeepsTheObsClipsFlagUntilUnpairing)
{
	overlay::Config config;

	config.room_flags.obs_clips = true;

	overlay::ConfigRead read = overlay::parse_config(overlay::config_text("", config));

	CHECK(read.config.room_flags.obs_clips);

	overlay::forget_pairing(config);

	CHECK(!config.room_flags.obs_clips);
}

OVERLAY_TEST(OlderConfigHasTheRoomFlagsClosed)
{
	overlay::ConfigRead read = overlay::parse_config("{\"token\":\"x\"}");

	CHECK(!read.config.room_flags.multistream);
	CHECK(!read.config.room_flags.vertical);
}

OVERLAY_TEST(UnpairingClosesTheRoomFlagsAndKeepsTheTargets)
{
	overlay::Config config;
	overlay::local::StoredTarget target;

	config.token = "c2VhbGVk";
	config.room_flags.multistream = true;
	config.room_flags.vertical = true;
	target.id = "t1";
	config.targets = {target};

	overlay::forget_pairing(config);

	CHECK(config.token.empty());
	CHECK(!config.room_flags.multistream);
	CHECK(!config.room_flags.vertical);
	CHECK(config.targets.size() == 1);
}

OVERLAY_TEST(SavedConfigKeepsTheRoomLinks)
{
	overlay::Config config;

	config.room_links.youtube = true;

	overlay::ConfigRead read = overlay::parse_config(overlay::config_text("", config));

	CHECK(read.config.room_links.youtube);
	CHECK(!read.config.room_links.twitch);
}

OVERLAY_TEST(UnpairingForgetsTheRoomLinks)
{
	overlay::Config config;

	config.room_links.twitch = true;

	overlay::forget_pairing(config);

	CHECK(!config.room_links.twitch);
}
