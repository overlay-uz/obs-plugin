/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "setup.hpp"

#include <nlohmann/json.hpp>

#include "frame.hpp"

namespace overlay::setup {

namespace {

using nlohmann::json;

const size_t SCENE_LIMIT = 256;
const size_t URL_LIMIT = 2048;
const int FPS = 60;

/* path_of — путь адреса без запроса и якоря; не адрес — пусто. */
std::string path_of(const std::string &url)
{
	size_t start = url.find("://");

	if (start == std::string::npos) {
		return "";
	}

	size_t slash = url.find('/', start + 3);

	if (slash == std::string::npos) {
		return "";
	}

	size_t end = url.find_first_of("?#", slash);

	return url.substr(slash, end == std::string::npos ? std::string::npos : end - slash);
}

/* is_page — адрес нашей страницы с этим путём, не длиннее предела. */
bool is_page(const std::string &url, const char *path, const AppOrigin &origin)
{
	return url.size() <= URL_LIMIT && is_ours(url, origin) && path_of(url) == path;
}

const char *step_word(Step step)
{
	return step == Step::Create ? "created" : "updated";
}

} // namespace

Parsed parse(const std::string &data, const AppOrigin &origin)
{
	Parsed parsed;
	json given = json::parse(data, nullptr, false, false);

	if (!given.is_object()) {
		parsed.refusal = "data is not an object";

		return parsed;
	}

	parsed.ask.scene = json_text(given, "sceneName");
	parsed.ask.background = json_text(given, "backgroundUrl");
	parsed.ask.overlay = json_text(given, "overlayUrl");

	if (parsed.ask.scene.empty() || parsed.ask.scene.size() > SCENE_LIMIT) {
		parsed.refusal = "sceneName is not a short string";
	} else if (!is_page(parsed.ask.background, BACKGROUND_PATH, origin)) {
		parsed.refusal = "backgroundUrl is not our background page";
	} else if (!is_page(parsed.ask.overlay, OVERLAY_PATH, origin)) {
		parsed.refusal = "overlayUrl is not our scene page";
	}

	return parsed;
}

Step step_for(const Found &found, const AppOrigin &origin)
{
	if (!found.exists) {
		return Step::Create;
	}

	if (found.kind != BROWSER_KIND || !is_ours(found.url, origin)) {
		return Step::Refuse;
	}

	return Step::Update;
}

std::vector<Source> sources_of(const Ask &ask)
{
	Source background;
	Source overlay;

	background.name = BACKGROUND_NAME;
	background.url = ask.background;
	background.bottom = true;
	overlay.name = OVERLAY_NAME;
	overlay.url = ask.overlay;
	overlay.audio = true;

	return {background, overlay};
}

std::string browser_settings(const Source &source)
{
	json settings = {
		{"url", source.url}, {"is_local_file", false},       {"width", WIDTH},
		{"height", HEIGHT},  {"fps_custom", false},          {"fps", FPS},
		{"shutdown", false}, {"restart_when_active", false}, {"reroute_audio", source.audio},
	};

	return settings.dump();
}

std::string answer_data(const std::vector<Step> &steps)
{
	json answer = json::object();
	const char *names[] = {"background", "overlay"};

	for (size_t i = 0; i < steps.size() && i < 2; i++) {
		answer[names[i]] = step_word(steps[i]);
	}

	return answer.dump();
}

} // namespace overlay::setup
