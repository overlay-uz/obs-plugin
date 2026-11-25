/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "dock_read.hpp"

#include "testing.hpp"

namespace {

using nlohmann::json;

/* problem_of — беда, с которой читается элемент; пусто — прочитан. */
std::string problem_of(const json &item)
{
	overlay::dock::Reader reader;

	overlay::dock::read_element(item, reader);

	return reader.problem;
}

/* listed — список из `count` копий `item`; к `id` копии приписан её номер. */
json listed(size_t count, const json &item)
{
	json list = json::array();

	for (size_t i = 0; i < count; i++) {
		json copy = item;

		if (copy.is_object() && copy.contains("id")) {
			copy["id"] = copy["id"].get<std::string>() + std::to_string(i);
		}

		list.push_back(copy);
	}

	return list;
}

json buttons_of(size_t count)
{
	return listed(count, {
				     {"id", "b"},
				     {"label", "go"},
			     });
}

json element_of(const char *kind, const char *field, const json &list)
{
	return {
		{"id", "a.b"},
		{"kind", kind},
		{field, list},
	};
}

json list_of_rows(size_t count)
{
	return element_of("list", "rows",
			  listed(count, {
						{"id", "r"},
						{"name", "row"},
					}));
}

json cards_of(size_t count)
{
	return element_of("cards", "items",
			  listed(count, {
						{"id", "c"},
						{"title", "card"},
					}));
}

json text_of_lines(size_t count)
{
	return element_of("text", "lines", listed(count, {{"text", "line"}}));
}

json status_of_links(size_t count)
{
	return element_of("status", "links",
			  listed(count, {
						{"name", "link"},
						{"state", "up"},
					}));
}

json card_with_buttons(size_t count)
{
	json card = {
		{"id", "c0"},
		{"title", "card"},
		{"buttons", buttons_of(count)},
	};

	return element_of("cards", "items", json::array({card}));
}

json button_with_fields(size_t count)
{
	json button = {
		{"id", "b0"},
		{"label", "go"},
		{"with", listed(count, "f")},
	};

	return element_of("buttons", "items", json::array({button}));
}

} // namespace

OVERLAY_TEST(ElementOfUnknownKindIsNotRead)
{
	overlay::dock::Reader reader;
	json item = {
		{"id", "sound.gauge"},
		{"kind", "gauge"},
	};

	CHECK(!overlay::dock::read_element(item, reader).has_value());
	CHECK(reader.problem.empty());
}

OVERLAY_TEST(MeterOfTheMicIsReadWithItsLabel)
{
	overlay::dock::Reader reader;
	json item = {
		{"id", "sound.mic.meter"},
		{"kind", "meter"},
		{"label", "mic level"},
		{"source", "mic"},
	};

	std::optional<overlay::dock::Element> element = overlay::dock::read_element(item, reader);

	CHECK(element.has_value() && element->kind == overlay::dock::Kind::Meter);
	CHECK(element.has_value() && element->label == "mic level");
	CHECK(reader.problem.empty());
}

OVERLAY_TEST(MeterOfAnotherSourceIsNotRead)
{
	overlay::dock::Reader reader;
	json item = {
		{"id", "sound.mic.meter"},
		{"kind", "meter"},
		{"label", "level"},
		{"source", "desktop"},
	};

	CHECK(!overlay::dock::read_element(item, reader).has_value());
	CHECK(reader.problem.empty());
}

OVERLAY_TEST(MeterWithALongLabelIsAProblem)
{
	overlay::dock::Reader reader;
	json item = {
		{"id", "sound.mic.meter"},
		{"kind", "meter"},
		{"label", std::string(41, 'x')},
		{"source", "mic"},
	};

	overlay::dock::read_element(item, reader);

	CHECK(!reader.problem.empty());
}

OVERLAY_TEST(UnknownToneIsPlain)
{
	overlay::dock::Reader reader;
	json item = {
		{"id", "a.b"},
		{"kind", "alarm"},
		{"text", "x"},
		{"tone", "purple"},
	};

	std::optional<overlay::dock::Element> element = overlay::dock::read_element(item, reader);

	CHECK(element.has_value() && element->tone == overlay::dock::Tone::Plain);
}

