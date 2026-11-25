/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "dock_read.hpp"

#include <map>
#include <string>

namespace overlay::dock {

namespace {

using nlohmann::json;

const size_t COLUMNS_LIMIT = 4;
const size_t LIST_COLUMNS_LIMIT = 2;
const size_t SLIDER_TOP = 100;

/* read_capped — поле-список не длиннее `limit`; длиннее — беда и пустой список: его не обходят. */
const json &read_capped(const Field &field, Reader &reader)
{
	static const json empty = json::array();
	const json &list = read_list(field.object, field.name, reader);

	if (list.size() > field.limit) {
		reader.fail(std::string("the ") + field.name + " list is over " + std::to_string(field.limit));

		return empty;
	}

	return list;
}

Tone tone_of(const json &object, const char *name)
{
	static const std::map<std::string, Tone> tones = {
		{"muted", Tone::Muted}, {"good", Tone::Good},     {"warn", Tone::Warn},
		{"bad", Tone::Bad},     {"danger", Tone::Danger},
	};
	auto found = object.find(name);

	if (found == object.end() || !found->is_string()) {
		return Tone::Plain;
	}

	auto tone = tones.find(found->get<std::string>());

	return tone == tones.end() ? Tone::Plain : tone->second;
}

Mark mark_of(const json &object, const char *name)
{
	auto found = object.find(name);
	std::string word = found != object.end() && found->is_string() ? found->get<std::string>() : "";

	if (word == "up") {
		return Mark::Up;
	}

	return word == "down" ? Mark::Down : Mark::Off;
}

Button read_button(const json &item, Reader &reader)
{
	Button button;

	if (!item.is_object()) {
		reader.fail("a button is not an object");

		return button;
	}

	button.id = read_id(item, reader);
	button.label = read_text({item, "label", LABEL_LIMIT}, reader);
	button.tone = tone_of(item, "tone");
	button.active = read_flag(item, "active");
	button.disabled = read_flag(item, "disabled");
	button.confirm = item.value("confirm", json()).is_string() && item["confirm"] == "second";
	button.arg = read_text({item, "arg", TEXT_LIMIT}, reader);

	for (const json &id : read_capped({item, "with", WITH_LIMIT}, reader)) {
		if (!id.is_string() || !is_element_id(id.get<std::string>())) {
			reader.fail("with names no element");

			continue;
		}

		button.with.push_back(id.get<std::string>());
	}

	return button;
}

std::vector<Button> read_buttons(const json &object, const char *name, Reader &reader)
{
	std::vector<Button> buttons;

	for (const json &item : read_capped({object, name, BUTTONS_LIMIT}, reader)) {
		buttons.push_back(read_button(item, reader));
	}

	return buttons;
}

void read_status(const json &data, Element &element, Reader &reader)
{
	auto live = data.find("live");

	if (live != data.end() && live->is_object()) {
		element.live_since = read_whole(*live, "since", reader);
	}

	for (const json &item : read_capped({data, "links", LINKS_LIMIT}, reader)) {
		if (!item.is_object()) {
			reader.fail("a link is not an object");

			continue;
		}

		element.links.push_back({read_text({item, "name", LABEL_LIMIT}, reader), mark_of(item, "state")});
	}
}

void read_lines(const json &data, Element &element, Reader &reader)
{
	for (const json &item : read_capped({data, "lines", LINES_LIMIT}, reader)) {
		if (!item.is_object()) {
			reader.fail("a line is not an object");

			continue;
		}

		Line line;

		line.text = read_text({item, "text", TEXT_LIMIT}, reader);
		line.tone = tone_of(item, "tone");
		line.until = read_whole(item, "until", reader);
		line.since = read_whole(item, "since", reader);
		element.lines.push_back(line);
	}
}

void read_columns(const json &data, Element &element, size_t limit, Reader &reader)
{
	std::optional<long long> columns = read_whole(data, "columns", reader);

	element.columns = static_cast<int>(columns.value_or(1));

	if (element.columns < 1 || static_cast<size_t>(element.columns) > limit) {
		reader.fail("columns are out of range");
	}
}

void read_number(const json &data, Element &element, Reader &reader)
{
	element.label = read_text({data, "label", LABEL_LIMIT}, reader);
	element.unit = read_text({data, "unit", LABEL_LIMIT}, reader);
	element.placeholder = read_text({data, "placeholder", LABEL_LIMIT}, reader);
	element.value = read_whole(data, "value", reader);
	element.min = read_whole(data, "min", reader).value_or(0);
	element.max = read_whole(data, "max", reader).value_or(0);

	bool inside = !element.value.has_value() || (*element.value >= element.min && *element.value <= element.max);

	if (element.min > element.max || !inside) {
		reader.fail("a number is out of its range");
	}
}

void read_slider(const json &data, Element &element, Reader &reader)
{
	element.label = read_text({data, "label", LABEL_LIMIT}, reader);
	element.value = read_whole(data, "value", reader).value_or(0);

	if (*element.value < 0 || *element.value > static_cast<long long>(SLIDER_TOP)) {
		reader.fail("a slider is out of 0..100");
	}
}

void read_rows(const json &data, Element &element, Reader &reader)
{
	read_columns(data, element, LIST_COLUMNS_LIMIT, reader);

	for (const json &item : read_capped({data, "rows", ROWS_LIMIT}, reader)) {
		if (!item.is_object()) {
			reader.fail("a row is not an object");

			continue;
		}

		Row row;

		row.id = read_id(item, reader);
		row.dot = mark_of(item, "dot");
		row.name = read_text({item, "name", TEXT_LIMIT}, reader);
		row.note = read_text({item, "note", TEXT_LIMIT}, reader);
		row.tone = tone_of(item, "tone");

		if (item.contains("button") && !item["button"].is_null()) {
			row.button = read_button(item["button"], reader);
		}

		element.rows.push_back(row);
	}
}

void read_cards(const json &data, Element &element, Reader &reader)
{
	for (const json &item : read_capped({data, "items", CARDS_LIMIT}, reader)) {
		if (!item.is_object()) {
			reader.fail("a card is not an object");

			continue;
		}

		Card card;

		card.id = read_id(item, reader);
		card.title = read_text({item, "title", TEXT_LIMIT}, reader);
		card.amount = read_text({item, "amount", TEXT_LIMIT}, reader);
		card.source = read_text({item, "source", TEXT_LIMIT}, reader);
		card.text = read_text({item, "text", TEXT_LIMIT}, reader);
		card.buttons = read_buttons(item, "buttons", reader);
		element.cards.push_back(card);
	}
}

void read_toggle(const json &data, Element &element, Reader &reader)
{
	element.label = read_text({data, "label", LABEL_LIMIT}, reader);
	element.on = read_flag(data, "on");
	element.disabled = read_flag(data, "disabled");
	element.local_cues = data.value("local", json()) == "cues";
}

void read_meter(const json &data, Element &element, Reader &reader)
{
	element.label = read_text({data, "label", LABEL_LIMIT}, reader);
}

void read_alarm(const json &data, Element &element, Reader &reader)
{
	element.text = read_text({data, "text", TEXT_LIMIT}, reader);
	element.tone = tone_of(data, "tone");
	element.since = read_whole(data, "since", reader);
}

void read_kind(const json &data, Element &element, Reader &reader)
{
	switch (element.kind) {
	case Kind::Status:
		return read_status(data, element, reader);
	case Kind::Alarm:
		return read_alarm(data, element, reader);
	case Kind::Text:
		return read_lines(data, element, reader);
	case Kind::Buttons:
		read_columns(data, element, COLUMNS_LIMIT, reader);
		element.buttons = read_buttons(data, "items", reader);

		return;
	case Kind::Toggle:
		return read_toggle(data, element, reader);
	case Kind::Number:
		return read_number(data, element, reader);
	case Kind::Slider:
		return read_slider(data, element, reader);
	case Kind::List:
		return read_rows(data, element, reader);
	case Kind::Cards:
		return read_cards(data, element, reader);
	case Kind::Meter:
		return read_meter(data, element, reader);
	}
}

std::optional<Kind> kind_of(const json &item)
{
	static const std::map<std::string, Kind> kinds = {
		{"status", Kind::Status},   {"alarm", Kind::Alarm},   {"text", Kind::Text},
		{"buttons", Kind::Buttons}, {"toggle", Kind::Toggle}, {"number", Kind::Number},
		{"slider", Kind::Slider},   {"list", Kind::List},     {"cards", Kind::Cards},
		{"meter", Kind::Meter},
	};
	auto kind = item.find("kind");

	if (kind == item.end() || !kind->is_string()) {
		return std::nullopt;
	}

	auto found = kinds.find(kind->get<std::string>());

	return found == kinds.end() ? std::nullopt : std::optional<Kind>(found->second);
}

} // namespace

void Reader::fail(const std::string &words)
{
	if (problem.empty()) {
		problem = words;
	}
}

std::string read_text(const Field &field, Reader &reader)
{
	auto found = field.object.find(field.name);

	if (found == field.object.end() || found->is_null()) {
		return "";
	}

	if (!found->is_string()) {
		reader.fail(std::string(field.name) + " is not a string");

		return "";
	}

	std::string text = plain_text(found->get<std::string>());

	if (text_length(text) > field.limit) {
		reader.fail(std::string(field.name) + " is over its length limit");
	}

	return text;
}

std::string read_id(const json &object, Reader &reader)
{
	auto found = object.find("id");

	if (found == object.end() || !found->is_string() || !is_element_id(found->get<std::string>())) {
		reader.fail("an id is not [a-z0-9.-]{1,64}");

		return "";
	}

	return found->get<std::string>();
}

std::optional<long long> read_whole(const json &object, const char *name, Reader &reader)
{
	auto found = object.find(name);

	if (found == object.end() || found->is_null()) {
		return std::nullopt;
	}

	if (!found->is_number_integer()) {
		reader.fail(std::string(name) + " is not a whole number");

		return std::nullopt;
	}

	return found->get<long long>();
}

bool read_flag(const json &object, const char *name)
{
	auto found = object.find(name);

	return found != object.end() && found->is_boolean() && found->get<bool>();
}

const json &read_list(const json &object, const char *name, Reader &reader)
{
	static const json empty = json::array();
	auto found = object.find(name);

	if (found == object.end()) {
		return empty;
	}

	if (!found->is_array()) {
		reader.fail(std::string(name) + " is not a list");

		return empty;
	}

	return *found;
}

std::optional<Element> read_element(const json &item, Reader &reader)
{
	std::optional<Kind> kind = kind_of(item);

	if (!kind.has_value() || (*kind == Kind::Meter && item.value("source", json()) != "mic")) {
		return std::nullopt;
	}

	Element element;

	element.id = read_id(item, reader);
	element.kind = *kind;
	element.print = item.dump(-1, ' ', false, json::error_handler_t::replace);
	read_kind(item, element, reader);

	return element;
}

} // namespace overlay::dock
