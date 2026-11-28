/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "local_targets.hpp"

#include <algorithm>
#include <cctype>

namespace overlay::local {

namespace {

/* ends_with — хост кончается доменом: сам домен или его поддомен. */
bool ends_with(const std::string &host, const std::string &domain)
{
	return host == domain ||
	       (host.size() > domain.size() && host.compare(host.size() - domain.size(), domain.size(), domain) == 0 &&
		host[host.size() - domain.size() - 1] == '.');
}

/* server_host — хост адреса сервера любой схемы, в нижнем регистре. */
std::string server_host(const std::string &url)
{
	size_t start = url.find("://");

	if (start == std::string::npos) {
		return "";
	}

	size_t end = url.find_first_of(":/?#", start + 3);
	std::string host = url.substr(start + 3, end == std::string::npos ? std::string::npos : end - start - 3);

	std::transform(host.begin(), host.end(), host.begin(),
		       [](unsigned char symbol) { return static_cast<char>(std::tolower(symbol)); });

	return host;
}

} // namespace

const char *main_word(MainKind main)
{
	switch (main) {
	case MainKind::Twitch:
		return "twitch";
	case MainKind::YouTube:
		return "youtube";
	case MainKind::Custom:
		break;
	}

	return "custom";
}

MainKind main_kind_of(const ServiceFacts &service)
{
	std::string host = server_host(service.server);

	if (service.name == "Twitch" || ends_with(host, "twitch.tv") || ends_with(host, "live-video.net")) {
		return MainKind::Twitch;
	}

	bool youtube_name = service.name.find("YouTube") != std::string::npos;

	return youtube_name || ends_with(host, "youtube.com") ? MainKind::YouTube : MainKind::Custom;
}

std::vector<stream::Platform> offered_platforms(MainKind main)
{
	std::vector<stream::Platform> platforms;

	if (main != MainKind::YouTube) {
		platforms.push_back(stream::Platform::YouTube);
	}

	if (main != MainKind::Twitch) {
		platforms.push_back(stream::Platform::Twitch);
	}

	platforms.push_back(stream::Platform::Custom);

	return platforms;
}

bool is_main_target(const StoredTarget &target, MainKind main)
{
	bool horizontal = target.canvas == stream::Canvas::Main;
	bool twitch = main == MainKind::Twitch && target.platform == stream::Platform::Twitch;
	bool youtube = main == MainKind::YouTube && target.platform == stream::Platform::YouTube;

	return horizontal && (twitch || youtube);
}

std::vector<SectionRow> section_rows(const MainLine &main, const std::vector<Row> &rows, bool dual_format)
{
	std::vector<SectionRow> section;

	if (!main.live) {
		return section;
	}

	SectionRow first;

	first.name = main.name;
	first.main = true;
	first.state = "live";
	first.kbps = main.kbps;
	section.push_back(first);

	for (const Row &row : rows) {
		std::string state = wire_state(row.target, row.live);
		bool shown = state == "live" || state == "reconnecting" || state == "failed";

		if (!shown) {
			continue;
		}

		SectionRow line;

		line.name = stream::shown_name(target_of(row.target, ""));
		line.vertical = row.target.canvas == stream::Canvas::Vertical;
		line.state = state;
		line.kbps = state == "live" ? row.live.kbps : -1;
		line.code = code_word(row.live.code);
		line.trouble = state != "live";
		section.push_back(line);
	}

	if (dual_format) {
		SectionRow dual;

		dual.name = "Twitch";
		dual.vertical = true;
		dual.dual = true;
		dual.state = "live";
		section.push_back(dual);
	}

	return section;
}

std::string mbps_text(int kbps)
{
	int tenths = (kbps + 50) / 100;

	return std::to_string(tenths / 10) + "." + std::to_string(tenths % 10);
}

} // namespace overlay::local
