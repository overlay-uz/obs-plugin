/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "clip_index.hpp"

#include <algorithm>
#include <optional>

#include <nlohmann/json.hpp>

#include "clip_requests.hpp"
#include "frame.hpp"

namespace overlay::clip {

namespace {

using nlohmann::json;

const char *const RAW_PREFIX = "raw-";
const char *const RAW_SUFFIX = ".mp4";

/* whole — целое поле не меньше нуля; иначе пусто. */
std::optional<long long> whole(const json &row, const char *name)
{
	auto field = row.find(name);

	if (field == row.end() || !field->is_number_integer() || field->get<long long>() < 0) {
		return std::nullopt;
	}

	return field->get<long long>();
}

std::optional<bool> flag(const json &row, const char *name)
{
	auto field = row.find(name);

	if (field == row.end() || !field->is_boolean()) {
		return std::nullopt;
	}

	return field->get<bool>();
}

std::optional<RawRow> read_raw(const json &row)
{
	std::string id = json_text(row, "id");
	std::optional<long long> end = whole(row, "end");
	std::optional<long long> ms = whole(row, "ms");
	std::optional<long long> bytes = whole(row, "bytes");
	std::optional<bool> ready = flag(row, "ready");

	if (!is_id(id) || !end.has_value() || !ms.has_value() || !bytes.has_value() || !ready.has_value()) {
		return std::nullopt;
	}

	return RawRow{id, *end, *ms, *bytes, *ready};
}

std::optional<ClipRow> read_clip(const json &row)
{
	std::string id = json_text(row, "id");
	std::string path = json_text(row, "path");
	std::optional<long long> ms = whole(row, "ms");
	std::optional<long long> bytes = whole(row, "bytes");
	std::optional<bool> gone = flag(row, "gone");

	if (!is_id(id) || path.empty() || !ms.has_value() || !bytes.has_value() || !gone.has_value()) {
		return std::nullopt;
	}

	return ClipRow{id, path, *ms, *bytes, *gone};
}

/* read_rows — список строк; ложь — списка нет или хоть одна строка кривая. */
template<typename Row>
bool read_rows(const json &list, std::optional<Row> (*read)(const json &row), std::vector<Row> &rows)
{
	if (!list.is_array()) {
		return false;
	}

	for (const json &item : list) {
		std::optional<Row> row = item.is_object() ? read(item) : std::nullopt;

		if (!row.has_value()) {
			return false;
		}

		rows.push_back(*row);
	}

	return true;
}

} // namespace

std::string index_text(const Index &index)
{
	json raws = json::array();
	json clips = json::array();

	for (const RawRow &raw : index.raws) {
		raws.push_back({
			{"id", raw.id},
			{"end", raw.end_wall_ms},
			{"ms", raw.ms},
			{"bytes", raw.bytes},
			{"ready", raw.ready},
		});
	}

	for (const ClipRow &clip : index.clips) {
		clips.push_back({
			{"id", clip.id},
			{"path", clip.path},
			{"ms", clip.ms},
			{"bytes", clip.bytes},
			{"gone", clip.gone},
		});
	}

	json data = {
		{"raws", raws},
		{"clips", clips},
	};

	return data.dump(2, ' ', false, json::error_handler_t::replace);
}

Index parse_index(const std::string &text)
{
	json given = parsed_object(text);
	Index index;

	bool good = given.contains("raws") && given.contains("clips") &&
		    read_rows(given["raws"], read_raw, index.raws) && read_rows(given["clips"], read_clip, index.clips);

	return good ? index : Index();
}

std::string raw_file(const std::string &id)
{
	return RAW_PREFIX + id + RAW_SUFFIX;
}

std::string raw_id(const std::string &file)
{
	const std::string prefix = RAW_PREFIX;
	const std::string suffix = RAW_SUFFIX;

	if (file.size() <= prefix.size() + suffix.size()) {
		return "";
	}

	std::string id = file.substr(prefix.size(), file.size() - prefix.size() - suffix.size());

	return is_id(id) && raw_file(id) == file ? id : "";
}

} // namespace overlay::clip