OVERLAY_TEST(TextThatIsNotAStringIsAProblem)
{
	overlay::dock::Reader reader;
	json item = {{"text", 5}};

	CHECK(overlay::dock::read_text({item, "text", 10}, reader).empty());
	CHECK(reader.problem == "text is not a string");
}

OVERLAY_TEST(FirstProblemIsKept)
{
	overlay::dock::Reader reader;

	reader.fail("first");
	reader.fail("second");

	CHECK(reader.problem == "first");
}

OVERLAY_TEST(PrintCarriesTheElementAsJson)
{
	overlay::dock::Reader reader;
	json item = {
		{"id", "a.b"},
		{"kind", "text"},
		{"lines", json::array()},
	};

	std::optional<overlay::dock::Element> element = overlay::dock::read_element(item, reader);

	CHECK(element.has_value() && json::parse(element->print) == item);
}

OVERLAY_TEST(ListUpToItsRowCapIsRead)
{
	CHECK(problem_of(list_of_rows(overlay::dock::ROWS_LIMIT)).empty());
}

OVERLAY_TEST(ListOverItsRowCapIsAProblem)
{
	CHECK(problem_of(list_of_rows(overlay::dock::ROWS_LIMIT + 1)) == "the rows list is over 64");
}

OVERLAY_TEST(CardsUpToTheirCapAreRead)
{
	CHECK(problem_of(cards_of(overlay::dock::CARDS_LIMIT)).empty());
}

OVERLAY_TEST(CardsOverTheirCapAreAProblem)
{
	CHECK(problem_of(cards_of(overlay::dock::CARDS_LIMIT + 1)) == "the items list is over 32");
}

OVERLAY_TEST(TextUpToItsLineCapIsRead)
{
	CHECK(problem_of(text_of_lines(overlay::dock::LINES_LIMIT)).empty());
}

OVERLAY_TEST(TextOverItsLineCapIsAProblem)
{
	CHECK(problem_of(text_of_lines(overlay::dock::LINES_LIMIT + 1)) == "the lines list is over 32");
}

OVERLAY_TEST(ButtonsUpToTheirCapAreRead)
{
	CHECK(problem_of(element_of("buttons", "items", buttons_of(overlay::dock::BUTTONS_LIMIT))).empty());
}

OVERLAY_TEST(ButtonsOverTheirCapAreAProblem)
{
	json element = element_of("buttons", "items", buttons_of(overlay::dock::BUTTONS_LIMIT + 1));

	CHECK(problem_of(element) == "the items list is over 64");
}

OVERLAY_TEST(CardUpToItsButtonCapIsRead)
{
	CHECK(problem_of(card_with_buttons(overlay::dock::BUTTONS_LIMIT)).empty());
}

OVERLAY_TEST(CardOverItsButtonCapIsAProblem)
{
	CHECK(problem_of(card_with_buttons(overlay::dock::BUTTONS_LIMIT + 1)) == "the buttons list is over 64");
}

OVERLAY_TEST(StatusUpToItsLinkCapIsRead)
{
	CHECK(problem_of(status_of_links(overlay::dock::LINKS_LIMIT)).empty());
}

OVERLAY_TEST(StatusOverItsLinkCapIsAProblem)
{
	CHECK(problem_of(status_of_links(overlay::dock::LINKS_LIMIT + 1)) == "the links list is over 16");
}

OVERLAY_TEST(ButtonUpToItsFieldCapIsRead)
{
	CHECK(problem_of(button_with_fields(overlay::dock::WITH_LIMIT)).empty());
}

OVERLAY_TEST(ButtonOverItsFieldCapIsAProblem)
{
	CHECK(problem_of(button_with_fields(overlay::dock::WITH_LIMIT + 1)) == "the with list is over 16");
}

OVERLAY_TEST(ListOverItsCapReadsNoRow)
{
	overlay::dock::Reader reader;

	std::optional<overlay::dock::Element> element =
		overlay::dock::read_element(list_of_rows(overlay::dock::ROWS_LIMIT + 1), reader);

	CHECK(element.has_value() && element->rows.empty());
}
