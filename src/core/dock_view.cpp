/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "dock_view.hpp"

#include <algorithm>
#include <set>

#include <nlohmann/json.hpp>

#include "dock_read.hpp"
#include "frame.hpp"

namespace overlay::dock {

namespace {

using nlohmann::json;

/* Part — список элементов вида и куда класть прочитанные. */
struct Part {
	const json &list;
	std::vector<Element> &elements;
	Section &section;
};

void read_elements(const Part &part, Reader &reader)
{
	for (const json &item : part.list) {
		if (!item.is_object()) {
			reader.fail("an element is not an object");

			continue;
		}

		std::optional<Element> element = read_element(item, reader);

		if (!element.has_value()) {
			part.section.unknown++;

			continue;
		}

		part.elements.push_back(*element);
	}
}

Section read_section(const json &item, Reader &reader)
{
	Section section;

	if (!item.is_object()) {
		reader.fail("a section is not an object");

		return section;
	}

	section.id = read_id(item, reader);
	section.title = read_text({item, "title", LABEL_LIMIT}, reader);
	section.open = !item.contains("open") || read_flag(item, "open");
	section.summary = read_text({item, "summary", TEXT_LIMIT}, reader);

	const json &head = read_list(item, "head", reader);
	const json &body = read_list(item, "body", reader);

	if (head.size() + body.size() > ELEMENTS_LIMIT) {
		reader.fail("a section has more than 24 elements");

		return section;
	}

	read_elements({head, section.head, section}, reader);
	read_elements({body, section.body, section}, reader);

	return section;
}

Dock read_dock(const json &item, Reader &reader)
{
	Dock dock;

	if (!item.is_object()) {
		reader.fail("a dock is not an object");

		return dock;
	}

	dock.id = read_id(item, reader);
	dock.title = read_text({item, "title", LABEL_LIMIT}, reader);
	dock.show = read_flag(item, "show");

	const json &sections = read_list(item, "sections", reader);

	if (sections.size() > SECTIONS_LIMIT) {
		reader.fail("a dock has more than 12 sections");

		return dock;
	}

	for (const json &section : sections) {
		dock.sections.push_back(read_section(section, reader));
	}

	return dock;
}

void read_head(const json &data, View &view, Reader &reader)
{
	auto life = data.find("life");

	if (life == data.end() || !(life->is_number_integer() || life->is_string())) {
		reader.fail("life is missing");
	} else {
		view.life = life->dump();
	}

	std::optional<long long> rev = read_whole(data, "rev", reader);
	std::optional<long long> at = read_whole(data, "at", reader);

	if (!rev.has_value() || !at.has_value()) {
		reader.fail("rev or at is missing");
	}

	view.rev = rev.value_or(0);
	view.at = at.value_or(0);
	view.lang = read_text({data, "lang", LABEL_LIMIT}, reader);
}

bool has_button(const std::vector<Button> &buttons, const std::string &id)
{
	return std::any_of(buttons.begin(), buttons.end(), [&id](const Button &button) { return button.id == id; });
}

/* holds — элемент сам с этим id или несёт кнопку с ним. */
bool holds(const Element &element, const std::string &id)
{
	if (element.id == id || has_button(element.buttons, id)) {
		return true;
	}

	bool in_rows = std::any_of(element.rows.begin(), element.rows.end(),
				   [&id](const Row &row) { return row.button.has_value() && row.button->id == id; });
	bool in_cards = std::any_of(element.cards.begin(), element.cards.end(),
				    [&id](const Card &card) { return has_button(card.buttons, id); });

	return in_rows || in_cards;
}

bool section_holds(const Section &section, const std::string &id)
{
	auto match = [&id](const Element &element) {
		return holds(element, id);
	};

	return std::any_of(section.head.begin(), section.head.end(), match) ||
	       std::any_of(section.body.begin(), section.body.end(), match);
}

bool is_start_byte(unsigned char symbol)
{
	return (symbol & 0xC0) != 0x80;
}

/* IdSet — id, уже встреченные в своём круге: повтор — беда. */
struct IdSet {
	std::set<std::string> seen;
	bool repeated = false;

