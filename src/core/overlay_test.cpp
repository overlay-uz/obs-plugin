/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "overlay.hpp"

#include <algorithm>

#include <nlohmann/json.hpp>

#include "frame.hpp"
#include "testing.hpp"

namespace {

using nlohmann::json;

/* Spy — запоминает, что плагин сделал по своим запросам. */
struct Spy {
	std::string dock;
	overlay::MicTarget mic;
	int mic_calls = 0;
	int notice_calls = 0;
	bool notice_null = false;
	overlay::Update notice;
	std::string shot;
	overlay::setup::Ask setup;
	int setup_calls = 0;
	long long view_rev = -1;
	int vertical_calls = 0;
	overlay::RoomFlags room;
	int room_calls = 0;
	overlay::RoomLinks links;
	int links_calls = 0;

	overlay::OwnHandlers handlers()
	{
		overlay::OwnHandlers given;

		given.dock = [this](const std::string &url) {
			dock = url;
		};
		given.mic = [this](const overlay::MicTarget &target) {
			mic = target;
			mic_calls++;
		};
		given.notice = [this](const overlay::Update *update) {
			notice_calls++;
			notice_null = update == nullptr;

			if (update != nullptr) {
				notice = *update;
			}
		};
		given.native.view = [this](const overlay::dock::View &view) {
			view_rev = view.rev;
		};
		given.camera_shot = [this](const std::string &uuid) {
			shot = uuid;

			overlay::Answer answer;

			answer.ready = true;
			answer.code = overlay::SUCCESS_CODE;

			return answer;
		};

		given.setup_scene = [this](const overlay::setup::Ask &ask) {
			setup = ask;
			setup_calls++;

			overlay::Answer answer;

			answer.ready = true;
			answer.code = overlay::SUCCESS_CODE;

			return answer;
		};

		given.room_flags = [this](const overlay::RoomFlags &flags) {
			room = flags;
			room_calls++;
		};
		given.room_links = [this](const overlay::RoomLinks &said) {
			links = said;
			links_calls++;
		};
		given.verticals.setup = [this](const overlay::vertical::Setup &) {
			vertical_calls++;

			overlay::Answer answer;

			answer.ready = true;
			answer.code = overlay::SUCCESS_CODE;

			return answer;
		};
		return given;
	}
};

overlay::AppOrigin production()
{
	return overlay::app_origin("wss://app.overlay.uz/ws");
}

overlay::Answer run(const char *type, const json &data, Spy &spy)
{
	overlay::OwnRequest request;

	request.type = type;
	request.data = data.dump();

	return overlay::handle_own(request, production(), spy.handlers());
}

} // namespace

OVERLAY_TEST(OwnRequestsAreTheTwentyOfTheWire)
{
	CHECK(overlay::is_own("OverlayDockView"));
	CHECK(overlay::is_own("OverlayDock"));
	CHECK(overlay::is_own("OverlayMic"));
	CHECK(overlay::is_own("OverlayNotice"));
	CHECK(overlay::is_own("OverlayCameraShot"));
	CHECK(!overlay::is_own("OverlaySetup"));
	CHECK(overlay::is_own("OverlaySetupScene"));
	CHECK(!overlay::is_own("GetVersion"));
	CHECK(overlay::is_own("OverlayVerticalSetup"));
	CHECK(!overlay::is_own("OverlayMultistreamConfirm"));
	CHECK(!overlay::is_own("OverlayMultistreamStart"));
	CHECK(!overlay::is_own("OverlayMultistreamStop"));
	CHECK(!overlay::is_own("OverlayMultistreamForget"));
	CHECK(!overlay::is_own("OverlayVerticalDualFormat"));
	CHECK(overlay::is_own("OverlayRoomFlags"));
	CHECK(overlay::is_own("OverlayRoomLinks"));
	CHECK(overlay::is_own("OverlayLook"));
	CHECK(overlay::is_own("OverlayClipCut"));
	CHECK(overlay::own_requests().size() == 20);
}

