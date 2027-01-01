/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "stream_target.hpp"

#include <algorithm>
#include <cctype>

namespace overlay::stream {

namespace {

const size_t HINT_LENGTH = 4;
const size_t HOST_LIMIT = 253;                                           // имя DNS
const std::vector<std::string> YOUTUBE_CODECS = {"h264", "hevc", "av1"}; // «YouTube - RTMPS» в services.json OBS
const std::vector<std::string> CUSTOM_CODECS = {"h264", "hevc", "av1"};  // то, что шлёт rtmp_output OBS

/* Reach — какие хосты берёт строка таблицы приёма. */
enum class Reach {
	Domain,   // сам домен и любой его поддомен
	OneLabel, // ровно одна метка перед доменом: `euc10.contribute.live-video.net`
	Exact,    // только сам хост
};

/* IngestHost — хост приёма площадки и как далеко он тянется. */
struct IngestHost {
	std::string domain;
	Reach reach;
	Platform platform;
};

/*
 * INGEST_HOSTS — хосты приёма YouTube и Twitch; список только здесь.
 *
 * Заметки:
 * - Twitch — только хосты его списка `https://ingest.twitch.tv/ingests`: `ingest.global-contribute.live-video.net`
 *   («Default») и региональные `<pop>.contribute.live-video.net`. Другой `*.global-contribute.live-video.net` —
 *   канал Amazon IVS, так стримит Kick (`rtmps://fa723fc1b171.global-contribute.live-video.net:443/app` в его
 *   справке), и он `custom`.
 */
const std::vector<IngestHost> INGEST_HOSTS = {
	{"youtube.com", Reach::Domain, Platform::YouTube},
	{"twitch.tv", Reach::Domain, Platform::Twitch},
	{"contribute.live-video.net", Reach::OneLabel, Platform::Twitch},
	{"ingest.global-contribute.live-video.net", Reach::Exact, Platform::Twitch},
};

bool key_fits(const std::string &key)
{
	if (key.empty() || key.size() > KEY_LIMIT) {
		return false;
	}

	return std::all_of(key.begin(), key.end(), [](char symbol) { return symbol > 0x20 && symbol < 0x7f; });
}

/* scheme_end — где кончается `rtmp://` или `rtmps://`; другой схемы — 0. */
size_t scheme_end(const std::string &url)
{
	for (const char *scheme : {"rtmp://", "rtmps://"}) {
		std::string prefix = scheme;

		if (url.compare(0, prefix.size(), prefix) == 0) {
			return prefix.size();
		}
	}

	return 0;
}

/* is_host — хост в нижнем регистре: только `[a-z0-9.-]`, первый знак — буква или цифра. */
bool is_host(const std::string &host)
{
	if (host.empty() || host.size() > HOST_LIMIT || !std::isalnum(static_cast<unsigned char>(host[0]))) {
		return false;
	}

	return std::all_of(host.begin(), host.end(), [](char symbol) {
		return (symbol >= 'a' && symbol <= 'z') || (symbol >= '0' && symbol <= '9') || symbol == '.' ||
		       symbol == '-';
	});
}

/* is_port — от одной до пяти цифр. */
bool is_port(const std::string &port)
{
	bool digits = std::all_of(port.begin(), port.end(), [](char symbol) { return symbol >= '0' && symbol <= '9'; });

	return !port.empty() && port.size() <= 5 && digits;
}

/*
 * is_custom_url — адрес своей площадки: схема RTMP(S), хост `[a-z0-9.-]` с портом или без, без `@`, `#`,
 * пробелов и управляющих.
 *
 * Заметки:
 * - Хост строже, чем у librtmp: `rtmp://youtube.com#.evil.example/x` окно показало бы как «youtube.com».
 *   Адрес IPv6 в скобках тоже отказ.
 */
bool custom_url_fits(const std::string &url)
{
	if (url.size() > URL_LIMIT || scheme_end(url) == 0) {
		return false;
	}

	bool clean = std::all_of(url.begin(), url.end(), [](char symbol) {
		return symbol > 0x20 && symbol < 0x7f && symbol != '@' && symbol != '\\' && symbol != '#';
	});

	return clean && !host_of(url).empty();
}

/* ends_with_domain — хост — сам домен или его поддомен. */
bool ends_with_domain(const std::string &host, const std::string &domain)
{
	if (host == domain) {
		return true;
	}

	bool longer = host.size() > domain.size();

	return longer && host.compare(host.size() - domain.size(), domain.size(), domain) == 0 &&
	       host[host.size() - domain.size() - 1] == '.';
}

} // namespace

bool is_key(const std::string &key)
{
	return key_fits(key);
}

bool is_twitch_key(const std::string &key)
{
	bool letters = std::all_of(key.begin(), key.end(), [](char symbol) {
		return std::isalnum(static_cast<unsigned char>(symbol)) != 0 || symbol == '_';
	});

	return key_fits(key) && key.rfind("live_", 0) == 0 && key.size() > 5 && letters;
}

bool is_twitch_server(const std::string &server)
{
	if (server == TWITCH_AUTO) {
		return true;
	}

	size_t start = server.find("://");
	std::string scheme = start == std::string::npos ? "" : server.substr(0, start);
	bool clean = std::all_of(server.begin(), server.end(), [](char symbol) {
		return symbol > 0x20 && symbol < 0x7f && symbol != '@' && symbol != '\\' && symbol != '#';
	});

	if ((scheme != "rtmp" && scheme != "rtmps") || !clean || server.size() > URL_LIMIT) {
		return false;
	}

	return ingest_platform(server) == Platform::Twitch;
}

std::vector<ServerItem> twitch_servers(const std::vector<ServerItem> &listed)
{
	std::vector<ServerItem> servers = {{"", TWITCH_AUTO}};

	for (const ServerItem &item : listed) {
		bool repeated = std::any_of(servers.begin(), servers.end(),
					    [&item](const ServerItem &known) { return known.value == item.value; });

		if (!repeated && is_twitch_server(item.value)) {
			servers.push_back(item);
		}
	}

	return servers;
}

bool is_custom_url(const std::string &url)
{
	return custom_url_fits(url);
}

bool is_id(const std::string &id)
{
	if (id.empty() || id.size() > ID_LIMIT) {
		return false;
	}

	return std::all_of(id.begin(), id.end(), [](char symbol) {
		return (symbol >= 'a' && symbol <= 'z') || (symbol >= '0' && symbol <= '9') || symbol == '-';
	});
}

namespace {

/* reaches — берёт ли строка таблицы приёма хост. */
bool reaches(const IngestHost &known, const std::string &host)
{
	size_t label = host.size() > known.domain.size() ? host.size() - known.domain.size() - 1 : 0;

	switch (known.reach) {
	case Reach::Exact:
		return host == known.domain;
	case Reach::OneLabel:
		return host != known.domain && ends_with_domain(host, known.domain) && host.find('.') == label &&
		       label > 0;
	case Reach::Domain:
		break;
	}

	return ends_with_domain(host, known.domain);
}

} // namespace

std::optional<Platform> ingest_of_host(const std::string &host)
{
	for (const IngestHost &known : INGEST_HOSTS) {
		if (!host.empty() && reaches(known, host)) {
			return known.platform;
		}
	}

	return std::nullopt;
}

std::optional<Platform> ingest_platform(const std::string &url)
{
	return ingest_of_host(host_of(url));
}

Platform counted_platform(Platform platform, const std::string &url)
{
	if (platform == Platform::Custom) {
		return ingest_platform(url).value_or(Platform::Custom);
	}

	return platform;
}

std::string host_of(const std::string &url)
{
	size_t start = scheme_end(url);

	if (start == 0) {
		return "";
	}

	size_t slash = url.find('/', start);
	std::string authority = url.substr(start, slash == std::string::npos ? std::string::npos : slash - start);
	size_t colon = authority.find(':');
	std::string host = authority.substr(0, colon);
	std::string port = colon == std::string::npos ? "" : authority.substr(colon + 1);

	std::transform(host.begin(), host.end(), host.begin(),
		       [](unsigned char symbol) { return static_cast<char>(std::tolower(symbol)); });

	bool port_fits = colon == std::string::npos || is_port(port);

	return is_host(host) && port_fits ? host : "";
}

std::string key_hint(const std::string &key)
{
	return key.size() <= HINT_LENGTH ? key : key.substr(key.size() - HINT_LENGTH);
}

const char *canvas_word(Canvas canvas)
{
	return canvas == Canvas::Vertical ? "vertical" : "main";
}

const char *platform_word(Platform platform)
{
	switch (platform) {
	case Platform::YouTube:
		return "youtube";
	case Platform::Twitch:
		return "twitch";
	case Platform::Custom:
		break;
	}

	return "custom";
}

std::string shown_name(const Target &target)
{
	if (target.platform == Platform::Twitch) {
		return "Twitch";
	}

	return target.platform == Platform::YouTube ? "YouTube" : host_of(target.url);
}

bool codec_fits(Platform platform, const std::string &codec)
{
	if (platform == Platform::Twitch) {
		return codec == "h264";
	}

	const std::vector<std::string> &accepted = platform == Platform::YouTube ? YOUTUBE_CODECS : CUSTOM_CODECS;

	return std::find(accepted.begin(), accepted.end(), codec) != accepted.end();
}

} // namespace overlay::stream
