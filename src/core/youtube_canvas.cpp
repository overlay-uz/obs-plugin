/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "youtube_canvas.hpp"

#include <algorithm>

namespace overlay::youtube {

namespace {

const char *const SCENE_PATH = "/scene/";
const char *const WIDGETS_PATH = "/widgets/";
const char *const BACKGROUND_PATH = "/widgets/background/";
const char *const HARDWARE_MARKS[] = {"nvenc", "qsv", "amf", "com.apple.videotoolbox"};

bool contains(const std::string &text, const char *part)
{
	return text.find(part) != std::string::npos;
}

bool listed(const std::vector<std::string> &list, const std::string &value)
{
	return std::find(list.begin(), list.end(), value) != list.end();
}

/* path_of — путь адреса между хостом и `?` или `#`; без `://` — пусто. */
std::string path_of(const std::string &url)
{
	size_t scheme = url.find("://");

	if (scheme == std::string::npos) {
		return "";
	}

	size_t start = url.find('/', scheme + 3);
	size_t end = url.find_first_of("?#", scheme + 3);

	if (start == std::string::npos || (end != std::string::npos && start > end)) {
		return "/";
	}

	return url.substr(start, end == std::string::npos ? std::string::npos : end - start);
}

/* Walk — обход дерева: что найдено и где сейчас. */
struct Walk {
	const AppOrigin &origin;
	TwinPlan plan;
};

bool walk(Walk &state, const Node &node, int depth, bool in_group);

/* has_page — есть ли наш браузер где-то под этим источником. */
bool has_page(const Node &node, const AppOrigin &origin)
{
	if (node.kind == Kind::Browser) {
		return twins_page(node.url, origin);
	}

	return std::any_of(node.children.begin(), node.children.end(),
			   [&origin](const Node &child) { return has_page(child, origin); });
}

/* walk_browser — наш браузер получает близнеца, если он не в группе и место есть. */
bool walk_browser(Walk &state, const Node &node, bool in_group)
{
	if (!twins_page(node.url, state.origin)) {
		return false;
	}

	bool known = listed(state.plan.browsers, node.uuid);

	if (in_group || (!known && state.plan.browsers.size() >= TWINS_LIMIT)) {
		state.plan.partial = true;

		return false;
	}

	if (!known) {
		state.plan.browsers.push_back(node.uuid);
	}

	return true;
}

/* walk_children — элементы сцены или группы; сцена с нашим браузером внутри копируется. */
bool walk_children(Walk &state, const Node &node, int depth, bool in_group)
{
	bool found = false;

	for (const Node &child : node.children) {
		found = walk(state, child, depth + 1, in_group) || found;
	}

	if (found && node.kind == Kind::Scene && !listed(state.plan.scenes, node.uuid)) {
		state.plan.scenes.push_back(node.uuid);
	}

	return found && node.kind == Kind::Scene;
}

bool walk(Walk &state, const Node &node, int depth, bool in_group)
{
	if (node.kind == Kind::Browser) {
		return walk_browser(state, node, in_group);
	}

	if (node.kind == Kind::Other) {
		return false;
	}

	if (depth > DEPTH_LIMIT) {
		state.plan.partial = state.plan.partial || has_page(node, state.origin);

		return false;
	}

	return walk_children(state, node, depth, in_group || node.kind == Kind::Group);
}

} // namespace

const char *refusal_word(Refusal refusal)
{
	switch (refusal) {
	case Refusal::Software:
		return "software";
	case Refusal::Scaling:
		return "scaling";
	case Refusal::Sessions:
		return "sessions";
	case Refusal::Encoder:
		return "encoder";
	case Refusal::Canvas:
		return "canvas";
	case Refusal::None:
		break;
	}

	return "";
}

const char *picture_word(Picture picture)
{
	switch (picture) {
	case Picture::Own:
		return "own";
	case Picture::Fallback:
		return "fallback";
	case Picture::None:
		break;
	}

	return "";
}

bool is_hardware(const std::string &encoder_id)
{
	return std::any_of(std::begin(HARDWARE_MARKS), std::end(HARDWARE_MARKS),
			   [&encoder_id](const char *mark) { return contains(encoder_id, mark); });
}

bool is_hardware_setting(const std::string &setting)
{
	return is_hardware(setting) || setting.rfind("amd", 0) == 0 || setting.rfind("apple", 0) == 0;
}

bool is_nvenc(const std::string &encoder_id)
{
	return contains(encoder_id, "nvenc");
}

Refusal picture_refusal(const PictureFacts &facts)
{
	if (!facts.hardware) {
		return Refusal::Software;
	}

	if (facts.scaled) {
		return Refusal::Scaling;
	}

	if (facts.nvenc && facts.nvenc_active >= NVENC_SESSIONS_LIMIT) {
		return Refusal::Sessions;
	}

	return facts.video_ready ? Refusal::None : Refusal::Canvas;
}

bool twins_page(const std::string &url, const AppOrigin &origin)
{
	std::string path = path_of(url);
	bool page = path == SCENE_PATH || (path.rfind(WIDGETS_PATH, 0) == 0 && path != BACKGROUND_PATH);

	return page && is_ours(url, origin);
}

std::string twin_url(const std::string &url)
{
	size_t hash = url.find('#');
	std::string fragment = hash == std::string::npos ? "" : url.substr(hash);
	std::string head = url.substr(0, hash);
	size_t mark = head.find('?');
	std::string base = head.substr(0, mark);
	std::string query = mark == std::string::npos ? "" : head.substr(mark + 1);
	std::string kept;
	size_t start = 0;

	while (start <= query.size() && !query.empty()) {
		size_t end = query.find('&', start);
		std::string part = query.substr(start, end == std::string::npos ? std::string::npos : end - start);

		if (!part.empty() && part != "out" && part.rfind("out=", 0) != 0) {
			kept += part + "&";
		}

		start = end == std::string::npos ? query.size() + 1 : end + 1;
	}

	return base + "?" + kept + "out=" + OUT_WORD + fragment;
}

TwinPlan plan_twin(const Node &program, const AppOrigin &origin)
{
	Walk state = {origin, TwinPlan()};

	walk(state, program, 0, false);

	return state.plan;
}

std::string plan_signature(const TwinPlan &plan)
{
	std::string text = plan.partial ? "partial|" : "whole|";

	for (const std::string &uuid : plan.browsers) {
		text += "b:" + uuid + ";";
	}

	for (const std::string &uuid : plan.scenes) {
		text += "s:" + uuid + ";";
	}

	return text;
}

bool same_video(const VideoFacts &canvas, const VideoFacts &main)
{
	bool sizes = canvas.base_width == main.base_width && canvas.base_height == main.base_height &&
		     canvas.output_width == main.output_width && canvas.output_height == main.output_height;
	bool frames = canvas.fps_num == main.fps_num && canvas.fps_den == main.fps_den;
	bool colour = canvas.format == main.format && canvas.colorspace == main.colorspace &&
		      canvas.range == main.range;

	return sizes && frames && colour;
}

const char *canvas_word(const CanvasFacts &facts)
{
	if (!facts.ready) {
		return "none";
	}

	return facts.partial ? "partial" : "ready";
}

CopyStep copy_step(const std::string &mark, const std::string &copied, bool copy_running)
{
	if (mark == copied) {
		return CopyStep::Keep;
	}

	return copy_running ? CopyStep::Wait : CopyStep::Swap;
}

} // namespace overlay::youtube