OVERLAY_TEST(DockViewGoesToTheNativeDock)
{
	Spy spy;
	json view = {
		{"life", 1}, {"rev", 3}, {"at", 1000}, {"lang", "en"}, {"docks", json::array()},
	};

	CHECK(run("OverlayDockView", view, spy).code == overlay::SUCCESS_CODE);
	CHECK(spy.view_rev == 3);
}

OVERLAY_TEST(DockUrlOnOurHostIsTaken)
{
	Spy spy;
	overlay::Answer answer = run("OverlayDock", {{"url", "https://app.overlay.uz/dock?key=k"}}, spy);

	CHECK(answer.code == overlay::SUCCESS_CODE);
	CHECK(spy.dock == "https://app.overlay.uz/dock?key=k");
}

OVERLAY_TEST(DockUrlOffOurHostIsRefused)
{
	Spy spy;

	CHECK(run("OverlayDock", {{"url", "https://evil.example/"}}, spy).code == overlay::LIMIT_CODE);
	CHECK(run("OverlayDock", {{"url", "http://app.overlay.uz/"}}, spy).code == overlay::LIMIT_CODE);
	CHECK(run("OverlayDock", json::object(), spy).code == overlay::LIMIT_CODE);
	CHECK(run("OverlayDock", {{"url", 7}}, spy).code == overlay::LIMIT_CODE);
	CHECK(spy.dock.empty());
}

OVERLAY_TEST(MicTakesAUuid)
{
	Spy spy;

	CHECK(run("OverlayMic", {{"uuid", "mic-1"}}, spy).code == overlay::SUCCESS_CODE);
	CHECK(spy.mic.uuid == "mic-1");
}

OVERLAY_TEST(MicTakesAChannelWithinItsRange)
{
	Spy spy;

	CHECK(run("OverlayMic", {{"channel", 1}}, spy).code == overlay::SUCCESS_CODE);
	CHECK(spy.mic.channel == 1);
	CHECK(run("OverlayMic", {{"channel", 6}}, spy).code == overlay::SUCCESS_CODE);
	CHECK(spy.mic.channel == 6);
	CHECK(spy.mic.uuid.empty());
}

OVERLAY_TEST(MicOfNothingIsTheGeneralInput)
{
	Spy spy;

	CHECK(run("OverlayMic", json::object(), spy).code == overlay::SUCCESS_CODE);
	CHECK(spy.mic.uuid.empty());
	CHECK(spy.mic.channel == 3);
}

OVERLAY_TEST(MicOutsideItsLimitsIsRefused)
{
	Spy spy;

	CHECK(run("OverlayMic", {{"channel", 0}}, spy).code == overlay::LIMIT_CODE);
	CHECK(run("OverlayMic", {{"channel", 7}}, spy).code == overlay::LIMIT_CODE);
	CHECK(run("OverlayMic", {{"channel", "3"}}, spy).code == overlay::LIMIT_CODE);
	CHECK(run("OverlayMic", {{"uuid", 3}}, spy).code == overlay::LIMIT_CODE);
	CHECK(run("OverlayMic", {{"uuid", std::string(65, 'u')}}, spy).code == overlay::LIMIT_CODE);
	CHECK(spy.mic_calls == 0);
}

OVERLAY_TEST(MicOffIsTaken)
{
	Spy spy;

	CHECK(run("OverlayMic", {{"off", true}}, spy).code == overlay::SUCCESS_CODE);
	CHECK(spy.mic.off);
}

OVERLAY_TEST(MicWithATargetIsNotOff)
{
	Spy spy;

	CHECK(run("OverlayMic", {{"off", true}}, spy).code == overlay::SUCCESS_CODE);
	CHECK(run("OverlayMic", json::object(), spy).code == overlay::SUCCESS_CODE);
	CHECK(!spy.mic.off);
	CHECK(run("OverlayMic", {{"off", false}, {"channel", 2}}, spy).code == overlay::SUCCESS_CODE);
	CHECK(!spy.mic.off && spy.mic.channel == 2);
}

OVERLAY_TEST(MicOffBesideATargetIsOff)
{
	Spy spy;

	CHECK(run("OverlayMic", {{"off", true}, {"uuid", "mic-1"}}, spy).code == overlay::SUCCESS_CODE);
	CHECK(spy.mic.off);
}

