/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "vertical.hpp"

#include <nlohmann/json.hpp>

#include "frame.hpp"

namespace overlay::vertical {

namespace {

using nlohmann::json;

const size_t URL_LIMIT = 2048;
const size_t UUID_LIMIT = 64;
const int CROP_LIMIT = 16384; // пикселей входа: больше не бывает ни у камеры, ни у захвата
const int FPS = 60;
const char *const BACKGROUND_PATH = "/widgets/background/";
const char *const OVERLAY_PATH = "/scene/";
const char *const VERTICAL_QUERY = "out=vertical";

/* has_vertical_query — в запросе адреса есть ровно `out=vertical`. */
bool has_vertical_query(const std::string &url)
{
	std::string before_anchor = url.substr(0, url.find('#'));
	size_t start = before_anchor.find('?');

	if (start == std::string::npos) {
		return false;
	}

	std::string query = before_anchor.substr(start + 1);
	size_t at = 0;

	while (at <= query.size()) {
		size_t end = query.find('&', at);
		std::string part = query.substr(at, end == std::string::npos ? std::string::npos : end - at);

		if (part == VERTICAL_QUERY) {
			return true;
		}

		at = end == std::string::npos ? query.size() + 1 : end + 1;
	}

	return false;
}

/* path_of — путь адреса без запроса и якоря. */
std::string path_of(const std::string &url)
{
	size_t start = url.find("://");
	size_t slash = start == std::string::npos ? std::string::npos : url.find('/', start + 3);

	if (slash == std::string::npos) {
		return "";
	}

	size_t end = url.find_first_of("?#", slash);

	return url.substr(slash, end == std::string::npos ? std::string::npos : end - slash);
}

bool is_vertical_page(const std::string &url, const char *path, const AppOrigin &origin)
{
	return url.size() <= URL_LIMIT && is_ours(url, origin) && path_of(url) == path && has_vertical_query(url);
}

/* whole — целое поле объекта в пределах; нет поля — `fallback`, не целое или вне — ложь. */
bool whole(const json &given, const char *name, int &value, int fallback)
{
	auto field = given.find(name);

	if (field == given.end()) {
		value = fallback;

		return fallback >= 0;
	}

	if (!field->is_number_integer() || field->get<long long>() < 0 || field->get<long long>() > CROP_LIMIT) {
		return false;
	}

	value = field->get<int>();

	return true;
}

bool read_crop(const json &given, Crop &crop)
{
	auto field = given.find("crop");

	if (field == given.end()) {
		return true;
	}

	if (!field->is_object()) {
		return false;
	}

	return whole(*field, "left", crop.left, 0) && whole(*field, "top", crop.top, 0) &&
	       whole(*field, "right", crop.right, 0) && whole(*field, "bottom", crop.bottom, 0);
}

/* read_rect — место входа целиком внутри 1080×1920, с ненулевым размером. */
bool read_rect(const json &given, Feed &feed)
{
	bool numbers = whole(given, "left", feed.left, -1) && whole(given, "top", feed.top, -1) &&
		       whole(given, "width", feed.width, -1) && whole(given, "height", feed.height, -1);

	return numbers && feed.width > 0 && feed.height > 0 && feed.left + feed.width <= WIDTH &&
	       feed.top + feed.height <= HEIGHT;
}

/* read_feed — вход из объекта или слова отказа. */
std::string read_feed(const json &given, Feed &feed)
{
	if (!given.is_object()) {
		return "a feed is not an object";
	}

	std::string role = json_text(given, "role");

	feed.role = role == "game" ? Role::Game : Role::Camera;
	feed.source_uuid = json_text(given, "sourceUuid");

	if (role != "camera" && role != "game") {
		return "role is not camera or game";
	}

	if (feed.source_uuid.empty() || feed.source_uuid.size() > UUID_LIMIT) {
		return "sourceUuid is not a short string";
	}

	if (!read_rect(given, feed)) {
		return "a feed is not inside 1080x1920";
	}

	return read_crop(given, feed.crop) ? "" : "crop is not four pixel counts";
}

/* read_feeds — до двух входов, роль не повторяется. */
std::string read_feeds(const json &given, std::vector<Feed> &feeds)
{
	auto list = given.find("feeds");

	if (list == given.end()) {
		return "";
	}

	if (!list->is_array() || list->size() > FEEDS_LIMIT) {
		return "feeds is not a list of up to 2";
	}

	for (const json &item : *list) {
		Feed feed;
		std::string refusal = read_feed(item, feed);
		bool repeated = !feeds.empty() && feeds.front().role == feed.role;

		if (refusal.empty() && repeated) {
			refusal = "a feed role repeats";
		}

		if (!refusal.empty()) {
			return refusal;
		}

		feeds.push_back(feed);
	}

	return "";
}

const char *step_word(setup::Step step)
{
	return step == setup::Step::Create ? "created" : "updated";
}

} // namespace

SetupParsed parse_setup(const std::string &data, const AppOrigin &origin)
{
	SetupParsed parsed;
	json given = json::parse(data, nullptr, false, false);
	auto on = given.is_object() ? given.find("on") : given.end();

	if (!given.is_object() || on == given.end() || !on->is_boolean()) {
		parsed.refusal = "on is not a flag";

		return parsed;
	}

	parsed.setup.on = on->get<bool>();

	if (!parsed.setup.on) {
		return parsed;
	}

	parsed.setup.background = json_text(given, "backgroundUrl");
	parsed.setup.overlay = json_text(given, "overlayUrl");

	if (!is_vertical_page(parsed.setup.background, BACKGROUND_PATH, origin)) {
		parsed.refusal = "backgroundUrl is not our vertical background page";
	} else if (!is_vertical_page(parsed.setup.overlay, OVERLAY_PATH, origin)) {
		parsed.refusal = "overlayUrl is not our vertical scene page";
	} else {
		parsed.refusal = read_feeds(given, parsed.setup.feeds);
	}

	return parsed;
}

std::vector<setup::Source> sources_of(const Setup &setup)
{
	setup::Source background;
	setup::Source overlay;

	background.name = BACKGROUND_NAME;
	background.url = setup.background;
	background.audio = true;
	background.bottom = true;
	overlay.name = OVERLAY_NAME;
	overlay.url = setup.overlay;
	overlay.audio = true;

	return {background, overlay};
}

bool hidden_in_mixer(const std::string &name)
{
	return name == BACKGROUND_NAME || name == OVERLAY_NAME;
}

std::string browser_settings(const setup::Source &source)
{
	json settings = {
		{"url", source.url}, {"is_local_file", false},       {"width", WIDTH},
		{"height", HEIGHT},  {"fps_custom", false},          {"fps", FPS},
		{"shutdown", true},  {"restart_when_active", false}, {"reroute_audio", source.audio},
	};

	return settings.dump();
}

Placement place(const Feed &feed)
{
	Placement placement;

	placement.x = static_cast<float>(feed.left);
	placement.y = static_cast<float>(feed.top);
	placement.width = static_cast<float>(feed.width);
	placement.height = static_cast<float>(feed.height);
	placement.crop = feed.crop;

	return placement;
}

bool keeps_item(bool ours, bool on_program)
{
	return ours || on_program;
}

Gate gate_of(const CanvasFacts &facts)
{
	if (!facts.found || facts.removed) {
		return Gate::Missing;
	}

	return facts.has_video ? Gate::Ready : Gate::NoVideo;
}

bool heals_video(Gate gate, bool canvas_busy)
{
	return gate == Gate::NoVideo && !canvas_busy;
}

bool shows_scene(const ShowFacts &facts)
{
	return facts.scene && facts.wanted && facts.flag_open;
}

CanvasStep canvas_step(Gate gate, bool streaming)
{
	if (gate == Gate::Ready) {
		return CanvasStep::Use;
	}

	if (streaming) {
		return CanvasStep::Refuse;
	}

	return gate == Gate::Missing ? CanvasStep::Create : CanvasStep::Reset;
}

std::string setup_answer(CanvasStep canvas, const std::vector<setup::Step> &steps)
{
	json answer = {{"canvas", canvas == CanvasStep::Use ? "found" : "created"}};
	const char *names[] = {"background", "overlay"};

	for (size_t i = 0; i < steps.size() && i < 2; i++) {
		answer[names[i]] = step_word(steps[i]);
	}

	return answer.dump();
}

namespace {

/* is_old_profile — двойной формат здесь ставил плагин 0.6–0.7.x: какой uuid его, он не записал. */
bool is_old_profile(const DualFacts &facts)
{
	return facts.own_noted && facts.written.empty();
}

/* holds_ours — холст профиля наш: нынешний, записанный плагином или, в старом профиле, мёртвый. */
bool holds_ours(const DualFacts &facts)
{
	if (facts.extra_canvas.empty()) {
		return false;
	}

	return facts.extra_canvas == facts.our_uuid || facts.extra_canvas == facts.written ||
	       (is_old_profile(facts) && !facts.extra_alive);
}

/* settled_written — что осталось записанным, когда нашего холста в профиле нет: старый профиль больше не старый. */
std::string settled_written(const DualFacts &facts)
{
	return is_old_profile(facts) ? NOTHING_WRITTEN : facts.written;
}

/* kept_plan — план без перемен: своё из профиля остаётся, как было. */
DualPlan kept_plan(const DualFacts &facts)
{
	DualPlan plan;

	plan.own = facts.own;
	plan.written = facts.written;
	plan.waits = facts.waits;

	return plan;
}

/* suspended_plan — нашего холста нет: ключ уходит, а включённый двойной формат ждёт холста. */
DualPlan suspended_plan(const DualFacts &facts)
{
	DualPlan plan = kept_plan(facts);

	plan.remove_canvas = true;
	plan.set_enabled = facts.own && facts.enabled;
	plan.enabled = false;
	plan.own = false;
	plan.written = facts.extra_canvas;
	plan.waits = facts.enabled;

	return plan;
}

} // namespace

DualPlan dual_plan(const DualFacts &facts)
{
	DualPlan plan = kept_plan(facts);

	if (facts.streaming) {
		plan.code = STREAM_RUNNING;

		return plan;
	}

	if (!facts.on) {
		plan.remove_canvas = holds_ours(facts);
		plan.written = plan.remove_canvas ? facts.extra_canvas : settled_written(facts);
		plan.set_enabled = facts.own && facts.enabled;
		plan.enabled = false;
		plan.own = false;
		plan.waits = false;

		return plan;
	}

	if (!facts.has_multitrack_url) {
		plan.code = NOT_CONFIGURABLE;

		return plan;
	}

	plan.set_canvas = true;
	plan.set_enabled = !facts.enabled;
	plan.enabled = true;
	plan.own = facts.own || !facts.enabled;
	plan.written = facts.our_uuid;
	plan.waits = false;

	return plan;
}

DualPlan follow_plan(const DualFacts &facts)
{
	DualPlan plan = kept_plan(facts);
	bool canvas_stands = !facts.our_uuid.empty();

	if (facts.streaming) {
		plan.code = STREAM_RUNNING;

		return plan;
	}

	if (holds_ours(facts)) {
		plan.set_canvas = canvas_stands;
		plan.written = facts.our_uuid;
		plan.waits = false;

		return canvas_stands ? plan : suspended_plan(facts);
	}

	if (facts.waits && facts.extra_canvas.empty()) {
		DualFacts back = facts;

		back.on = true;

		return canvas_stands && facts.has_multitrack_url ? dual_plan(back) : plan;
	}

	plan.waits = false;
	plan.written = settled_written(facts);

	return plan;
}

bool plan_writes(const DualFacts &facts, const DualPlan &plan)
{
	bool canvas_changes = plan.set_canvas && facts.extra_canvas != facts.our_uuid;
	bool canvas_leaves = plan.remove_canvas && !facts.extra_canvas.empty();

	bool notes_change = plan.own != facts.own || plan.written != facts.written || plan.waits != facts.waits;

	return plan.code == 0 && (plan.set_enabled || canvas_changes || canvas_leaves || notes_change);
}

bool outputs_see(const DualFacts &facts, bool rebuilt)
{
	return facts.enabled && facts.has_multitrack_url && (rebuilt || facts.built_enabled);
}

bool dual_waits_for_restart(const DualFacts &facts)
{
	return facts.enabled && facts.own && !facts.built_enabled;
}

const char *dual_word(const DualFacts &facts)
{
	if (!facts.has_multitrack_url) {
		return "unavailable";
	}

	bool ours = !facts.our_uuid.empty() && facts.extra_canvas == facts.our_uuid;

	return facts.enabled && ours ? "on" : "off";
}

std::string state_data(const StateFacts &facts)
{
	json data = {
		{"canvas", facts.ready ? "ready" : "none"},
		{"on", facts.on},
		{"dualFormat", facts.dual_format},
		{"scene", facts.scene},
	};

	return data.dump();
}

std::string clean_state(const std::string &data)
{
	json given = json::parse(data, nullptr, false, false);

	if (!given.is_object()) {
		return "";
	}

	std::string canvas = json_text(given, "canvas");
	std::string dual = json_text(given, "dualFormat");
	auto on = given.find("on");
	auto scene = given.find("scene");
	bool known_words = (canvas == "none" || canvas == "ready") &&
			   (dual == "on" || dual == "off" || dual == "unavailable");
	bool flags = on != given.end() && on->is_boolean() && scene != given.end() && scene->is_boolean();

	if (!known_words || !flags) {
		return "";
	}

	StateFacts facts;

	facts.ready = canvas == "ready";
	facts.on = on->get<bool>();
	facts.dual_format = dual;
	facts.scene = scene->get<bool>();

	return state_data(facts);
}

} // namespace overlay::vertical
