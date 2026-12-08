/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "dock_ids.hpp"

#include <nlohmann/json.hpp>

#include "dock_testing.hpp"
#include "testing.hpp"

namespace {

using nlohmann::json;
using overlay::dock::DockInfo;

bool nothing_restored(const std::string &)
{
	return false;
}

overlay::dock::PlacementInput first_run()
{
	overlay::dock::PlacementInput input;

	input.docks = overlay::dock::known_docks({});
	input.restored = nothing_restored;

	return input;
}

} // namespace

OVERLAY_TEST(LiveDockKeepsTheOldObsId)
{
	CHECK(overlay::dock::obs_dock_id("live") == "overlay-uz");
	CHECK(overlay::dock::obs_dock_id("donations") == "overlay-uz-donations");
}

OVERLAY_TEST(TwoDocksAreBuiltIn)
{
	const std::vector<DockInfo> &docks = overlay::dock::builtin_docks();

	CHECK(docks.size() == 2);
	CHECK(docks[0].id == "live");
	CHECK(docks[1].id == "health");
	CHECK(docks[0].show);
	CHECK(docks[1].show);
}

OVERLAY_TEST(RetiredDocksAreNeverRememberedFromAView)
{
	overlay::dock::View view = overlay::dock::parse_view(overlay::dock::testing::full_view()).view;

	CHECK(overlay::dock::remember_docks({}, view).empty());
}

OVERLAY_TEST(RetiredDocksInAnOldConfigAreNotAdded)
{
	std::vector<DockInfo> docks = overlay::dock::known_docks({{"donations", "Донаты", true}, {"mic", "Mic", true}});

	CHECK(docks.size() == 3);
	CHECK(docks[2].id == "mic");
}

OVERLAY_TEST(RememberedDockFollowsTheBuiltIn)
{
	std::vector<DockInfo> docks = overlay::dock::known_docks({{"mic", "Mic", true}, {"live", "X", false}});

	CHECK(docks.size() == 3);
	CHECK(docks[2].id == "mic");
	CHECK(docks[0].show);
}

OVERLAY_TEST(KnownDocksStopAtTwelve)
{
	std::vector<DockInfo> remembered;

	for (int i = 0; i < 14; i++) {
		remembered.push_back({"extra-" + std::to_string(i), "", false});
	}

	CHECK(overlay::dock::known_docks(remembered).size() == 12);
}

OVERLAY_TEST(BadRememberedIdIsSkipped)
{
	CHECK(overlay::dock::known_docks({{"Bad Id", "", true}}).size() == 2);
}

OVERLAY_TEST(ViewTeachesNewDocksOnly)
{
	json data = json::parse(overlay::dock::testing::full_view());

	data["docks"].push_back({{"id", "mic"}, {"title", "Микрофон"}, {"show", true}, {"sections", json::array()}});

	overlay::dock::View view = overlay::dock::parse_view(data.dump()).view;
	std::vector<DockInfo> remembered = overlay::dock::remember_docks({}, view);

	CHECK(remembered.size() == 1);
	CHECK(remembered[0].id == "mic");
	CHECK(remembered[0].title == "Микрофон");
	CHECK(remembered[0].show);
}

OVERLAY_TEST(FirstRunShowsBothDocks)
{
	overlay::dock::Placement placement = overlay::dock::plan_placement(first_run());

	CHECK(placement.show.size() == 2);
	CHECK(placement.show[0] == "live");
	CHECK(placement.placed.size() == 2);
}

OVERLAY_TEST(PlacedDockIsNeverMovedAgain)
{
	overlay::dock::PlacementInput input = first_run();

	input.placed = overlay::dock::plan_placement(first_run()).placed;

	overlay::dock::Placement placement = overlay::dock::plan_placement(input);

	CHECK(placement.show.empty());
	CHECK(placement.placed.size() == 2);
}

OVERLAY_TEST(RemovedDockIsPlacedAgainWhenItReturns)
{
	overlay::dock::PlacementInput input;

	input.docks = {{"vertical-preview", "", true}};
	input.placed = {"live", "health"};
	input.restored = nothing_restored;
	input.placed = overlay::dock::plan_placement(input).placed;
	input.placed = overlay::dock::forget_placement(input.placed, "vertical-preview");

	overlay::dock::Placement again = overlay::dock::plan_placement(input);

	CHECK(again.show.size() == 1);
	CHECK(input.placed.size() == 2);
	CHECK(input.placed[1] == "health");
}

OVERLAY_TEST(DockRestoredByObsStaysWhereItIs)
{
	overlay::dock::PlacementInput input = first_run();

	input.restored = [](const std::string &id) {
		return id == "live";
	};

	overlay::dock::Placement placement = overlay::dock::plan_placement(input);

	CHECK(placement.show.size() == 1);
	CHECK(placement.show[0] == "health");
}

OVERLAY_TEST(RotatingDockIdsNeverGrowPastTwelve)
{
	std::vector<DockInfo> remembered;

	for (int round = 0; round < 1000; round++) {
		json data = {
			{"life", 1}, {"rev", round}, {"at", 1}, {"lang", "en"}, {"docks", json::array()},
		};

		for (int i = 0; i < 12; i++) {
			data["docks"].push_back({
				{"id", "d" + std::to_string(round) + "-" + std::to_string(i)},
				{"title", "x"},
				{"sections", json::array()},
			});
		}

		remembered = overlay::dock::remember_docks(remembered, overlay::dock::parse_view(data.dump()).view);
	}

	CHECK(overlay::dock::builtin_docks().size() + remembered.size() <= 12);
}

OVERLAY_TEST(NewTitleAloneChangesWhatIsRemembered)
{
	json data = json::parse(overlay::dock::testing::full_view());

	data["docks"].push_back({{"id", "mic"}, {"title", "Mic"}, {"sections", json::array()}});

	std::vector<DockInfo> before = {{"mic", "Микрофон", false}};
	std::vector<DockInfo> after =
		overlay::dock::remember_docks(before, overlay::dock::parse_view(data.dump()).view);

	CHECK(after.size() == before.size());
	CHECK(after != before);
	CHECK(after[0].title == "Mic");
}