	void add(const std::string &id) { repeated = !seen.insert(id).second || repeated; }
};

/* buttons_repeat — в одном наборе кнопок (элемент `buttons`, строка, карточка) id повторяется. */
bool buttons_repeat(const std::vector<Button> &buttons)
{
	IdSet own;

	for (const Button &button : buttons) {
		own.add(button.id);
	}

	return own.repeated;
}

/*
 * inside_repeats — внутри элемента повтор: строки одного списка, карточки одних карточек или
 * кнопки одного набора.
 *
 * Заметки:
 * - Кнопки повторяются от карточки к карточке и от строки к строке («В эфир» у каждого доната):
 *   нажатие называет пару кнопки и `arg`, а у каждой карточки свой набор кнопок в Qt (`ButtonSet`).
 */
bool inside_repeats(const Element &element)
{
	IdSet rows;
	IdSet cards;
	bool buttons = buttons_repeat(element.buttons);

	for (const Row &row : element.rows) {
		rows.add(row.id);
	}

	for (const Card &card : element.cards) {
		cards.add(card.id);
		buttons = buttons || buttons_repeat(card.buttons);
	}

	return rows.repeated || cards.repeated || buttons;
}

/* repeated_ids — в виде повтор: дока, секции, элемента (на весь вид) или чего-то внутри элемента. */
bool repeated_ids(const View &view)
{
	IdSet docks;
	IdSet sections;
	IdSet elements;
	bool inside = false;

	for (const Dock &dock : view.docks) {
		docks.add(dock.id);

		for (const Section &section : dock.sections) {
			sections.add(section.id);

			for (const std::vector<Element> *part : {&section.head, &section.body}) {
				for (const Element &element : *part) {
					elements.add(element.id);
					inside = inside || inside_repeats(element);
				}
			}
		}
	}

	return docks.repeated || sections.repeated || elements.repeated || inside;
}

} // namespace

ViewRead parse_view(const std::string &data)
{
	ViewRead read;
	Reader reader;

	if (data.size() > VIEW_BYTES_LIMIT) {
		read.problem = "the view is over 64 KiB";

		return read;
	}

	if (json_depth(data) > VIEW_DEPTH_LIMIT) {
		read.problem = "the view nests too deep";

		return read;
	}

	json parsed = json::parse(data, nullptr, false, false);

	if (!parsed.is_object()) {
		read.problem = "the view is not a JSON object";

		return read;
	}

	read_head(parsed, read.view, reader);

	const json &docks = read_list(parsed, "docks", reader);

	if (docks.size() > DOCKS_LIMIT) {
		reader.fail("the view has more than 12 docks");
	} else {
		for (const json &dock : docks) {
			read.view.docks.push_back(read_dock(dock, reader));
		}
	}

	if (reader.problem.empty() && repeated_ids(read.view)) {
		reader.fail("an id repeats in the view");
	}

	read.problem = reader.problem;

	return read;
}

/*
 * plain_text — убрать то, что ломает строку на экране.
 *
 * Заметки:
 * - Уходят управляющие C0 и C1, DEL и знаки U+202A–U+202E, которые переворачивают строку;
 *   изоляторы U+2066–U+2069 остаются: сервер обрамляет ими имена зрителей (`isolate()`).
 */
std::string plain_text(const std::string &text)
{
	std::string clean;

	for (size_t i = 0; i < text.size(); i++) {
		unsigned char symbol = static_cast<unsigned char>(text[i]);
		bool c0 = symbol < 0x20 || symbol == 0x7F;
		bool c1 = symbol == 0xC2 && i + 1 < text.size() && static_cast<unsigned char>(text[i + 1]) < 0xA0;
		bool flip = symbol == 0xE2 && i + 2 < text.size() && text[i + 1] == '\x80' &&
			    static_cast<unsigned char>(text[i + 2]) >= 0xAA &&
			    static_cast<unsigned char>(text[i + 2]) <= 0xAE;

		if (c0) {
			clean.push_back(' ');

			continue;
		}

		if (c1 || flip) {
			i += c1 ? 1 : 2;

			continue;
		}

		clean.push_back(text[i]);
	}

	return clean;
}

size_t text_length(const std::string &text)
{
	return static_cast<size_t>(std::count_if(text.begin(), text.end(), [](char symbol) {
		return is_start_byte(static_cast<unsigned char>(symbol));
	}));
}

std::string button_text(const std::string &label)
{
	std::string text;

	for (char symbol : label) {
		text.push_back(symbol);

		if (symbol == '&') {
			text.push_back('&');
		}
	}

	return text;
}

bool is_element_id(const std::string &id)
{
	if (id.empty() || id.size() > ID_LIMIT) {
		return false;
	}

	return std::all_of(id.begin(), id.end(), [](char symbol) {
		return (symbol >= 'a' && symbol <= 'z') || (symbol >= '0' && symbol <= '9') || symbol == '.' ||
		       symbol == '-';
	});
}

std::optional<Place> place_of(const View &view, const std::string &id)
{
	for (const Dock &dock : view.docks) {
		for (const Section &section : dock.sections) {
			if (section_holds(section, id)) {
				return Place{dock.id, section.id};
			}
		}
	}

	return std::nullopt;
}

const std::vector<std::string> &kind_names()
{
	static const std::vector<std::string> names = {
		"status", "alarm", "text", "buttons", "toggle", "number", "slider", "list", "cards", "meter",
	};

	return names;
}

} // namespace overlay::dock