OVERLAY_TEST(MicOffThatIsNotAFlagIsRefused)
{
	Spy spy;

	CHECK(run("OverlayMic", {{"off", "yes"}}, spy).code == overlay::LIMIT_CODE);
	CHECK(run("OverlayMic", {{"off", 1}}, spy).code == overlay::LIMIT_CODE);
	CHECK(spy.mic_calls == 0);
}

OVERLAY_TEST(NoticeTakesAnUpdate)
{
	Spy spy;
	json data = {{"update", {{"version", "0.3.0"}, {"url", "https://app.overlay.uz/dashboard/plugin"}}}};

	CHECK(run("OverlayNotice", data, spy).code == overlay::SUCCESS_CODE);
	CHECK(spy.notice.version == "0.3.0");
	CHECK(spy.notice.url == "https://app.overlay.uz/dashboard/plugin");
	CHECK(!spy.notice_null);
}

OVERLAY_TEST(NoticeOfNullClearsTheLine)
{
	Spy spy;

	CHECK(run("OverlayNotice", {{"update", nullptr}}, spy).code == overlay::SUCCESS_CODE);
	CHECK(spy.notice_null);
}

OVERLAY_TEST(NoticeWithAnUnsafeLinkOrAnEndlessVersionIsRefused)
{
	Spy spy;
	json foreign = {{"update", {{"version", "1"}, {"url", "https://example.com/"}}}};
	json http = {{"update", {{"version", "1"}, {"url", "http://app.overlay.uz/"}}}};
	json script = {{"update", {{"version", "1"}, {"url", "javascript:alert(1)"}}}};
	json endless = {{"update", {{"version", std::string(33, 'v')}, {"url", "https://app.overlay.uz/"}}}};
	json shapeless = {{"update", 1}};

	CHECK(run("OverlayNotice", foreign, spy).code == overlay::LIMIT_CODE);
	CHECK(run("OverlayNotice", http, spy).code == overlay::LIMIT_CODE);
	CHECK(run("OverlayNotice", script, spy).code == overlay::LIMIT_CODE);
	CHECK(run("OverlayNotice", endless, spy).code == overlay::LIMIT_CODE);
	CHECK(run("OverlayNotice", shapeless, spy).code == overlay::LIMIT_CODE);
	CHECK(spy.notice_calls == 0);
}

OVERLAY_TEST(CameraShotNeedsASourceUuid)
{
	Spy spy;

	CHECK(run("OverlayCameraShot", {{"sourceUuid", "cam-1"}}, spy).code == overlay::SUCCESS_CODE);
	CHECK(spy.shot == "cam-1");

	spy.shot.clear();

	CHECK(run("OverlayCameraShot", json::object(), spy).code == overlay::LIMIT_CODE);
	CHECK(run("OverlayCameraShot", {{"sourceUuid", std::string(65, 'u')}}, spy).code == overlay::LIMIT_CODE);
	CHECK(spy.shot.empty());
}

OVERLAY_TEST(FirstDockUrlOpensThePage)
{
	overlay::DockPage page;

	CHECK(page.take("https://app.overlay.uz/dock?key=a"));
	CHECK(page.url() == "https://app.overlay.uz/dock?key=a");
}

OVERLAY_TEST(SameDockUrlAfterARedialLeavesThePageAlone)
{
	overlay::DockPage page;

	page.take("https://app.overlay.uz/dock?key=a");

	CHECK(!page.take("https://app.overlay.uz/dock?key=a"));
	CHECK(page.url() == "https://app.overlay.uz/dock?key=a");
}

OVERLAY_TEST(NewDockKeyOpensTheNewAddress)
{
	overlay::DockPage page;

	page.take("https://app.overlay.uz/dock?key=a");

	CHECK(page.take("https://app.overlay.uz/dock?key=b"));
	CHECK(page.url() == "https://app.overlay.uz/dock?key=b");
}

OVERLAY_TEST(RevokedDeviceHasNoPageAndTheNextPairingOpensIt)
{
	overlay::DockPage page;

	page.take("https://app.overlay.uz/dock?key=a");
	page.revoke();

	CHECK(page.url().empty());
	CHECK(page.take("https://app.overlay.uz/dock?key=a"));
}

