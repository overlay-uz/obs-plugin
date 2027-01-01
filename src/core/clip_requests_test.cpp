/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "clip_requests.hpp"

#include <algorithm>
#include <string>
#include <vector>

#include "frame.hpp"
#include "overlay.hpp"
#include "testing.hpp"

/*
 * Провод «Клипов из OBS»: пять запросов контракта слово в слово, их аргументы и 903. Запрос идёт тем же путём, что
 * и в плагине, — через `handle_own`.
 */

namespace {

using nlohmann::json;

/* Hands — что дошло до обработчиков плагина. */
struct Hands {
	bool open = true;
	int calls = 0;
	bool wanted = false;
	std::string raw;
	std::vector<std::string> dropped;
	overlay::clip::CutAsk cut;
};

overlay::OwnHandlers handlers_of(Hands &hands)
{
	overlay::OwnHandlers given;

	given.clips.open = [&hands] {
		return hands.open;
	};
	given.clips.want = [&hands](bool on) {
		hands.calls++;
		hands.wanted = on;

		return overlay::clip::word_answer("", "");
	};
	given.clips.save = [&hands](const std::string &raw) {
		hands.calls++;
		hands.raw = raw;

		return overlay::clip::word_answer("save", "taken");
	};
	given.clips.drop = [&hands](const std::vector<std::string> &raws) {
		hands.calls++;
		hands.dropped = raws;

		return overlay::clip::word_answer("", "");
	};
	given.clips.cut = [&hands](const overlay::clip::CutAsk &ask) {
		hands.calls++;
		hands.cut = ask;

		return overlay::clip::word_answer("cut", "taken");
	};
	given.clips.folder = [&hands] {
		hands.calls++;

		return overlay::clip::word_answer("folder", "air");
	};
	given.camera_shot = [](const std::string &) {
		return overlay::Answer(); // сюда падает незнакомый запрос: тест увидит код 0, а не упадёт
	};

	return given;
}

overlay::Answer ask(Hands &hands, const char *type, const std::string &data)
{
	return overlay::handle_own({type, data}, overlay::app_origin("wss://app.overlay.uz/ws"), handlers_of(hands));
}

json cut_data()
{
	return {
		{"clip", "17-mjk2"}, {"raw", "r-1"}, {"from", 61000}, {"ms", 28000}, {"name", "ACE Mirage"},
	};
}

/* with — та же просьба вырезать с одним другим полем. */
std::string with(const char *field, const json &value)
{
	json data = cut_data();

	data[field] = value;

	return data.dump();
}

bool refused(const char *type, const std::string &data)
{
	Hands hands;

	return ask(hands, type, data).code == overlay::LIMIT_CODE && hands.calls == 0;
}

std::string raws_of(size_t count)
{
	json raws = json::array();

	for (size_t i = 0; i < count; i++) {
		raws.push_back("r-" + std::to_string(i));
	}

	return json({{"raws", raws}}).dump();
}

} // namespace

OVERLAY_TEST(TheFiveClipRequestsAreOwnRequests)
{
	const std::vector<std::string> names = {
		"OverlayClips", "OverlayClipSave", "OverlayClipDrop", "OverlayClipCut", "OverlayClipsFolder",
	};

	CHECK(overlay::clip::request_names() == names);

	for (const std::string &name : names) {
		CHECK(overlay::is_own(name));
		CHECK(overlay::clip::is_clip_request(name));
	}

	CHECK(!overlay::clip::is_clip_request("OverlayClip"));
}

OVERLAY_TEST(TheWantedStateReachesThePlugin)
{
	Hands hands;

	overlay::Answer on = ask(hands, "OverlayClips", R"({"on":true})");
	bool wanted = hands.wanted;
	overlay::Answer off = ask(hands, "OverlayClips", R"({"on":false})");

	CHECK(on.code == overlay::SUCCESS_CODE);
	CHECK(on.data == "{}");
	CHECK(wanted);
	CHECK(off.code == overlay::SUCCESS_CODE);
	CHECK(!hands.wanted);
}

OVERLAY_TEST(ASaveNamesItsRaw)
{
	Hands hands;

	overlay::Answer answer = ask(hands, "OverlayClipSave", R"({"raw":"r-1"})");

	CHECK(answer.code == overlay::SUCCESS_CODE);
	CHECK(answer.data == R"({"save":"taken"})");
	CHECK(hands.raw == "r-1");
}

