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

OVERLAY_TEST(SavedConfigKeepsTheTargetsSecretAndPrints)
{
	overlay::Config config;

	config.targets_secret = "c2VhbGVk";
	config.target_prints = {std::string(64, 'a'), std::string(64, 'b')};

	overlay::ConfigRead read = overlay::parse_config(overlay::config_text("", config));

	CHECK(read.config.targets_secret == "c2VhbGVk");
	CHECK(read.config.target_prints == config.target_prints);
}

OVERLAY_TEST(OlderConfigHasNoTargetsSecretAndNoPrints)
{
	overlay::ConfigRead read = overlay::parse_config("{\"token\":\"x\",\"targetPrints\":[1,\"p\"]}");

	CHECK(read.config.targets_secret.empty());
	CHECK(read.config.target_prints == std::vector<std::string>({"p"}));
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
