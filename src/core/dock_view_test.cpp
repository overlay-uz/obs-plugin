/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "dock_view.hpp"

#include <nlohmann/json.hpp>

#include "dock_testing.hpp"
#include "frame.hpp"
#include "testing.hpp"

namespace {

using nlohmann::json;
using overlay::dock::Kind;
using overlay::dock::parse_view;

json full()
{
	return json::parse(overlay::dock::testing::full_view());
}

json &first_section(json &view)
{
	return view["docks"][0]["sections"][0];
}

/* fresh — пустой объект вида с новым id: док, секция или строковый элемент. */
json fresh(const std::string &id)
{
	return {
		{"id", id},
		{"title", "x"},
		{"kind", "text"},
		{"lines", json::array()},
		{"sections", json::array()},
		{"head", json::array()},
		{"body", json::array()},
	};
}

std::string repeated(const std::string &piece, int count)
{
	std::string text;

	for (int i = 0; i < count; i++) {
		text += piece;
	}

	return text;
}

} // namespace

OVERLAY_TEST(FullViewParsesEveryKind)
{
	overlay::dock::ViewRead read = parse_view(overlay::dock::testing::full_view());

	CHECK(read.problem.empty());
	CHECK(read.view.docks.size() == 7);
	CHECK(read.view.rev == 7);
	CHECK(read.view.lang == "ru");
	CHECK(read.view.docks[0].sections[0].body[0].kind == Kind::Status);
	CHECK(read.view.docks[0].sections[0].body[0].live_since == 1767225600000LL);
	CHECK(read.view.docks[1].sections[0].body[0].cards[0].buttons[1].tone == overlay::dock::Tone::Danger);
	CHECK(read.view.docks[6].sections[0].body[1].local_cues);
}

OVERLAY_TEST(ButtonCarriesConfirmArgAndWith)
{
	overlay::dock::ViewRead read = parse_view(overlay::dock::testing::full_view());
	const overlay::dock::Button &brb = read.view.docks[0].sections[1].body[0].buttons[0];
	const overlay::dock::Button &skip = read.view.docks[0].sections[2].body[0].buttons[0];

	CHECK(brb.confirm);
	CHECK(brb.with.size() == 1);
	CHECK(brb.with[0] == "live.screens.minutes");
	CHECK(skip.arg == "card-41");
}

OVERLAY_TEST(EmptyNumberValueStaysEmpty)
{
	overlay::dock::ViewRead read = parse_view(overlay::dock::testing::full_view());

	CHECK(!read.view.docks[0].sections[1].head[0].value.has_value());
	CHECK(read.view.docks[4].sections[0].body[0].value == 12);
}

OVERLAY_TEST(LifeReturnsAsItsOwnJson)
{
	json view = full();

	view["life"] = "life-2";

	CHECK(parse_view(full().dump()).view.life == "1767225600000");
	CHECK(parse_view(view.dump()).view.life == "\"life-2\"");
}

OVERLAY_TEST(ViewWithoutRevIsDropped)
{
	json view = full();

	view.erase("rev");

	CHECK(!parse_view(view.dump()).problem.empty());
}

OVERLAY_TEST(ViewOver64KiBIsDropped)
{
	std::string padded = full().dump() + std::string(70000, ' ');

	CHECK(parse_view(padded).problem == "the view is over 64 KiB");
}

OVERLAY_TEST(ThirteenDocksAreDropped)
{
	json view = full();

	while (view["docks"].size() < 13) {
		view["docks"].push_back(fresh("extra-" + std::to_string(view["docks"].size())));
	}

	CHECK(parse_view(view.dump()).problem == "the view has more than 12 docks");

	view["docks"].erase(view["docks"].begin());

	CHECK(parse_view(view.dump()).problem.empty());
}

OVERLAY_TEST(ThirteenSectionsInDockAreDropped)
{
	json view = full();
	json &sections = view["docks"][0]["sections"];

	while (sections.size() < 13) {
		sections.push_back(fresh("live.extra-" + std::to_string(sections.size())));
	}

	CHECK(parse_view(view.dump()).problem == "a dock has more than 12 sections");
}

OVERLAY_TEST(TwentyFiveElementsInSectionAreDropped)
{
	json view = full();
	json &body = first_section(view)["body"];

	while (body.size() < 24) {
		body.push_back(fresh("live.status.extra-" + std::to_string(body.size())));
	}

	CHECK(parse_view(view.dump()).problem.empty());

	first_section(view)["head"].push_back(fresh("live.status.extra-head"));

	CHECK(parse_view(view.dump()).problem == "a section has more than 24 elements");
}

