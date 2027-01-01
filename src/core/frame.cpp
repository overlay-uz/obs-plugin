/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "frame.hpp"

#include <algorithm>

#include <nlohmann/json.hpp>

namespace overlay {

namespace {

using nlohmann::json;

/* object_of — текст JSON → значение; пусто или не разбирается — `null`. */
json object_of(const std::string &text)
{
	if (text.empty()) {
		return nullptr;
	}

	json value = json::parse(text, nullptr, false, false);

	if (value.is_discarded()) {
		return nullptr;
	}

	return value;
}

} // namespace

/* step_string — знак внутри строки JSON: ложь — строка кончилась; обратная черта берёт следующий знак с собой. */
static bool step_string(char symbol, bool &escaped)
{
	if (escaped) {
		escaped = false;

		return true;
	}

	escaped = symbol == '\\';

	return symbol != '"';
}

size_t json_depth(const std::string &text)
{
	size_t depth = 0;
	size_t deepest = 0;
	bool in_string = false;
	bool escaped = false;

	for (char symbol : text) {
		if (in_string) {
			in_string = step_string(symbol, escaped);

			continue;
		}

		in_string = symbol == '"';
		depth += symbol == '{' || symbol == '[' ? 1 : 0;
		depth -= (symbol == '}' || symbol == ']') && depth > 0 ? 1 : 0;
		deepest = std::max(deepest, depth);
	}

	return deepest;
}

json parsed_object(const std::string &text)
{
	json value = json::parse(text, nullptr, false, false);

	return value.is_object() ? value : json::object();
}

std::string json_text(const json &object, const char *name)
{
	auto field = object.find(name);

	if (field == object.end() || !field->is_string()) {
		return "";
	}

	return field->get<std::string>();
}

Parsed parse_request(const std::string &text)
{
	Parsed parsed;

	if (json_depth(text) > DEPTH_LIMIT) {
		parsed.error = "frame nests too deep";

		return parsed;
	}

	json frame = json::parse(text, nullptr, false, false);

	if (frame.is_discarded() || !frame.is_object()) {
		parsed.error = "frame is not a JSON object";

		return parsed;
	}

	parsed.request.id = json_text(frame, "id");
	parsed.request.type = json_text(frame, "type");

	if (parsed.request.id.empty() || parsed.request.type.empty()) {
		parsed.error = "frame has no id or type";

		return parsed;
	}

	auto data = frame.find("data");

	if (data != frame.end() && !data->is_null() && !data->is_object()) {
		parsed.error = "data is not an object";

		return parsed;
	}

	if (data != frame.end() && data->is_object()) {
		parsed.request.data = data->dump();
	}

	return parsed;
}

std::string response_frame(const std::string &id, const Status &status, const std::string &data)
{
	json frame = {
		{"id", id},
		{"status",
		 {
			 {"result", status.result},
			 {"code", status.code},
			 {"comment", status.comment},
		 }},
		{"data", object_of(data)},
	};

	return frame.dump(-1, ' ', false, json::error_handler_t::replace);
}

std::string busy_frame(const std::string &text)
{
	json frame = json::parse(text, nullptr, false, false);
	std::string id = frame.is_object() ? json_text(frame, "id") : "";

	if (id.empty()) {
		return "";
	}

	Status status;

	status.code = NOT_READY_CODE;
	status.comment = "the plugin's request queue is full";

	return response_frame(id, status, "");
}

std::string event_frame(const std::string &type, const std::string &data)
{
	json frame = {
		{"type", type},
		{"data", object_of(data)},
	};

	return frame.dump(-1, ' ', false, json::error_handler_t::replace);
}

} // namespace overlay
