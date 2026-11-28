/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "setup.hpp"

#include <nlohmann/json.hpp>

#include "testing.hpp"

namespace {

using nlohmann::json;

const char *const BACKGROUND = "https://app.overlay.uz/widgets/background/?key=abc";
const char *const OVERLAY = "https://app.overlay.uz/scene/?key=abc";

overlay::AppOrigin production()
{
	return overlay::app_origin("wss://app.overlay.uz/ws");
}

std::string ask_of(const std::string &scene, const std::string &background, const std::string &overlay_url)
{
	json data = {
		{"sceneName", scene},
		{"backgroundUrl", background},
		{"overlayUrl", overlay_url},
	};

	return data.dump();
}

overlay::setup::Found found_of(const std::string &kind, const std::string &url)
{
	overlay::setup::Found found;

	found.exists = true;
	found.kind = kind;
	found.url = url;

	return found;
}

} // namespace

OVERLAY_TEST(SetupTakesOurTwoPagesForANamedScene)
{
	overlay::setup::Parsed parsed = overlay::setup::parse(ask_of("Game", BACKGROUND, OVERLAY), production());

	CHECK(parsed.refusal.empty());
	CHECK(parsed.ask.scene == "Game");
	CHECK(parsed.ask.background == BACKGROUND);
	CHECK(parsed.ask.overlay == OVERLAY);
}

OVERLAY_TEST(SetupRefusesAPageOffOurHost)
{
	std::string foreign = "https://evil.example/widgets/background/?key=abc";
	std::string plain = "http://app.overlay.uz/scene/?key=abc";
	std::string login = "https://app.overlay.uz@evil.example/scene/";

	CHECK(!overlay::setup::parse(ask_of("Game", foreign, OVERLAY), production()).refusal.empty());
	CHECK(!overlay::setup::parse(ask_of("Game", BACKGROUND, plain), production()).refusal.empty());
	CHECK(!overlay::setup::parse(ask_of("Game", BACKGROUND, login), production()).refusal.empty());
}

OVERLAY_TEST(SetupRefusesAnotherPageOfOurHost)
{
	std::string dock = "https://app.overlay.uz/dock/?key=abc";
	std::string swapped = "https://app.overlay.uz/scene/?key=abc";
	std::string deeper = "https://app.overlay.uz/scene/x/?key=abc";

	CHECK(!overlay::setup::parse(ask_of("Game", dock, OVERLAY), production()).refusal.empty());
	CHECK(!overlay::setup::parse(ask_of("Game", swapped, OVERLAY), production()).refusal.empty());
	CHECK(!overlay::setup::parse(ask_of("Game", BACKGROUND, deeper), production()).refusal.empty());
}

OVERLAY_TEST(SetupRefusesAnEmptyOrLongSceneAndLongUrls)
{
	std::string long_url = std::string(OVERLAY) + std::string(2048, 'k');

	CHECK(!overlay::setup::parse(ask_of("", BACKGROUND, OVERLAY), production()).refusal.empty());
	CHECK(!overlay::setup::parse(ask_of(std::string(257, 's'), BACKGROUND, OVERLAY), production()).refusal.empty());
	CHECK(!overlay::setup::parse(ask_of("Game", BACKGROUND, long_url), production()).refusal.empty());
	CHECK(!overlay::setup::parse("[]", production()).refusal.empty());
}

OVERLAY_TEST(SetupCreatesOnlyAMissingSource)
{
	overlay::setup::Found missing;

	CHECK(overlay::setup::step_for(missing, production()) == overlay::setup::Step::Create);
}

OVERLAY_TEST(SetupUpdatesOurBrowserSourceInsteadOfASecondOne)
{
	overlay::setup::Found ours = found_of("browser_source", "https://app.overlay.uz/scene/?key=old");

	CHECK(overlay::setup::step_for(ours, production()) == overlay::setup::Step::Update);
}

OVERLAY_TEST(SetupRefusesAForeignSourceUnderOurName)
{
	overlay::setup::Found camera = found_of("dshow_input", "");
	overlay::setup::Found browser = found_of("browser_source", "https://example.com/");
	overlay::setup::Found local = found_of("browser_source", "");

	CHECK(overlay::setup::step_for(camera, production()) == overlay::setup::Step::Refuse);
	CHECK(overlay::setup::step_for(browser, production()) == overlay::setup::Step::Refuse);
	CHECK(overlay::setup::step_for(local, production()) == overlay::setup::Step::Refuse);
}

OVERLAY_TEST(SetupPutsTheBackgroundBelowAndTheOverlayAboveWithItsSound)
{
	overlay::setup::Ask ask;

	ask.background = BACKGROUND;
	ask.overlay = OVERLAY;

	std::vector<overlay::setup::Source> sources = overlay::setup::sources_of(ask);

	CHECK(sources.size() == 2);
	CHECK(sources[0].name == overlay::setup::BACKGROUND_NAME && sources[0].bottom && !sources[0].audio);
	CHECK(sources[1].name == overlay::setup::OVERLAY_NAME && !sources[1].bottom && sources[1].audio);
}

OVERLAY_TEST(SetupSettingsHoldOnlyTheUrlSizeAndFlags)
{
	overlay::setup::Source source;

	source.url = OVERLAY;
	source.audio = true;

	json settings = json::parse(overlay::setup::browser_settings(source));

	CHECK(settings["url"] == OVERLAY);
	CHECK(settings["width"] == 1920 && settings["height"] == 1080);
	CHECK(settings["reroute_audio"] == true && settings["shutdown"] == false);
	CHECK(settings.find("css") == settings.end());
	CHECK(settings.size() == 9);
}

OVERLAY_TEST(SetupAnswerNamesWhatHappenedToEachSource)
{
	std::string data = overlay::setup::answer_data({overlay::setup::Step::Create, overlay::setup::Step::Update});

	CHECK(json::parse(data) == json({{"background", "created"}, {"overlay", "updated"}}));
}
