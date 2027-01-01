/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <string>
#include <vector>

namespace overlay::clip {

const char *const INDEX_FILE = "index.json";
const size_t CLIPS_KEPT = 50; // столько клипов этой установки помнится

/* RawRow — сырой файл в памяти между запусками; `ready` ложно — OBS закрылся, пока он писался. */
struct RawRow {
	std::string id;
	long long end_wall_ms = 0; // когда был последний кадр
	long long ms = 0;
	long long bytes = 0;
	bool ready = false;
};

/* ClipRow — готовый клип; `gone` — файла на месте уже нет. */
struct ClipRow {
	std::string id;
	std::string path; // UTF-8; наружу не уходит никогда
	long long ms = 0;
	long long bytes = 0;
	bool gone = false;
};

/* Index — `index.json` папки сырых: сырые и клипы, новые первыми. */
struct Index {
	std::vector<RawRow> raws;
	std::vector<ClipRow> clips;
};

/* index_text — индекс → текст файла. */
std::string index_text(const Index &index);

/* parse_index — текст → индекс; битый хоть в одном поле — пустой. */
Index parse_index(const std::string &text);

/* raw_file — имя файла сырого: `raw-<id>.mp4`. */
std::string raw_file(const std::string &id);

/* raw_id — id по имени файла; имя не нашего вида — пусто. */
std::string raw_id(const std::string &file);

} // namespace overlay::clip