OVERLAY_TEST(ADropListsItsRaws)
{
	Hands hands;

	overlay::Answer answer = ask(hands, "OverlayClipDrop", R"({"raws":["r-1","tail-7"]})");

	CHECK(answer.code == overlay::SUCCESS_CODE);
	CHECK(answer.data == "{}");
	CHECK(hands.dropped == std::vector<std::string>({"r-1", "tail-7"}));
}

OVERLAY_TEST(ACutCarriesItsWindowAndName)
{
	Hands hands;

	overlay::Answer answer = ask(hands, "OverlayClipCut", cut_data().dump());

	CHECK(answer.code == overlay::SUCCESS_CODE);
	CHECK(answer.data == R"({"cut":"taken"})");
	CHECK(hands.cut.clip == "17-mjk2");
	CHECK(hands.cut.raw == "r-1");
	CHECK(hands.cut.window.from_ms == 61000);
	CHECK(hands.cut.window.ms == 28000);
	CHECK(hands.cut.name == "ACE Mirage");
}

OVERLAY_TEST(TheFolderRequestAnswersWithAWord)
{
	Hands hands;

	overlay::Answer answer = ask(hands, "OverlayClipsFolder", "{}");

	CHECK(answer.code == overlay::SUCCESS_CODE);
	CHECK(answer.data == R"({"folder":"air"})");
}

OVERLAY_TEST(AClosedFlagRefusesEveryClipRequest)
{
	Hands hands;
	overlay::Answer opened = ask(hands, "OverlayClipsFolder", "{}");

	hands = Hands();
	hands.open = false;

	CHECK(opened.code == overlay::SUCCESS_CODE);

	CHECK(ask(hands, "OverlayClips", R"({"on":true})").code == overlay::LIMIT_CODE);
	CHECK(ask(hands, "OverlayClipSave", R"({"raw":"r-1"})").code == overlay::LIMIT_CODE);
	CHECK(ask(hands, "OverlayClipDrop", R"({"raws":["r-1"]})").code == overlay::LIMIT_CODE);
	CHECK(ask(hands, "OverlayClipCut", cut_data().dump()).code == overlay::LIMIT_CODE);
	CHECK(ask(hands, "OverlayClipsFolder", "{}").code == overlay::LIMIT_CODE);
	CHECK(hands.calls == 0);
}

OVERLAY_TEST(TheWantedStateIsAFlagAndNothingElse)
{
	Hands hands;

	CHECK(ask(hands, "OverlayClips", R"({"on":true})").code == overlay::SUCCESS_CODE);
	CHECK(refused("OverlayClips", "{}"));
	CHECK(refused("OverlayClips", R"({"on":1})"));
	CHECK(refused("OverlayClips", R"({"on":"true"})"));
	CHECK(refused("OverlayClips", R"({"on":null})"));
}

OVERLAY_TEST(AnIdIsShortAndPlain)
{
	const std::string longest(40, 'a');

	CHECK(overlay::clip::is_id("17-mjk2"));
	CHECK(overlay::clip::is_id(longest));
	CHECK(!overlay::clip::is_id(longest + "a"));
	CHECK(!overlay::clip::is_id(""));
	CHECK(!overlay::clip::is_id("R-1"));
	CHECK(!overlay::clip::is_id("../x"));
	CHECK(!overlay::clip::is_id("a b"));
	CHECK(!overlay::clip::is_id("a\\b"));
	CHECK(!overlay::clip::is_id("ы"));
}

/* Хвост называет сам плагин: такой id от сервера перепутал бы свой сырой с чужим. */
OVERLAY_TEST(TheServerNeverNamesATail)
{
	Hands hands;

	CHECK(ask(hands, "OverlayClipSave", R"({"raw":"tai-1"})").code == overlay::SUCCESS_CODE);
	CHECK(refused("OverlayClipSave", R"({"raw":"tail-1"})"));
	CHECK(refused("OverlayClipSave", R"({"raw":"../../etc"})"));
	CHECK(refused("OverlayClipSave", R"({"raw":7})"));
	CHECK(refused("OverlayClipSave", "{}"));
}