OVERLAY_TEST(HelloListsVersionsRequestsAndTheWhitelist)
{
	overlay::HelloFacts facts;

	facts.obs = "33.0.1";
	facts.plugin = "0.2.0";
	facts.websocket_api = 3;
	facts.qt = "6.8.3";
	facts.cef = "panel-3";
	facts.ready = true;
	facts.locale = "ru-RU";

	json hello = json::parse(overlay::hello_data(facts));

	CHECK(hello["obs"] == "33.0.1");
	CHECK(hello["plugin"] == "0.2.0");
	CHECK(hello["websocketApi"] == 3);
	CHECK(hello["qt"] == "6.8.3");
	CHECK(hello["cef"] == "panel-3");
	CHECK(hello["ready"] == true);
	CHECK(hello["requests"] == json(overlay::own_requests()));
	CHECK(hello["whitelist"] == overlay::WHITELIST_VERSION);
	CHECK(hello["locale"] == "ru-RU");
	CHECK(hello["dock"]["version"] == 2);
	CHECK(hello["dock"]["kinds"].size() == 10);
	CHECK(hello["dock"]["kinds"].back() == "meter");
	CHECK(hello["events"] ==
	      json::array({"OverlaySceneItemMoved", "OverlayMultistreamState", "OverlayVerticalState", "OverlayCovered",
			   "OverlayClipsState", "OverlayRoadOpened", "OverlayRoadData", "OverlayRoadClosed"}));
}

OVERLAY_TEST(HelloNamesTheMultistreamContract)
{
	json hello = json::parse(overlay::hello_data(overlay::HelloFacts()));

	CHECK(hello["multistream"] == json::parse(R"({"version":2,"local":true})"));
	CHECK(hello["whitelist"] == 12);
}

OVERLAY_TEST(HelloNamesTheLookPartsAndTheirRequest)
{
	json hello = json::parse(overlay::hello_data(overlay::HelloFacts()));
	json requests = hello["requests"];

	CHECK(hello["look"] == json::parse(R"({"version":1,"effects":["grade","vhs","night","scan"]})"));
	CHECK(std::find(requests.begin(), requests.end(), "OverlayLook") != requests.end());
}

OVERLAY_TEST(OverlayLookGoesToTheLookHandlers)
{
	Spy spy;
	overlay::OwnHandlers handlers = spy.handlers();
	overlay::OwnRequest request;
	int applied = 0;

	handlers.looks.open = [] {
		return true;
	};
	handlers.looks.apply = [&applied](const overlay::look::Ask &) {
		applied++;

		overlay::Answer answer;

		answer.ready = true;
		answer.code = overlay::SUCCESS_CODE;

		return answer;
	};
	request.type = "OverlayLook";
	request.data = R"({"transition":null,"camera":null})";

	overlay::Answer answer = overlay::handle_own(request, production(), handlers);

	CHECK(overlay::is_own("OverlayLook"));
	CHECK(answer.code == overlay::SUCCESS_CODE);
	CHECK(applied == 1);
	CHECK(spy.shot.empty());
}

OVERLAY_TEST(OverlayLookWithoutTheFlagIsRefused)
{
	Spy spy;

	overlay::Answer answer = run("OverlayLook", json::parse(R"({"transition":null,"camera":null})"), spy);

	CHECK(answer.code == overlay::LIMIT_CODE);
	CHECK(answer.comment == overlay::look::FLAG_OFF);
}

OVERLAY_TEST(HelloNamesTheVerticalContract)
{
	json hello = json::parse(overlay::hello_data(overlay::HelloFacts()));

	CHECK(hello["vertical"] == json::parse(R"({"version":1,"kinds":["canvas","dual-format"]})"));
}

OVERLAY_TEST(HelloListsTheThreeDockRequests)
{
	json hello = json::parse(overlay::hello_data(overlay::HelloFacts()));
	json requests = hello["requests"];

	CHECK(std::find(requests.begin(), requests.end(), "OverlayDockView") != requests.end());
	CHECK(std::find(requests.begin(), requests.end(), "OverlayDockAck") != requests.end());
	CHECK(std::find(requests.begin(), requests.end(), "OverlayDockCue") != requests.end());
}

