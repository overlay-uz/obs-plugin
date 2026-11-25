/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "theme_text.hpp"

namespace overlay::dock {

namespace {

std::string points(int tenths)
{
	std::string text = std::to_string(tenths / 10);

	if (tenths % 10 != 0) {
		text += "." + std::to_string(tenths % 10);
	}

	return text + "pt";
}

std::string rule(const ThemeText &text)
{
	std::string body = "font-size: " + points(text.yami_scale_tenths * YAMI_FONT_SCALE) + ";";

	if (text.bold) {
		body += " font-weight: bold;";
	}

	return "QLabel[class~=\"" + text.name + "\"] { " + body + " }\n";
}

} // namespace

/* theme_texts — строки списаны с `.text-*` и `--font_*` Yami.obt и `.text-*` System.obt, OBS 32.0.4. */
const std::vector<ThemeText> &theme_texts()
{
	static const std::vector<ThemeText> texts = {
		{"text-title", 11, "", true},       // --font_large: 1.1pt × шрифт
		{"text-heading", 25, "36px", true}, // --font_heading: 2.5pt × шрифт
		{"text-large", 11, "16px", false},  // --font_large
		{"text-bright", 0, "", false},      // только цвет
		{"text-muted", 0, "", false},       // только цвет
		{"text-warning", 0, "", false},     // только цвет
		{"text-danger", 0, "", false},      // только цвет
		{"text-success", 0, "", false},     // только цвет
		{"button-primary", 0, "", false},   // только цвет
	};

	return texts;
}

bool keeps_base_size(const std::string &name)
{
	for (const ThemeText &text : theme_texts()) {
		if (text.name == name) {
			return text.yami_scale_tenths == 0 && text.system_size.empty();
		}
	}

	return false;
}

std::string yami_text_rules()
{
	std::string rules;

	for (const ThemeText &text : theme_texts()) {
		if (text.yami_scale_tenths > 0) {
			rules += rule(text);
		}
	}

	return rules;
}

} // namespace overlay::dock