OVERLAY_TEST(ADropHasAtMostSixteenRaws)
{
	Hands hands;

	overlay::Answer most = ask(hands, "OverlayClipDrop", raws_of(16));

	CHECK(most.code == overlay::SUCCESS_CODE);
	CHECK(hands.dropped.size() == 16);
	CHECK(refused("OverlayClipDrop", raws_of(17)));
	CHECK(refused("OverlayClipDrop", R"({"raws":"r-1"})"));
	CHECK(refused("OverlayClipDrop", R"({"raws":["r-1","C:\\x"]})"));
	CHECK(refused("OverlayClipDrop", "{}"));
}

OVERLAY_TEST(ACutIsFiveToNinetySecondsLong)
{
	Hands hands;

	CHECK(ask(hands, "OverlayClipCut", with("ms", 5000)).code == overlay::SUCCESS_CODE);
	CHECK(ask(hands, "OverlayClipCut", with("ms", 90000)).code == overlay::SUCCESS_CODE);
	CHECK(refused("OverlayClipCut", with("ms", 4999)));
	CHECK(refused("OverlayClipCut", with("ms", 90001)));
	CHECK(refused("OverlayClipCut", with("ms", 6000.5)));
	CHECK(refused("OverlayClipCut", with("ms", "6000")));
}

OVERLAY_TEST(ACutBeginsAtZeroOrLater)
{
	Hands hands;

	CHECK(ask(hands, "OverlayClipCut", with("from", 0)).code == overlay::SUCCESS_CODE);
	CHECK(refused("OverlayClipCut", with("from", -1)));
	CHECK(refused("OverlayClipCut", with("from", nullptr)));
}

/* Огромное начало — окно вне сырого (`empty`), а не переполнение в резаке. */
OVERLAY_TEST(AHugeStartIsCappedAndNeverWraps)
{
	Hands far;
	Hands wrapped;

	overlay::Answer farthest = ask(far, "OverlayClipCut", with("from", 9223372036854775807LL));
	overlay::Answer over = ask(wrapped, "OverlayClipCut", with("from", 18446744073709551615ULL));

	CHECK(farthest.code == overlay::SUCCESS_CODE);
	CHECK(far.cut.window.from_ms == overlay::clip::FROM_CAP_MS);
	CHECK(over.code == overlay::SUCCESS_CODE);
	CHECK(wrapped.cut.window.from_ms == overlay::clip::FROM_CAP_MS);
}

OVERLAY_TEST(ACutNeedsPlainIdsAndATextName)
{
	Hands hands;

	CHECK(ask(hands, "OverlayClipCut", with("name", "")).code == overlay::SUCCESS_CODE);
	CHECK(refused("OverlayClipCut", with("clip", "..")));
	CHECK(refused("OverlayClipCut", with("clip", "")));
	CHECK(refused("OverlayClipCut", with("raw", "a/b")));
	CHECK(refused("OverlayClipCut", with("name", 5)));
	CHECK(refused("OverlayClipCut", with("name", nullptr)));
}

OVERLAY_TEST(ATailMayBeCutAndDropped)
{
	Hands hands;

	CHECK(ask(hands, "OverlayClipCut", with("raw", "tail-1766480000")).code == overlay::SUCCESS_CODE);
	CHECK(hands.cut.raw == "tail-1766480000");
}

OVERLAY_TEST(HelloNamesTheClipsOfThePlugin)
{
	json hello = json::parse(overlay::hello_data(overlay::HelloFacts()));
	json requests = hello["requests"];
	json events = hello["events"];

	CHECK(hello["clips"] == json::parse(R"({"version":1})"));
	CHECK(hello["whitelist"] == 12);
	CHECK(std::find(events.begin(), events.end(), "OverlayClipsState") != events.end());

	for (const char *name :
	     {"OverlayClips", "OverlayClipSave", "OverlayClipDrop", "OverlayClipCut", "OverlayClipsFolder"}) {
		CHECK(std::find(requests.begin(), requests.end(), name) != requests.end());
	}
}

OVERLAY_TEST(ACutOverThePaceIsRefusedWithoutAWord)
{
	overlay::Answer taken = overlay::clip::cut_answer("taken");
	overlay::Answer over = overlay::clip::cut_answer("");

	CHECK(taken.code == 100);
	CHECK(taken.data == R"({"cut":"taken"})");
	CHECK(over.ready);
	CHECK(over.code == 903);
	CHECK(over.data.empty());
}
