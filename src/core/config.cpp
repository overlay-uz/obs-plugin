/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "config.hpp"

#include <nlohmann/json.hpp>

#include "frame.hpp"
#include "url.hpp"

namespace overlay {

namespace {

using nlohmann::json;

const char *const LOOPBACK_HOST = "127.0.0.1";

#ifdef OVERLAY_PLAIN_SERVER
const bool PLAIN_SERVER_ANYWHERE = true; // сборка для разработки: `-D OVERLAY_PLAIN_SERVER=ON`
#else
const bool PLAIN_SERVER_ANYWHERE = false;
#endif

std::string read_server(const json &file, std::string &problem)
{
	auto server = file.find("server");

	if (server == file.end()) {
		return DEFAULT_SERVER;
	}

	if (!server->is_string() || !is_allowed_server(server->get<std::string>(), PLAIN_SERVER_ANYWHERE)) {
		problem = "server is not wss:// or ws://127.0.0.1, the default is used";

		return DEFAULT_SERVER;
	}

	return server->get<std::string>();
}

MicTarget read_mic(const json &file, std::string &problem)
{
	MicTarget target;
	auto mic = file.find("mic");

	if (mic == file.end()) {
		return target;
	}

	if (!mic->is_object()) {
		problem = "mic is not {uuid, channel}, the general input is used";

		return target;
	}

	target.uuid = json_text(*mic, "uuid");

	auto channel = mic->find("channel");

	if (channel != mic->end() && channel->is_number_integer()) {
		long long number = channel->get<long long>();

		target.channel = number >= 1 && number <= 6 ? static_cast<int>(number) : target.channel;
	}

	return target;
}

std::vector<dock::DockInfo> read_docks(const json &file)
{
	std::vector<dock::DockInfo> docks;
	auto list = file.find("docks");

	if (list == file.end() || !list->is_array()) {
		return docks;
	}

	for (const json &item : *list) {
		if (item.is_object() && dock::is_element_id(json_text(item, "id"))) {
			docks.push_back(
				{json_text(item, "id"), json_text(item, "title"),
				 item.contains("show") && item["show"].is_boolean() && item["show"].get<bool>()});
		}
	}

	return docks;
}

std::vector<std::string> read_placed(const json &file)
{
	std::vector<std::string> ids;
	auto list = file.find("placed");

	if (list == file.end() || !list->is_array()) {
		return ids;
	}

	for (const json &item : *list) {
		if (item.is_string() && dock::is_element_id(item.get<std::string>())) {
			ids.push_back(item.get<std::string>());
		}
	}

	return ids;
}

json docks_json(const std::vector<dock::DockInfo> &docks)
{
	json list = json::array();

	for (const dock::DockInfo &info : docks) {
		list.push_back({
			{"id", info.id},
			{"title", info.title},
			{"show", info.show},
		});
	}

	return list;
}

json mic_json(const MicTarget &target)
{
	return {
		{"uuid", target.uuid},
		{"channel", target.channel},
	};
}

} // namespace

bool is_allowed_server(const std::string &url, bool plain_anywhere)
{
	if (url.rfind("wss://", 0) == 0) {
		return true;
	}

	if (url.rfind("ws://", 0) != 0) {
		return false;
	}

	return plain_anywhere || app_origin(url).host == LOOPBACK_HOST;
}

void take_pairing(Config &config, const Config &from)
{
	config.token = from.token;
	config.room_flags = from.room_flags;
	config.room_links = from.room_links;
}

void forget_pairing(Config &config)
{
	take_pairing(config, Config());
}

ConfigRead parse_config(const std::string &text)
{
	ConfigRead read;
	json file = json::parse(text, nullptr, false, true);

	if (file.is_discarded() || !file.is_object()) {
		read.problem = "config is not a JSON object, defaults are used";

		return read;
	}

	read.config.server = read_server(file, read.problem);
	read.config.mic = read_mic(file, read.problem);
	read.config.token = json_text(file, "token");
	read.config.docks = read_docks(file);
	read.config.placed = read_placed(file);
	read.config.cues = !file.contains("cues") || !file["cues"].is_boolean() || file["cues"].get<bool>();
	read.config.targets = local::read_targets(file);
	read.config.room_flags = read_room_flags(file.contains("roomFlags") ? file["roomFlags"] : nlohmann::json());
	read.config.room_links = read_room_links(file.contains("roomLinks") ? file["roomLinks"] : nlohmann::json());
	read.config.preview_zones = zones::read_pick(json_text(file, "previewZones"));
	read.config.look_own = look::read_own(file.contains("lookOwn") ? file["lookOwn"] : nlohmann::json());

	return read;
}

std::string default_config_text()
{
	return config_text("", Config());
}

std::string config_text(const std::string &old_text, const Config &config)
{
	json file = json::parse(old_text, nullptr, false, true);

	if (!file.is_object()) {
		file = json::object();
	}

	file["server"] = config.server;
	file["mic"] = mic_json(config.mic);
	file["token"] = config.token;
	file["docks"] = docks_json(config.docks);
	file["placed"] = config.placed;
	file["cues"] = config.cues;
	file.erase("targetsSecret");
	file.erase("targetPrints");
	file.erase("verticalOn");
	file["targets"] = local::targets_json(config.targets);
	file["roomFlags"] = room_flags_json(config.room_flags);
	file["roomLinks"] = room_links_json(config.room_links);
	file["previewZones"] = zones::pick_word(config.preview_zones);
	file["lookOwn"] = look::own_json(config.look_own);

	return file.dump(2, ' ', false, json::error_handler_t::replace) + "\n";
}

std::string where(const std::string &url)
{
	size_t scheme_end = url.find("://");

	if (scheme_end == std::string::npos) {
		return "?";
	}

	size_t host_start = scheme_end + 3;
	size_t host_end = url.find_first_of("/?#", host_start);
	size_t length = host_end == std::string::npos ? std::string::npos : host_end - host_start;
	std::string authority = url.substr(host_start, length);
	size_t at = authority.rfind('@');

	if (at != std::string::npos) {
		authority = authority.substr(at + 1);
	}

	return url.substr(0, host_start) + authority;
}

} // namespace overlay
