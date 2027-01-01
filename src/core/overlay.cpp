/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "overlay.hpp"

#include <algorithm>
#include <cctype>

#include <nlohmann/json.hpp>

#include "clip_state.hpp"
#include "config.hpp"
#include "cover_state.hpp"
#include "events.hpp"
#include "frame.hpp"
#include "stream_target.hpp"

namespace overlay {

namespace {

using nlohmann::json;

const size_t VERSION_LIMIT = 32;
const size_t UUID_LIMIT = 64;
const size_t CODE_LIMIT = 16;
const size_t URL_LIMIT = 2048;
const int MULTISTREAM_VERSION = 2; // цели и ключи — в OBS, серверу — только состояние (`local`)
const int VERTICAL_VERSION = 1;    // контракт вертикали в hello

Answer done(const std::string &data)
{
	Answer answer;

	answer.ready = true;
	answer.code = SUCCESS_CODE;
	answer.data = data;

	return answer;
}

Answer refused(const std::string &comment)
{
	Answer answer;

	answer.ready = true;
	answer.code = LIMIT_CODE;
	answer.comment = comment;

	return answer;
}

Answer run_dock(const json &data, const AppOrigin &origin, const OwnHandlers &handlers)
{
	std::string url = json_text(data, "url");

	if (url.size() > URL_LIMIT || !is_ours(url, origin)) {
		return refused("the dock url is not on the app host");
	}

	handlers.dock(url);

	return done("{}");
}

bool is_channel(const json &value)
{
	if (!value.is_number_integer()) {
		return false;
	}

	long long channel = value.get<long long>();

	return channel >= 1 && channel <= 6;
}

/*
 * run_mic — `{uuid}`, `{channel: 1..6}` или `{}`: вход по умолчанию; `{off: true}` — не слушать.
 *
 * Заметки:
 * - `off` сильнее цели рядом с ним: сервер просит тишины, пока уровень никто не слушает.
 */
Answer run_mic(const json &data, const OwnHandlers &handlers)
{
	MicTarget target;
	auto uuid = data.find("uuid");
	auto channel = data.find("channel");
	auto off = data.find("off");

	if (off != data.end() && !off->is_boolean()) {
		return refused("off is not a flag");
	}

	if (uuid != data.end() && (!uuid->is_string() || uuid->get<std::string>().size() > UUID_LIMIT)) {
		return refused("uuid is not a short string");
	}

	if (channel != data.end() && !is_channel(*channel)) {
		return refused("channel is not within 1..6");
	}

	if (uuid != data.end()) {
		target.uuid = uuid->get<std::string>();
	} else if (channel != data.end()) {
		target.channel = channel->get<int>();
	}

	target.off = off != data.end() && off->get<bool>();
	handlers.mic(target);

	return done("{}");
}

/* run_notice — `{update: {version, url} | null}`; адрес — только наш хост: его откроет кнопка дока. */
Answer run_notice(const json &data, const AppOrigin &origin, const OwnHandlers &handlers)
{
	auto update = data.find("update");

	if (update == data.end() || update->is_null()) {
		handlers.notice(nullptr);

		return done("{}");
	}

	Update shown;

	shown.version = update->is_object() ? json_text(*update, "version") : "";
	shown.url = update->is_object() ? json_text(*update, "url") : "";

	if (shown.version.empty() || shown.version.size() > VERSION_LIMIT) {
		return refused("update has no short version");
	}

	if (shown.url.size() > URL_LIMIT || !is_ours(shown.url, origin)) {
		return refused("the update url is not on the app host");
	}

	handlers.notice(&shown);

	return done("{}");
}

Answer run_shot(const json &data, const OwnHandlers &handlers)
{
	std::string uuid = json_text(data, "sourceUuid");

	if (uuid.empty() || uuid.size() > UUID_LIMIT) {
		return refused("sourceUuid is not a short string");
	}

	return handlers.camera_shot(uuid);
}

/* run_setup — `OverlaySetupScene`: адреса проверены здесь, сцену и источники трогает обработчик. */
Answer run_setup(const std::string &data, const AppOrigin &origin, const OwnHandlers &handlers)
{
	setup::Parsed parsed = setup::parse(data, origin);

	if (!parsed.refusal.empty()) {
		return refused(parsed.refusal);
	}

	return handlers.setup_scene(parsed.ask);
}

bool is_code(const std::string &code)
{
	if (code.empty() || code.size() > CODE_LIMIT) {
		return false;
	}

	return std::all_of(code.begin(), code.end(), [](unsigned char symbol) {
		return std::isdigit(symbol) != 0 || std::isupper(symbol) != 0 || symbol == '-';
	});
}

/* page_base — адрес сокета сервера → адрес его страниц, без пути. */
std::string page_base(const std::string &server)
{
	std::string address = where(server);
	size_t start = address.find("://");

	if (start == std::string::npos) {
		return "";
	}

	return (app_origin(server).secure ? "https://" : "http://") + address.substr(start + 3);
}

} // namespace

const std::vector<std::string> &own_requests()
{
	static const std::vector<std::string> names = [] {
		std::vector<std::string> list = {
			"OverlayDock",       "OverlayMic",       "OverlayNotice",    "OverlayCameraShot",
			"OverlaySetupScene", ROOM_FLAGS_REQUEST, ROOM_LINKS_REQUEST, look::REQUEST,
		};

		list.insert(list.end(), dock::request_names().begin(), dock::request_names().end());
		list.insert(list.end(), vertical::request_names().begin(), vertical::request_names().end());
		list.insert(list.end(), clip::request_names().begin(), clip::request_names().end());
		list.insert(list.end(), road::request_names().begin(), road::request_names().end());

		return list;
	}();

	return names;
}

bool is_own(const std::string &type)
{
	const std::vector<std::string> &names = own_requests();

	return std::find(names.begin(), names.end(), type) != names.end();
}

Answer handle_own(const OwnRequest &request, const AppOrigin &origin, const OwnHandlers &handlers)
{
	const std::string &type = request.type;

	if (json_depth(request.data) > DEPTH_LIMIT) {
		return refused("data nests too deep");
	}

	json parsed = request.data.empty() ? json::object() : json::parse(request.data, nullptr, false, false);

	if (!parsed.is_object()) {
		return refused("data is not an object");
	}

	if (dock::is_dock_request(type)) {
		return dock::handle_request({type, request.data}, handlers.native);
	}

	if (vertical::is_vertical_request(type)) {
		return vertical::handle_request({type, request.data, origin}, handlers.verticals);
	}

	if (clip::is_clip_request(type)) {
		return clip::handle_request(type, request.data, handlers.clips);
	}

	if (road::is_road_request(type)) {
		return road::handle_request(type, request.data, handlers.roads);
	}

	if (type == look::REQUEST) {
		return look::handle_request({request.data, origin}, handlers.looks);
	}

	if (type == "OverlayDock") {
		return run_dock(parsed, origin, handlers);
	}

	if (type == "OverlayMic") {
		return run_mic(parsed, handlers);
	}

	if (type == "OverlayNotice") {
		return run_notice(parsed, origin, handlers);
	}

	if (type == setup::REQUEST) {
		return run_setup(request.data, origin, handlers);
	}

	if (type == ROOM_FLAGS_REQUEST) {
		handlers.room_flags(read_room_flags(parsed));

		return done("{}");
	}

	if (type == ROOM_LINKS_REQUEST) {
		handlers.room_links(read_room_links(parsed));

		return done("{}");
	}

	return run_shot(parsed, handlers);
}

bool DockPage::take(const std::string &url)
{
	if (url == current) {
		return false;
	}

	current = url;

	return true;
}

void DockPage::revoke()
{
	current.clear();
}

std::string hello_data(const HelloFacts &facts)
{
	json events = json::array(
		{MOVED_EVENT, stream::STATE_EVENT, vertical::STATE_EVENT, cover::STATE_EVENT, clip::STATE_EVENT});

	for (const std::string &name : road::event_names()) {
		events.push_back(name);
	}

	json data = {
		{"obs", facts.obs},
		{"plugin", facts.plugin},
		{"websocketApi", facts.websocket_api},
		{"qt", facts.qt},
		{"cef", facts.cef},
		{"ready", facts.ready},
		{"requests", own_requests()},
		{"whitelist", WHITELIST_VERSION},
		{"locale", facts.locale},
		{"events", events},
		{"dock",
		 {
			 {"version", dock::DOCK_VERSION},
			 {"kinds", dock::kind_names()},
		 }},
		{"multistream",
		 {
			 {"version", MULTISTREAM_VERSION},
			 {"local", true},
		 }},
		{"vertical",
		 {
			 {"version", VERTICAL_VERSION},
			 {"kinds", {"canvas", "dual-format"}},
		 }},
		{"look", look::hello_part()},
		{"clips", clip::hello_part()},
	};

	return data.dump();
}

PairFrame parse_pair_frame(const std::string &text)
{
	PairFrame frame;
	json parsed = json::parse(text, nullptr, false, false);

	if (!parsed.is_object()) {
		return frame;
	}

	auto data_field = parsed.find("data");

	if (data_field == parsed.end() || !data_field->is_object()) {
		return frame;
	}

	std::string type = json_text(parsed, "type");
	const json &data = *data_field;

	if (type == "OverlayPairCode" && is_code(json_text(data, "code"))) {
		frame.kind = PairKind::Code;
		frame.code = json_text(data, "code");
	}

	if (type == "OverlayPairShowCode") {
		frame.kind = PairKind::ShowCode;
	}

	if (type == "OverlayPaired" && !json_text(data, "token").empty()) {
		frame.kind = PairKind::Paired;
		frame.token = json_text(data, "token");
	}

	return frame;
}

PairEnd pair_end(bool got_code, int close_code)
{
	if (close_code == CLOSE_RESTARTING) {
		return PairEnd::Stopping;
	}

	if (!got_code) {
		return PairEnd::Failed;
	}

	return close_code == CLOSE_NORMAL ? PairEnd::Expired : PairEnd::Dropped;
}

PairEnd pair_refused(long http_status)
{
	return http_status == 503 || http_status == 429 ? PairEnd::Busy : PairEnd::Failed;
}

std::string shown_code(const std::string &code)
{
	if (code.size() == 6 && code.find('-') == std::string::npos) {
		return code.substr(0, 3) + "-" + code.substr(3);
	}

	return code;
}

std::string pair_socket_url(const std::string &server)
{
	return server + (server.find('?') == std::string::npos ? "?pair=1" : "&pair=1");
}

std::string pair_page_url(const std::string &server, const std::string &code)
{
	return page_base(server) + "/dashboard/connections/#pair=" + code;
}

} // namespace overlay
