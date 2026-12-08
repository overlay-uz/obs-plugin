/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "room_links.hpp"

#include <vector>

namespace overlay {

namespace {

/* IngestHost — домен приёма площадки: сам домен и любой его поддомен. */
struct IngestHost {
	std::string domain;
	stream::Platform platform;
};

/* INGEST_HOSTS — хосты приёма из `plugins/rtmp-services/data/services.json` OBS; список только здесь. */
const std::vector<IngestHost> INGEST_HOSTS = {
	{"youtube.com", stream::Platform::YouTube},
	{"twitch.tv", stream::Platform::Twitch},
	{"contribute.live-video.net", stream::Platform::Twitch},
	{"global-contribute.live-video.net", stream::Platform::Twitch},
};

bool link_of(const nlohmann::json &given, const char *name)
{
	auto field = given.is_object() ? given.find(name) : given.end();

	return given.is_object() && field != given.end() && field->is_boolean() && field->get<bool>();
}

bool under(const std::string &host, const std::string &domain)
{
	if (host == domain) {
		return true;
	}

	bool longer = host.size() > domain.size();

	return longer && host.compare(host.size() - domain.size(), domain.size(), domain) == 0 &&
	       host[host.size() - domain.size() - 1] == '.';
}

bool starts_with(const std::string &text, const char *head)
{
	return text.rfind(head, 0) == 0;
}

/* dashboard_path — путь страницы панели: «Подключения», карточка дока на них или вертикаль «Раскладок». */
const char *dashboard_path(DashboardPage page)
{
	switch (page) {
	case DashboardPage::Dock:
		return "/dashboard/connections/#dock";
	case DashboardPage::VerticalLayouts:
		return "/dashboard/layouts/#vertical";
	case DashboardPage::Connections:
		break;
	}

	return "/dashboard/connections/";
}

} // namespace

RoomLinks read_room_links(const nlohmann::json &given)
{
	RoomLinks links;

	links.twitch = link_of(given, "twitch");
	links.youtube = link_of(given, "youtube");

	return links;
}

nlohmann::json room_links_json(const RoomLinks &links)
{
	return {
		{"twitch", links.twitch},
		{"youtube", links.youtube},
	};
}

std::optional<stream::Platform> ingest_platform(const std::string &url)
{
	std::string host = stream::host_of(url);

	for (const IngestHost &known : INGEST_HOSTS) {
		if (!host.empty() && under(host, known.domain)) {
			return known.platform;
		}
	}

	return std::nullopt;
}

std::optional<stream::Platform> needed_link(stream::Platform platform, const std::string &url)
{
	if (platform == stream::Platform::Custom) {
		return ingest_platform(url);
	}

	return platform;
}

std::optional<stream::Platform> missing_link(stream::Platform platform, const std::string &url, const RoomLinks &links)
{
	std::optional<stream::Platform> needed = needed_link(platform, url);
	bool linked = (needed == stream::Platform::YouTube && links.youtube) ||
		      (needed == stream::Platform::Twitch && links.twitch);

	if (!needed.has_value() || linked) {
		return std::nullopt;
	}

	return needed;
}

std::optional<stream::Platform> live_unlinked(const std::vector<local::Row> &rows)
{
	for (const local::Row &row : rows) {
		if (row.live.running && row.live.unlinked) {
			return needed_link(row.target.platform, row.target.url);
		}
	}

	return std::nullopt;
}

std::string dashboard_url(const std::string &server, DashboardPage page)
{
	bool secure = starts_with(server, "wss://");
	bool plain = starts_with(server, "ws://");

	if (!secure && !plain) {
		return "";
	}

	std::string rest = server.substr(secure ? 6 : 5);
	std::string authority = rest.substr(0, rest.find('/'));
	bool clean = !authority.empty() && authority.find_first_of("@\\?# ") == std::string::npos;
	if (!clean) {
		return "";
	}

	return std::string(secure ? "https://" : "http://") + authority + dashboard_path(page);
}

} // namespace overlay
