/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "dock_diff.hpp"

#include <algorithm>
#include <map>

namespace overlay::dock {

namespace {

/* Where — элемент старой секции и в какой части он стоял. */
struct Where {
	const Element *element;
	bool head;
};

std::map<std::string, Where> elements_of(const Section &section)
{
	std::map<std::string, Where> found;

	for (const Element &element : section.head) {
		found[element.id] = {&element, true};
	}

	for (const Element &element : section.body) {
		found[element.id] = {&element, false};
	}

	return found;
}

Change element_change(const std::map<std::string, Where> &old, const Element &element, bool head)
{
	auto found = old.find(element.id);

	if (found == old.end()) {
		return Change::Add;
	}

	const Element &before = *found->second.element;

	if (before.kind != element.kind || found->second.head != head) {
		return Change::Replace;
	}

	return before.print == element.print ? Change::Keep : Change::Update;
}

/* kept_order — id элементов части, которые остаются на своих виджетах, по порядку. */
std::vector<std::string> kept_order(const std::vector<Element> &elements, const std::vector<ElementPlan> &plans)
{
	std::vector<std::string> ids;

	for (size_t i = 0; i < elements.size(); i++) {
		if (plans[i].change != Change::Add && plans[i].change != Change::Replace) {
			ids.push_back(elements[i].id);
		}
	}

	return ids;
}

/* same_order — старые элементы, что остались, стоят в том же порядке. */
bool same_order(const std::vector<Element> &before, const std::vector<Element> &after,
		const std::vector<ElementPlan> &plans)
{
	std::vector<std::string> kept = kept_order(after, plans);
	std::vector<std::string> old_order;

	for (const Element &element : before) {
		if (std::find(kept.begin(), kept.end(), element.id) != kept.end()) {
			old_order.push_back(element.id);
		}
	}

	return old_order == kept;
}

std::vector<ElementPlan> plan_part(const std::map<std::string, Where> &old, const std::vector<Element> &part, bool head)
{
	std::vector<ElementPlan> plans;

	for (const Element &element : part) {
		plans.push_back({element.id, element_change(old, element, head)});
	}

	return plans;
}

SectionPlan plan_section(const Section *before, const Section &after)
{
	SectionPlan plan;
	std::map<std::string, Where> old = before == nullptr ? std::map<std::string, Where>() : elements_of(*before);

	plan.id = after.id;
	plan.head = plan_part(old, after.head, true);
	plan.body = plan_part(old, after.body, false);

	if (before == nullptr) {
		plan.change = Change::Add;

		return plan;
	}

	bool same_words = before->title == after.title && before->summary == after.summary &&
			  before->unknown == after.unknown;

	plan.change = same_words ? Change::Keep : Change::Update;
	plan.reorder = !same_order(before->head, after.head, plan.head) ||
		       !same_order(before->body, after.body, plan.body);

	std::map<std::string, Where> now = elements_of(after);

	for (const auto &entry : old) {
		if (now.find(entry.first) == now.end()) {
			plan.removed.push_back(entry.first);
		}
	}

	return plan;
}

template<typename Item> const Item *by_id(const std::vector<Item> &items, const std::string &id)
{
	auto found = std::find_if(items.begin(), items.end(), [&id](const Item &item) { return item.id == id; });

	return found == items.end() ? nullptr : &*found;
}

template<typename Item> std::vector<std::string> gone(const std::vector<Item> &before, const std::vector<Item> &after)
{
	std::vector<std::string> ids;

	for (const Item &item : before) {
		if (by_id(after, item.id) == nullptr) {
			ids.push_back(item.id);
		}
	}

	return ids;
}

template<typename Item> bool kept_in_order(const std::vector<Item> &before, const std::vector<Item> &after)
{
	std::vector<std::string> old_order;
	std::vector<std::string> new_order;

	for (const Item &item : before) {
		if (by_id(after, item.id) != nullptr) {
			old_order.push_back(item.id);
		}
	}

	for (const Item &item : after) {
		if (by_id(before, item.id) != nullptr) {
			new_order.push_back(item.id);
		}
	}

	return old_order == new_order;
}

DockPlan plan_dock(const Dock *before, const Dock &after)
{
	DockPlan plan;

	plan.id = after.id;

	for (const Section &section : after.sections) {
		const Section *old = before == nullptr ? nullptr : by_id(before->sections, section.id);

		plan.sections.push_back(plan_section(old, section));
	}

	if (before == nullptr) {
		plan.change = Change::Add;

		return plan;
	}

	plan.change = before->title == after.title ? Change::Keep : Change::Update;
	plan.removed = gone(before->sections, after.sections);
	plan.reorder = !kept_in_order(before->sections, after.sections);

	return plan;
}

} // namespace

ViewPlan diff_views(const View &before, const View &after)
{
	ViewPlan plan;

	for (const Dock &dock : after.docks) {
		plan.docks.push_back(plan_dock(by_id(before.docks, dock.id), dock));
	}

	plan.removed = gone(before.docks, after.docks);

	return plan;
}

Change widget_change(Change planned, bool has_widget)
{
	if (!has_widget) {
		return Change::Add;
	}

	return planned == Change::Add ? Change::Replace : planned;
}

} // namespace overlay::dock