OVERLAY_TEST(TextCountsCharactersNotBytes)
{
	json view = full();

	first_section(view)["body"][1]["text"] = repeated("ж", 200);

	CHECK(parse_view(view.dump()).problem.empty());

	first_section(view)["body"][1]["text"] = repeated("ж", 201);

	CHECK(!parse_view(view.dump()).problem.empty());
}

OVERLAY_TEST(LabelOverFortyCharactersIsDropped)
{
	json view = full();

	view["docks"][0]["sections"][1]["body"][0]["items"][0]["label"] = repeated("a", 41);

	CHECK(!parse_view(view.dump()).problem.empty());
}

OVERLAY_TEST(ProblemCarriesNoTextOfTheView)
{
	json view = full();
	std::string secret = "Donor" + repeated("x", 200);

	view["docks"][1]["sections"][0]["body"][0]["items"][0]["title"] = secret;

	std::string problem = parse_view(view.dump()).problem;

	CHECK(!problem.empty());
	CHECK(problem.find("Donor") == std::string::npos);
}

OVERLAY_TEST(CapitalLetterInIdIsDropped)
{
	json view = full();

	first_section(view)["body"][0]["id"] = "Live.status";

	CHECK(!parse_view(view.dump()).problem.empty());
}

OVERLAY_TEST(UnknownKindIsSkippedNotDropped)
{
	json view = full();

	first_section(view)["body"].push_back({{"id", "live.status.mic"}, {"kind", "gauge"}});

	overlay::dock::ViewRead read = parse_view(view.dump());

	CHECK(read.problem.empty());
	CHECK(read.view.docks[0].sections[0].body.size() == 2);
	CHECK(read.view.docks[0].sections[0].unknown == 1);
}

OVERLAY_TEST(NumberOutsideItsRangeIsDropped)
{
	json view = full();

	view["docks"][0]["sections"][1]["head"][0]["value"] = 181;

	CHECK(!parse_view(view.dump()).problem.empty());
}

OVERLAY_TEST(FiveColumnsAreDropped)
{
	json view = full();

	view["docks"][0]["sections"][2]["body"][0]["columns"] = 5;

	CHECK(!parse_view(view.dump()).problem.empty());
}

OVERLAY_TEST(ListTakesAtMostTwoColumns)
{
	json view = full();

	view["docks"][3]["sections"][0]["body"][0]["columns"] = 3;

	CHECK(!parse_view(view.dump()).problem.empty());
}

OVERLAY_TEST(SliderOverHundredIsDropped)
{
	json view = full();

	view["docks"][6]["sections"][0]["body"][0]["value"] = 101;

	CHECK(!parse_view(view.dump()).problem.empty());
}

OVERLAY_TEST(FractionalNumberIsDropped)
{
	json view = full();

	view["docks"][4]["sections"][0]["body"][0]["value"] = 1.5;

	CHECK(!parse_view(view.dump()).problem.empty());
}

OVERLAY_TEST(PlainTextDropsControlsAndFlips)
{
	CHECK(overlay::dock::plain_text("a\nb\tc") == "a b c");
	CHECK(overlay::dock::plain_text("x\xE2\x80\xAEy") == "xy");
	CHECK(overlay::dock::plain_text("x\xC2\x85y") == "xy");
}

OVERLAY_TEST(PlainTextKeepsIsolatesAndLetters)
{
	std::string isolated = "\xE2\x81\xA8Имя\xE2\x81\xA9 <b>";

	CHECK(overlay::dock::plain_text(isolated) == isolated);
}

OVERLAY_TEST(ButtonTextDoublesAmpersand)
{
	CHECK(overlay::dock::button_text("R&D") == "R&&D");
}

OVERLAY_TEST(PlaceOfFindsButtonsInsideElements)
{
	overlay::dock::ViewRead read = parse_view(overlay::dock::testing::full_view());

	CHECK(overlay::dock::place_of(read.view, "live.screens.brb")->section == "live.screens");
	CHECK(overlay::dock::place_of(read.view, "donations.queue.reject")->dock == "donations");
	CHECK(overlay::dock::place_of(read.view, "scene.cs2.voice")->section == "scene.cs2");
	CHECK(!overlay::dock::place_of(read.view, "live.nothing").has_value());
}

