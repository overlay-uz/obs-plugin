/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "dock_diff.hpp"

#include <algorithm>

#include <nlohmann/json.hpp>

#include "dock_testing.hpp"
#include "testing.hpp"

namespace {

using nlohmann::json;
using overlay::dock::Change;
using overlay::dock::diff_views;
using overlay::dock::View;

View view_of(const json &data)
{
	return overlay::dock::parse_view(data.dump()).view;
}

json full()
{
	return json::parse(overlay::dock::testing::full_view());
}

/* changes_count — сколько виджетов план трогает. */
size_t changes_count(const overlay::dock::ViewPlan &plan)
{
	auto touched = [](const std::vector<overlay::dock::ElementPlan> &plans) {
		return static_cast<size_t>(std::count_if(plans.begin(), plans.end(), [](const auto &element) {
			return element.change != Change::Keep;
		}));
	};
	size_t count = plan.removed.size();

	for (const overlay::dock::DockPlan &dock : plan.docks) {
		count += dock.removed.size();

		for (const overlay::dock::SectionPlan &section : dock.sections) {
			count += section.removed.size() + touched(section.head) + touched(section.body);
		}
	}

	return count;
}

const overlay::dock::SectionPlan &section_plan(const overlay::dock::ViewPlan &plan, size_t dock, size_t section)
{
	return plan.docks[dock].sections[section];
}

} // namespace

OVERLAY_TEST(SameViewChangesNothing)
{
	View view = view_of(full());

	overlay::dock::ViewPlan plan = diff_views(view, view);

	CHECK(changes_count(plan) == 0);
	CHECK(plan.docks[0].change == Change::Keep);
	CHECK(!section_plan(plan, 0, 0).reorder);
}

OVERLAY_TEST(EmptyBeforeAddsEverything)
{
	overlay::dock::ViewPlan plan = diff_views(View(), view_of(full()));

	CHECK(plan.docks.size() == 7);
	CHECK(plan.docks[0].change == Change::Add);
	CHECK(section_plan(plan, 0, 1).head[0].change == Change::Add);
}

OVERLAY_TEST(ChangedTextUpdatesOnlyItsElement)
{
	json after = full();

	after["docks"][0]["sections"][2]["body"][1]["lines"][0]["text"] = "END · {t}";

	overlay::dock::ViewPlan plan = diff_views(view_of(full()), view_of(after));

	CHECK(section_plan(plan, 0, 2).body[0].change == Change::Keep);
	CHECK(section_plan(plan, 0, 2).body[1].change == Change::Update);
	CHECK(changes_count(plan) == 1);
}

OVERLAY_TEST(SameIdOfOtherKindIsReplaced)
{
	json after = full();

	after["docks"][2]["sections"][0]["body"][0] = {{"id", "scene.cs2.voice"},
						       {"kind", "text"},
						       {"lines", json::array()}};

	overlay::dock::ViewPlan plan = diff_views(view_of(full()), view_of(after));

	CHECK(section_plan(plan, 2, 0).body[0].change == Change::Replace);
}

OVERLAY_TEST(ElementMovedFromHeadToBodyIsReplaced)
{
	json after = full();
	json &section = after["docks"][1]["sections"][0];

	section["body"].push_back(section["head"][0]);
	section["head"] = json::array();

	overlay::dock::ViewPlan plan = diff_views(view_of(full()), view_of(after));

	CHECK(section_plan(plan, 1, 0).body[1].change == Change::Replace);
	CHECK(section_plan(plan, 1, 0).removed.empty());
}

OVERLAY_TEST(HiddenElementIsRemoved)
{
	json after = full();

	after["docks"][0]["sections"][2]["body"].erase(1);

	overlay::dock::ViewPlan plan = diff_views(view_of(full()), view_of(after));

	CHECK(section_plan(plan, 0, 2).removed.size() == 1);
	CHECK(section_plan(plan, 0, 2).removed[0] == "live.actions.line");
	CHECK(!section_plan(plan, 0, 2).reorder);
}

OVERLAY_TEST(SwappedElementsAreReorderedNotRecreated)
{
	json after = full();
	json &body = after["docks"][0]["sections"][2]["body"];

	std::swap(body[0], body[1]);

	overlay::dock::ViewPlan plan = diff_views(view_of(full()), view_of(after));

	CHECK(section_plan(plan, 0, 2).reorder);
	CHECK(section_plan(plan, 0, 2).body[0].change == Change::Keep);
	CHECK(section_plan(plan, 0, 2).body[1].change == Change::Keep);
}

OVERLAY_TEST(AddedElementBetweenKeepsOrder)
{
	json after = full();
	json &body = after["docks"][0]["sections"][2]["body"];

	json added = {
		{"id", "live.actions.new"},
		{"kind", "text"},
		{"lines", json::array()},
	};

	body.insert(body.begin() + 1, added);

	overlay::dock::ViewPlan plan = diff_views(view_of(full()), view_of(after));

	CHECK(section_plan(plan, 0, 2).body[1].change == Change::Add);
	CHECK(!section_plan(plan, 0, 2).reorder);
}

OVERLAY_TEST(NewSummaryUpdatesSection)
{
	json after = full();

	after["docks"][1]["sections"][0]["summary"] = "ждут 2";

	overlay::dock::ViewPlan plan = diff_views(view_of(full()), view_of(after));

	CHECK(section_plan(plan, 1, 0).change == Change::Update);
	CHECK(section_plan(plan, 1, 0).body[0].change == Change::Keep);
}

OVERLAY_TEST(GoneDockAndSectionAreRemoved)
{
	json after = full();

	after["docks"].erase(6);
	after["docks"][0]["sections"].erase(1);

	overlay::dock::ViewPlan plan = diff_views(view_of(full()), view_of(after));

	CHECK(plan.removed.size() == 1);
	CHECK(plan.removed[0] == "sound");
	CHECK(plan.docks[0].removed.size() == 1);
	CHECK(plan.docks[0].removed[0] == "live.screens");
}

OVERLAY_TEST(SwappedSectionsAreReordered)
{
	json after = full();
	json &sections = after["docks"][0]["sections"];

	std::swap(sections[1], sections[2]);

	overlay::dock::ViewPlan plan = diff_views(view_of(full()), view_of(after));

	CHECK(plan.docks[0].reorder);
	CHECK(section_plan(plan, 0, 1).change == Change::Keep);
}

OVERLAY_TEST(RenamedDockIsUpdated)
{
	json after = full();

	after["docks"][1]["title"] = "Donations";

	overlay::dock::ViewPlan plan = diff_views(view_of(full()), view_of(after));

	CHECK(plan.docks[1].change == Change::Update);
	CHECK(plan.docks[0].change == Change::Keep);
}

OVERLAY_TEST(PlannedKeepWithoutWidgetBecomesAdd)
{
	CHECK(overlay::dock::widget_change(Change::Keep, false) == Change::Add);
	CHECK(overlay::dock::widget_change(Change::Update, false) == Change::Add);
	CHECK(overlay::dock::widget_change(Change::Replace, false) == Change::Add);
}

OVERLAY_TEST(PlannedAddOverAWidgetReplacesIt)
{
	CHECK(overlay::dock::widget_change(Change::Add, true) == Change::Replace);
	CHECK(overlay::dock::widget_change(Change::Keep, true) == Change::Keep);
	CHECK(overlay::dock::widget_change(Change::Update, true) == Change::Update);
}