OVERLAY_TEST(PairCodeFrameIsRead)
{
	overlay::PairFrame frame = overlay::parse_pair_frame(
		"{\"type\":\"OverlayPairCode\",\"data\":{\"code\":\"ABC-123\",\"expiresInMs\":600000}}");

	CHECK(frame.kind == overlay::PairKind::Code);
	CHECK(frame.code == "ABC-123");
}

OVERLAY_TEST(PairedFrameIsRead)
{
	overlay::PairFrame frame =
		overlay::parse_pair_frame("{\"type\":\"OverlayPaired\",\"data\":{\"token\":\"t-1\"}}");

	CHECK(frame.kind == overlay::PairKind::Paired);
	CHECK(frame.token == "t-1");
}

OVERLAY_TEST(ShowCodeFrameIsReadAndCarriesNoCode)
{
	overlay::PairFrame frame = overlay::parse_pair_frame("{\"type\":\"OverlayPairShowCode\",\"data\":{}}");

	CHECK(frame.kind == overlay::PairKind::ShowCode);
	CHECK(frame.code.empty());
}

OVERLAY_TEST(UnknownPairFrameIsIgnored)
{
	overlay::PairFrame frame = overlay::parse_pair_frame("{\"type\":\"OverlayPairSomethingNew\",\"data\":{}}");

	CHECK(frame.kind == overlay::PairKind::Other);
}

OVERLAY_TEST(PairCodeThatCouldBendTheAddressIsNotACode)
{
	const char *broken[] = {
		"{\"type\":\"OverlayPairCode\",\"data\":{\"code\":\"a&b=c\"}}",
		"{\"type\":\"OverlayPairCode\",\"data\":{\"code\":\"ABC/../x\"}}",
		"{\"type\":\"OverlayPairCode\",\"data\":{\"code\":\"\"}}",
		"{\"type\":\"OverlayPairCode\",\"data\":{\"code\":\"AAAAAAAAAAAAAAAAA\"}}",
		"{\"type\":\"OverlayPaired\",\"data\":{}}",
		"{\"type\":\"OverlayPairCode\"}",
		"not json",
	};

	for (const char *text : broken) {
		CHECK(overlay::parse_pair_frame(text).kind == overlay::PairKind::Other);
	}
}

OVERLAY_TEST(DeskClosingAfterTheCodeMeansItExpired)
{
	CHECK(overlay::pair_end(true, overlay::CLOSE_NORMAL) == overlay::PairEnd::Expired);
}

OVERLAY_TEST(AnyOtherEndAfterTheCodeIsADroppedLink)
{
	CHECK(overlay::pair_end(true, overlay::NO_CLOSE_CODE) == overlay::PairEnd::Dropped);
	CHECK(overlay::pair_end(true, 1006) == overlay::PairEnd::Dropped);
}

OVERLAY_TEST(ServerStoppingIsSaidWithOrWithoutACode)
{
	CHECK(overlay::pair_end(true, overlay::CLOSE_RESTARTING) == overlay::PairEnd::Stopping);
	CHECK(overlay::pair_end(false, overlay::CLOSE_RESTARTING) == overlay::PairEnd::Stopping);
}

OVERLAY_TEST(EndWithoutACodeIsAFailureToConnect)
{
	CHECK(overlay::pair_end(false, overlay::CLOSE_NORMAL) == overlay::PairEnd::Failed);
	CHECK(overlay::pair_end(false, overlay::NO_CLOSE_CODE) == overlay::PairEnd::Failed);
}

OVERLAY_TEST(ABusyDeskIsSaidApartFromAFailureToConnect)
{
	CHECK(overlay::pair_refused(503) == overlay::PairEnd::Busy);
	CHECK(overlay::pair_refused(429) == overlay::PairEnd::Busy);
	CHECK(overlay::pair_refused(500) == overlay::PairEnd::Failed);
	CHECK(overlay::pair_refused(404) == overlay::PairEnd::Failed);
}

OVERLAY_TEST(ShownCodeGetsItsDash)
{
	CHECK(overlay::shown_code("ABC123") == "ABC-123");
	CHECK(overlay::shown_code("ABC-123") == "ABC-123");
}