OVERLAY_TEST(ElementNestedThirtyThousandDeepIsRefused)
{
	std::string view = full().dump();
	std::string deep = R"({"id":"live.status.deep","kind":"text","lines":[],"deep":)" + std::string(30000, '[') +
			   std::string(30000, ']') + "}";
	size_t body = view.find(R"("body":[)") + std::string(R"("body":[)").size();

	view.insert(body, deep + ",");

	CHECK(view.size() <= overlay::dock::VIEW_BYTES_LIMIT);
	CHECK(parse_view(view).problem == "the view nests too deep");
}

OVERLAY_TEST(ViewAtTheDepthBoundIsAccepted)
{
	json view = full();
	json deep = json::array();

	for (int i = 0; i < 7; i++) {
		deep = json::array({deep});
	}

	first_section(view)["body"][0]["deep"] = deep;

	CHECK(overlay::json_depth(view.dump()) == overlay::dock::VIEW_DEPTH_LIMIT);
	CHECK(parse_view(view.dump()).problem.empty());

	first_section(view)["body"][0]["deep"] = json::array({deep});

	CHECK(parse_view(view.dump()).problem == "the view nests too deep");
}

OVERLAY_TEST(LifeThatIsAnObjectIsRefused)
{
	json view = full();

	view["life"] = {{"n", 1}};

	CHECK(!parse_view(view.dump()).problem.empty());
}

OVERLAY_TEST(RepeatedDockIdIsRefused)
{
	json view = full();

	view["docks"][6]["id"] = "live";

	CHECK(parse_view(view.dump()).problem == "an id repeats in the view");
}

OVERLAY_TEST(RepeatedSectionIdIsRefused)
{
	json view = full();

	view["docks"][2]["sections"][0]["id"] = "live.status";

	CHECK(parse_view(view.dump()).problem == "an id repeats in the view");
}

OVERLAY_TEST(SameElementInHeadAndBodyIsRefused)
{
	json view = full();
	json &section = view["docks"][1]["sections"][0];

	section["body"].push_back(section["head"][0]);

	CHECK(parse_view(view.dump()).problem == "an id repeats in the view");
}

OVERLAY_TEST(SameElementInTwoSectionsIsRefused)
{
	json view = full();

	view["docks"][2]["sections"][0]["body"].push_back(view["docks"][3]["sections"][0]["body"][0]);

	CHECK(parse_view(view.dump()).problem == "an id repeats in the view");
}

OVERLAY_TEST(RepeatedButtonInOneButtonsElementIsRefused)
{
	json view = full();
	json &items = view["docks"][0]["sections"][1]["body"][0]["items"];

	items[1]["id"] = items[0]["id"];

	CHECK(parse_view(view.dump()).problem == "an id repeats in the view");
}

OVERLAY_TEST(SameButtonInTwoButtonsElementsIsAccepted)
{
	json view = full();

	view["docks"][0]["sections"][2]["body"][0]["items"][1]["id"] = "live.screens.brb";

	CHECK(parse_view(view.dump()).problem.empty());
}

OVERLAY_TEST(SameRowIdInTwoListsIsAccepted)
{
	json view = full();
	json list = view["docks"][3]["sections"][0]["body"][0];

	list["id"] = "health.pages.other";
	view["docks"][3]["sections"][0]["body"].push_back(list);

	CHECK(parse_view(view.dump()).problem.empty());
}

OVERLAY_TEST(RepeatedCardIdIsRefused)
{
	json view = full();
	json &cards = view["docks"][1]["sections"][0]["body"][0]["items"];

	cards.push_back(cards[0]);

	CHECK(parse_view(view.dump()).problem == "an id repeats in the view");
}

OVERLAY_TEST(RepeatedRowIdIsRefused)
{
	json view = full();
	json &rows = view["docks"][3]["sections"][0]["body"][0]["rows"];

	rows[1]["id"] = rows[0]["id"];

	CHECK(parse_view(view.dump()).problem == "an id repeats in the view");
}

OVERLAY_TEST(CardButtonsRepeatFromCardToCard)
{
	json view = full();
	json &cards = view["docks"][1]["sections"][0]["body"][0]["items"];
	json second = cards[0];

	second["id"] = "card-8";
	cards.push_back(second);

	CHECK(parse_view(view.dump()).problem.empty());
}

OVERLAY_TEST(RepeatedButtonInOneCardIsRefused)
{
	json view = full();
	json &buttons = view["docks"][1]["sections"][0]["body"][0]["items"][0]["buttons"];

	buttons[1]["id"] = buttons[0]["id"];

	CHECK(parse_view(view.dump()).problem == "an id repeats in the view");
}
