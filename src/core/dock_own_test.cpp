/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "dock_own.hpp"

#include "testing.hpp"

namespace {

namespace dock = overlay::dock;

std::vector<dock::OwnLine> three_outputs()
{
	return {
		{"Twitch (main) · 6.0 Mbps", false},
		{"YouTube 9:16 · 5.9 Mbps", false},
		{"Kick · reconnecting", true},
	};
}

} // namespace

OVERLAY_TEST(NoOutputLinesMeanNoOwnSection)
{
	CHECK(!dock::streams_section("Multistream & Vertical", {}).has_value());
}

OVERLAY_TEST(OwnSectionHoldsOnlyTheOutputLines)
{
	std::optional<dock::Section> section = dock::streams_section("Multistream & Vertical", three_outputs());

	CHECK(section.has_value() && section->id == "plugin.streams");
	CHECK(section.has_value() && section->body.size() == 1);
	CHECK(section.has_value() && section->body[0].lines.size() == 3);
	CHECK(section.has_value() && section->body[0].buttons.empty());
}

OVERLAY_TEST(TroubledOutputReadsInTheWarningTone)
{
	std::optional<dock::Section> section = dock::streams_section("Multistream & Vertical", three_outputs());

	CHECK(section.has_value() && section->body[0].lines[2].tone == dock::Tone::Bad);
	CHECK(section.has_value() && section->body[0].lines[0].tone == dock::Tone::Plain);
}

OVERLAY_TEST(OwnPlanAddsOnceThenUpdates)
{
	dock::Section section =
		dock::streams_section("Multistream & Vertical", three_outputs()).value_or(dock::Section());

	CHECK(dock::own_plan(section, true).change == dock::Change::Add);
	CHECK(dock::own_plan(section, false).change == dock::Change::Update);
	CHECK(dock::own_plan(section, false).body.size() == 1);
}