OVERLAY_TEST(PairSocketAddsItsMark)
{
	CHECK(overlay::pair_socket_url("wss://app.overlay.uz/ws") == "wss://app.overlay.uz/ws?pair=1");
	CHECK(overlay::pair_socket_url("ws://127.0.0.1:5191/ws?x=1") == "ws://127.0.0.1:5191/ws?x=1&pair=1");
}

OVERLAY_TEST(PairPageCarriesTheCodeInItsAnchor)
{
	CHECK(overlay::pair_page_url("wss://app.overlay.uz/ws", "ABC-123") ==
	      "https://app.overlay.uz/dashboard/connections/#pair=ABC-123");
	CHECK(overlay::pair_page_url("ws://127.0.0.1:5191/ws", "ABC-123") ==
	      "http://127.0.0.1:5191/dashboard/connections/#pair=ABC-123");
}

OVERLAY_TEST(DeepOwnRequestIsRefused)
{
	Spy spy;
	overlay::OwnRequest request;

	request.type = "OverlayMic";
	request.data = R"({"channel":2,"x":)" + std::string(30000, '[') + std::string(30000, ']') + "}";

	CHECK(overlay::handle_own(request, production(), spy.handlers()).code == overlay::LIMIT_CODE);
	CHECK(spy.mic_calls == 0);
}

OVERLAY_TEST(SetupSceneReachesItsHandlerWithOurPages)
{
	Spy spy;
	json data = {
		{"sceneName", "Game"},
		{"backgroundUrl", "https://app.overlay.uz/widgets/background/?key=k"},
		{"overlayUrl", "https://app.overlay.uz/scene/?key=k"},
	};

	CHECK(run("OverlaySetupScene", data, spy).code == overlay::SUCCESS_CODE);
	CHECK(spy.setup_calls == 1);
	CHECK(spy.setup.scene == "Game");
}

OVERLAY_TEST(SetupSceneWithAForeignPageNeverReachesItsHandler)
{
	Spy spy;
	json data = {
		{"sceneName", "Game"},
		{"backgroundUrl", "https://evil.example/widgets/background/"},
		{"overlayUrl", "https://app.overlay.uz/scene/"},
	};

	CHECK(run("OverlaySetupScene", data, spy).code == overlay::LIMIT_CODE);
	CHECK(spy.setup_calls == 0);
}

OVERLAY_TEST(VerticalSetupReachesItsHandlerWithOurPages)
{
	Spy spy;
	json data = {
		{"on", true},
		{"backgroundUrl", "https://app.overlay.uz/widgets/background/?out=vertical&key=k"},
		{"overlayUrl", "https://app.overlay.uz/scene/?out=vertical&key=k"},
	};

	CHECK(run("OverlayVerticalSetup", data, spy).code == overlay::SUCCESS_CODE);
	CHECK(spy.vertical_calls == 1);
}

OVERLAY_TEST(VerticalSetupWithAForeignPageNeverReachesItsHandler)
{
	Spy spy;
	json data = {
		{"on", true},
		{"backgroundUrl", "https://evil.example/widgets/background/?out=vertical"},
		{"overlayUrl", "https://app.overlay.uz/scene/?out=vertical"},
	};

	CHECK(run("OverlayVerticalSetup", data, spy).code == overlay::LIMIT_CODE);
	CHECK(spy.vertical_calls == 0);
}

OVERLAY_TEST(RoomFlagsReachTheirHandler)
{
	Spy spy;
	json data = {
		{"multistream", true},
		{"vertical", 1},
	};

	CHECK(run("OverlayRoomFlags", data, spy).code == overlay::SUCCESS_CODE);
	CHECK(spy.room_calls == 1);
	CHECK(spy.room.multistream);
	CHECK(!spy.room.vertical);
}

OVERLAY_TEST(RoomLinksReachTheirHandler)
{
	Spy spy;
	json data = {
		{"twitch", true},
		{"youtube", "yes"},
	};

	CHECK(run("OverlayRoomLinks", data, spy).code == overlay::SUCCESS_CODE);
	CHECK(spy.links_calls == 1);
	CHECK(spy.links.twitch);
	CHECK(!spy.links.youtube);
}
