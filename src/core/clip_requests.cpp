/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "clip_requests.hpp"

#include <algorithm>
#include <optional>

#include "frame.hpp"

namespace overlay::clip {

namespace {

using nlohmann::json;

const int CLIPS_VERSION = 1;
const size_t ID_LIMIT = 40;
const char *const TAIL_PREFIX = "tail-";

Answer refused(const std::string &comment)
{
	Answer answer;

	answer.ready = true;
	answer.code = LIMIT_CODE;
	answer.comment = comment;

	return answer;
}

/* id_in — поле запроса, если это id; иначе пусто. */
std::string id_in(const json &given, const char *name)
{
	std::string text = json_text(given, name);

	return is_id(text) ? text : "";
}

/*
 * whole_in — целое поле запроса; дробь, текст или нет поля — пусто.
 *
 * Заметки:
 * - Огромное число прижимается к `FROM_CAP_MS`: сверх `long long` nlohmann хранит его без знака, и приведение дало бы
 *   минус.
 */
std::optional<long long> whole_in(const json &given, const char *name)
{
	auto field = given.find(name);

	if (field == given.end() || !field->is_number_integer()) {
		return std::nullopt;
	}

	if (field->is_number_unsigned() &&
	    field->get<unsigned long long>() > static_cast<unsigned long long>(FROM_CAP_MS)) {
		return FROM_CAP_MS;
	}

	return field->get<long long>();
}

Answer run_want(const json &given, const ClipHandlers &handlers)
{
	auto on = given.find("on");

	if (on == given.end() || !on->is_boolean()) {
		return refused("on is not a flag");
	}

	return handlers.want(on->get<bool>());
}

Answer run_save(const json &given, const ClipHandlers &handlers)
{
	std::string raw = id_in(given, "raw");

	if (raw.empty() || is_tail_id(raw)) {
		return refused("raw is not an id");
	}

	return handlers.save(raw);
}

Answer run_drop(const json &given, const ClipHandlers &handlers)
{
	auto list = given.find("raws");

	if (list == given.end() || !list->is_array() || list->size() > DROP_LIMIT) {
		return refused("raws is not a list of at most 16 ids");
	}

	std::vector<std::string> raws;

	for (const json &item : *list) {
		if (!item.is_string() || !is_id(item.get<std::string>())) {
			return refused("raws has something that is not an id");
		}

		raws.push_back(item.get<std::string>());
	}

	return handlers.drop(raws);
}

Answer run_cut(const json &given, const ClipHandlers &handlers)
{
	CutAsk ask;
	std::optional<long long> from = whole_in(given, "from");
	std::optional<long long> ms = whole_in(given, "ms");
	auto name = given.find("name");

	ask.clip = id_in(given, "clip");
	ask.raw = id_in(given, "raw");

	if (ask.clip.empty() || ask.raw.empty()) {
		return refused("clip or raw is not an id");
	}

	if (!from.has_value() || *from < 0 || !ms.has_value() || *ms < CLIP_MIN_MS || *ms > CLIP_MAX_MS) {
		return refused("the window is not 5 to 90 seconds");
	}

	if (name == given.end() || !name->is_string()) {
		return refused("name is not a text");
	}

	ask.window.from_ms = *from;
	ask.window.ms = *ms;
	ask.name = name->get<std::string>();

	return handlers.cut(ask);
}

} // namespace

const std::vector<std::string> &request_names()
{
	static const std::vector<std::string> names = {
		WANT_REQUEST, SAVE_REQUEST, DROP_REQUEST, CUT_REQUEST, FOLDER_REQUEST,
	};

	return names;
}

bool is_clip_request(const std::string &type)
{
	const std::vector<std::string> &names = request_names();

	return std::find(names.begin(), names.end(), type) != names.end();
}

bool is_id(const std::string &text)
{
	return !text.empty() && text.size() <= ID_LIMIT && std::all_of(text.begin(), text.end(), [](char symbol) {
		return (symbol >= 'a' && symbol <= 'z') || (symbol >= '0' && symbol <= '9') || symbol == '-';
	});
}

bool is_tail_id(const std::string &text)
{
	return text.rfind(TAIL_PREFIX, 0) == 0;
}

Answer word_answer(const char *key, const std::string &word)
{
	json data = json::object();
	Answer answer;

	if (!word.empty()) {
		data[key] = word;
	}

	answer.ready = true;
	answer.code = SUCCESS_CODE;
	answer.data = data.dump();

	return answer;
}

Answer cut_answer(const std::string &word)
{
	return word.empty() ? refused("too many new clips in a day") : word_answer("cut", word);
}

Answer handle_request(const std::string &type, const std::string &data, const ClipHandlers &handlers)
{
	if (!handlers.open || !handlers.open()) {
		return refused("clips are off in this room");
	}

	json given = parsed_object(data);

	if (type == WANT_REQUEST) {
		return run_want(given, handlers);
	}

	if (type == SAVE_REQUEST) {
		return run_save(given, handlers);
	}

	if (type == DROP_REQUEST) {
		return run_drop(given, handlers);
	}

	return type == CUT_REQUEST ? run_cut(given, handlers) : handlers.folder();
}

json hello_part()
{
	return {
		{"version", CLIPS_VERSION},
	};
}

} // namespace overlay::clip
