/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "stream_target.hpp"

#include <algorithm>
#include <cctype>

#include <nlohmann/json.hpp>

#include "frame.hpp"

namespace overlay::stream {

namespace {

using nlohmann::json;

const size_t HINT_LENGTH = 4;
const size_t HOST_LIMIT = 253;                                           // имя DNS
const std::vector<std::string> YOUTUBE_CODECS = {"h264", "hevc", "av1"}; // «YouTube - RTMPS» в services.json OBS
const std::vector<std::string> CUSTOM_CODECS = {"h264", "hevc", "av1"};  // то, что шлёт rtmp_output OBS

/* TargetRead — одна цель из JSON или слова отказа. */
struct TargetRead {
	Target target;
	std::string refusal;
};

/* is_key — печатный ASCII без пробелов, от 1 до 512 байт. */
bool is_key(const std::string &key)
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
bool is_custom_url(const std::string &url)
{
	if (url.size() > URL_LIMIT || scheme_end(url) == 0) {
		return false;
	}

	bool clean = std::all_of(url.begin(), url.end(), [](char symbol) {
		return symbol > 0x20 && symbol < 0x7f && symbol != '@' && symbol != '\\' && symbol != '#';
	});

	return clean && !host_of(url).empty();
}

bool read_platform(const json &given, Platform &platform)
{
	std::string word = json_text(given, "platform");

	platform = word == "youtube" ? Platform::YouTube : Platform::Custom;

	return word == "youtube" || word == "custom";
}

bool read_canvas(const json &given, Canvas &canvas)
{
	std::string word = json_text(given, "canvas");

	canvas = word == "vertical" ? Canvas::Vertical : Canvas::Main;

	return word == "main" || word == "vertical";
}

/* read_url — адрес цели: у YouTube свой, у своей площадки — из запроса и проверенный. */
std::string read_url(const json &given, Platform platform, std::string &refusal)
{
	if (platform == Platform::YouTube) {
		return YOUTUBE_URL;
	}

	std::string url = json_text(given, "url");

	if (!is_custom_url(url)) {
		refusal = "url is not an rtmp or rtmps address";
	}

	return url;
}

/* read_target — цель из объекта; `with_id` ложно у `Forget`: ему нужен только отпечаток. */
TargetRead read_target(const json &given, bool with_id)
{
	TargetRead read;

	if (!given.is_object()) {
		read.refusal = "a target is not an object";

		return read;
	}

	read.target.id = with_id ? json_text(given, "id") : "forget";
	read.target.key = json_text(given, "key");

	if (!is_id(read.target.id)) {
		read.refusal = "id is not a short target id";
	} else if (!read_platform(given, read.target.platform)) {
		read.refusal = "platform is not youtube or custom";
	} else if (!is_key(read.target.key)) {
		read.refusal = "key is not printable ascii within 512 bytes";
	} else if (!read_canvas(given, read.target.canvas)) {
		read.refusal = "canvas is not main or vertical";
	} else {
		read.target.url = read_url(given, read.target.platform, read.refusal);
	}

	return read;
}

json parsed_object(const std::string &data)
{
	json given = json::parse(data, nullptr, false, false);

	return given.is_object() ? given : json();
}

} // namespace

Confirm parse_confirm(const std::string &data)
{
	Confirm confirm;
	json given = parsed_object(data);

	if (given.is_null()) {
		confirm.refusal = "data is not an object";

		return confirm;
	}

	TargetRead read = read_target(given, true);

	confirm.target = read.target;
	confirm.refusal = read.refusal;

	return confirm;
}

Confirm parse_forget(const std::string &data)
{
	Confirm forget;
	json given = parsed_object(data);

	if (given.is_null()) {
		forget.refusal = "data is not an object";

		return forget;
	}

	TargetRead read = read_target(given, false);

	forget.target = read.target;
	forget.refusal = read.refusal;

	return forget;
}

Start parse_start(const std::string &data)
{
	Start start;
	json given = parsed_object(data);
	auto list = given.is_object() ? given.find("targets") : given.end();

	if (!given.is_object() || list == given.end() || !list->is_array()) {
		start.refusal = "targets is not a list";

		return start;
	}

	if (list->empty() || list->size() > TARGETS_LIMIT) {
		start.refusal = "targets is not 1 to 4 targets";

		return start;
	}

	for (const json &item : *list) {
		TargetRead read = read_target(item, true);
		bool repeated = std::any_of(start.targets.begin(), start.targets.end(),
					    [&read](const Target &known) { return known.id == read.target.id; });

		if (read.refusal.empty() && repeated) {
			read.refusal = "a target id repeats";
		}

		if (!read.refusal.empty()) {
			return {{}, read.refusal};
		}

		start.targets.push_back(read.target);
	}

	return start;
}

Stop parse_stop(const std::string &data)
{
	Stop stop;
	json given = data.empty() ? json::object() : parsed_object(data);
	auto ids = given.is_object() ? given.find("ids") : given.end();

	if (!given.is_object()) {
		stop.refusal = "data is not an object";

		return stop;
	}

	if (ids == given.end()) {
		return stop;
	}

	if (!ids->is_array() || ids->size() > TARGETS_LIMIT) {
		stop.refusal = "ids is not a list of up to 4 ids";

		return stop;
	}

	stop.all = false;

	for (const json &id : *ids) {
		if (!id.is_string() || !is_id(id.get<std::string>())) {
			return {false, {}, "ids holds something that is not a target id"};
		}

		stop.ids.push_back(id.get<std::string>());
	}

	return stop;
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

target_seal::PrintOf print_of(const Target &target)
{
	target_seal::PrintOf print;

	print.url = target.url;
	print.key = target.key;
	print.canvas = canvas_word(target.canvas);

	return print;
}

const char *platform_word(Platform platform)
{
	return platform == Platform::YouTube ? "youtube" : "custom";
}

std::string shown_name(const Target &target)
{
	return target.platform == Platform::YouTube ? "YouTube" : host_of(target.url);
}

bool codec_fits(Platform platform, const std::string &codec)
{
	const std::vector<std::string> &accepted = platform == Platform::YouTube ? YOUTUBE_CODECS : CUSTOM_CODECS;

	return std::find(accepted.begin(), accepted.end(), codec) != accepted.end();
}

} // namespace overlay::stream
