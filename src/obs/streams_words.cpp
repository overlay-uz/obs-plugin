/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "streams_words.hpp"

#include <obs-module.h>

namespace overlay {

namespace {

std::string word(const char *key)
{
	return obs_module_text(key);
}

/* with_arg — слово с `%1` на месте значения. */
std::string with_arg(const char *key, const std::string &value)
{
	std::string text = word(key);
	size_t at = text.find("%1");

	return at == std::string::npos ? text + " " + value : text.replace(at, 2, value);
}

/* head_of — имя и холст строки: основной, двойной формат или выход 16:9 / 9:16. */
std::string head_of(const local::SectionRow &row)
{
	if (row.main) {
		return row.name + " " + word("Streams.Main");
	}

	std::string canvas = row.vertical ? " 9:16" : " 16:9";

	return row.dual ? row.name + canvas + " " + word("Streams.Dual") : row.name + canvas;
}

/* trouble_of — беда словами: переподключение или отказ с кодом OBS. */
std::string trouble_of(const local::SectionRow &row)
{
	if (row.state == "reconnecting") {
		return word("Streams.Reconnecting");
	}

	std::string code = row.code;
	std::string key = "Streams.Code." + code;

	return code.empty() ? word("Streams.Failed") : with_arg("Streams.FailedWith", word(key.c_str()));
}

} // namespace

std::string main_name(local::MainKind main)
{
	switch (main) {
	case local::MainKind::Twitch:
		return "Twitch";
	case local::MainKind::YouTube:
		return "YouTube";
	case local::MainKind::Custom:
		break;
	}

	return word("Streams.MainOther");
}

std::vector<dock::OwnLine> section_lines(const std::vector<local::SectionRow> &rows, int dropped_tenths)
{
	std::vector<dock::OwnLine> lines;

	for (const local::SectionRow &row : rows) {
		dock::OwnLine line;

		line.text = head_of(row);
		line.trouble = row.trouble;

		if (row.kbps >= 0) {
			line.text += " · " + with_arg("Streams.Mbps", local::mbps_text(row.kbps));
		}

		if (row.main && dropped_tenths > 0) {
			std::string share =
				std::to_string(dropped_tenths / 10) + "." + std::to_string(dropped_tenths % 10);

			line.text += " · " + with_arg("Streams.Dropped", share);
		}

		if (row.trouble) {
			line.text += " · " + trouble_of(row);
		}

		lines.push_back(line);
	}

	return lines;
}

dock::OwnLine unlinked_line(stream::Platform platform)
{
	dock::OwnLine line;

	line.text = word(platform == stream::Platform::Twitch ? "Streams.UnlinkedTwitch" : "Streams.UnlinkedYouTube");
	line.trouble = true;

	return line;
}

} // namespace overlay
