/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "dock_own.hpp"

namespace overlay::dock {

std::optional<Section> streams_section(const std::string &title, const std::vector<OwnLine> &lines)
{
	if (lines.empty()) {
		return std::nullopt;
	}

	Element element;
	Section section;

	element.id = std::string(OWN_SECTION) + ".lines";
	element.kind = Kind::Text;

	for (const OwnLine &own : lines) {
		Line line;

		line.text = own.text;
		line.tone = own.trouble ? Tone::Bad : Tone::Plain;
		element.lines.push_back(line);
	}

	section.id = OWN_SECTION;
	section.title = title;
	section.body.push_back(element);

	return section;
}

SectionPlan own_plan(const Section &section, bool first)
{
	SectionPlan plan;

	plan.id = section.id;
	plan.change = first ? Change::Add : Change::Update;

	for (const Element &element : section.body) {
		ElementPlan each;

		each.id = element.id;
		each.change = Change::Update;
		plan.body.push_back(each);
	}

	return plan;
}

} // namespace overlay::dock
