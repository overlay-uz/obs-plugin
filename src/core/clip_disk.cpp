/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "clip_disk.hpp"

#include <algorithm>
#include <sstream>
#include <system_error>
#include <utility>

#include "clip_name.hpp"
#include "clip_requests.hpp"
#include "file_door.hpp"

namespace overlay::clip {

namespace {

namespace fs = std::filesystem;

const char *const HALF_SUFFIX = ".part"; // половина клипа у резака (`clip_mp4.cpp`)

void remove_file(const fs::path &path)
{
	std::error_code error;

	fs::remove(path, error);
}

long long size_of(const fs::path &path)
{
	std::error_code error;
	std::uintmax_t bytes = fs::file_size(path, error);

	return error ? 0 : static_cast<long long>(bytes);
}

/* is_absent — файла точно нет; он есть, но не отдаёт даже своих свойств — это не «нет». */
bool is_absent(const fs::path &path)
{
	std::error_code error;

	return fs::status(path, error).type() == fs::file_type::not_found;
}

/* drop_file — файла больше нет; пусто — вышло, иначе причина. */
std::string drop_file(const fs::path &path)
{
	remove_file(path);

	return is_absent(path) ? "" : "remove";
}

/* read_index — текст индекса; файл держит другая программа — ещё несколько чтений, пока не поднят `stop`. */
FileText read_index(const ShelfAsk &ask, const std::atomic<bool> &stop)
{
	const std::string path = text_of(ask.folder / INDEX_FILE);

	return read_patiently([&path] { return read_file(path); }, rests_until(stop, ask.pause));
}

/* sweep — удалить файлы нашего вида, кроме названных: их индекс не знает. */
void sweep(const fs::path &folder, const std::vector<RawRow> &kept)
{
	std::vector<fs::path> strays;
	std::error_code error;

	for (fs::directory_iterator entry(folder, error); !error && entry != fs::directory_iterator();
	     entry.increment(error)) {
		std::string id = raw_id(text_of(entry->path().filename()));
		bool known = std::any_of(kept.begin(), kept.end(), [&id](const RawRow &raw) { return raw.id == id; });

		if (!id.empty() && !known) {
			strays.push_back(entry->path());
		}
	}

	for (const fs::path &stray : strays) {
		remove_file(stray);
	}
}

/* judge — строка сырого после запуска: недописанный проверен по файлу; ложь — строки больше нет. */
bool judge(RawRow &raw, const ShelfAsk &ask, const std::atomic<bool> &stop)
{
	fs::path file = ask.folder / raw_file(raw.id);

	if (raw.ready) {
		return !is_absent(file);
	}

	FileFacts facts = look_at_raw({file, ask.probe_file, ask.pause}, READ_TRIES, stop);

	if (facts.reason == UNREAD_REASON) {
		return true;
	}

	raw.ready = facts.reason.empty();
	raw.ms = facts.ms;
	raw.bytes = facts.bytes;

	return raw.ready;
}

/* is_half — так кончается путь половины клипа: записка о другом файле ничего не удаляет. */
bool is_half(const std::string &path)
{
	const std::string ending = std::string(".mp4") + HALF_SUFFIX;

	return path.size() > ending.size() && path.compare(path.size() - ending.size(), ending.size(), ending) == 0;
}

/* read_halves — половины из записки, по пути в строке; записка есть, но не прочиталась — пусто. */
std::optional<std::vector<std::string>> read_halves(const fs::path &folder)
{
	FileText note = read_file(text_of(folder / CUTTING_FILE));
	std::istringstream lines(note.text);
	std::vector<std::string> halves;
	std::string line;

	if (note.state == FileState::Unread) {
		return std::nullopt;
	}

	while (std::getline(lines, line)) {
		if (is_half(line)) {
			halves.push_back(line);
		}
	}

	return halves;
}

/* write_halves — записка о половинах; ни одной — нет и записки; пусто — вышло, иначе причина. */
std::string write_halves(const fs::path &folder, const std::vector<std::string> &halves)
{
	fs::path note = folder / CUTTING_FILE;
	std::string text;

	if (halves.empty()) {
		return drop_file(note);
	}

	for (const std::string &half : halves) {
		text += (text.empty() ? "" : "\n") + half;
	}

	return write_file(text_of(note), text);
}

/* add_half — ещё одна половина в записку; прежняя не прочиталась — она остаётся как есть; ответ — как у записи. */
std::string add_half(const fs::path &folder, const std::string &half)
{
	std::optional<std::vector<std::string>> halves = read_halves(folder);

	if (!halves.has_value()) {
		return UNREAD_REASON;
	}

	halves->push_back(half);

	return write_halves(folder, *halves);
}

/* took_away — половины точно нет: удалена, или её папка отвечает, а файла в ней не было. */
bool took_away(const std::string &half)
{
	fs::path path = path_of(half);
	std::error_code error;
	bool removed = fs::remove(path, error);

	return removed || (!error && fs::is_directory(path.parent_path(), error));
}

/* probe_safely, cut_safely — что бросило (кончилась память), то не вышло: сырой и клип не висят в работе вечно. */
Probe probe_safely(const fs::path &file, const ProbeFile &probe_file)
{
	try {
		return probe_file(file);
	} catch (...) {
		return {UNREAD_REASON, 0};
	}
}

Cut cut_safely(const MakeAsk &ask, const fs::path &target, const std::function<Cut(const fs::path &target)> &cut_file)
{
	fs::path shelf = ask.raw.file.parent_path();
	Cut cut = {"write", 0, 0};

	ask.unsaved(add_half(shelf, text_of(target) + HALF_SUFFIX));

	try {
		cut = cut_file(target);
	} catch (...) {
		cut = {"write", 0, 0};
	}

	ask.unsaved(clear_halves(shelf));

	return cut;
}

} // namespace

fs::path path_of(const std::string &text)
{
	return fs::u8path(text);
}

std::string text_of(const fs::path &path)
{
	return path.u8string();
}

std::optional<Index> read_shelf(const ShelfAsk &ask, const std::atomic<bool> &stop)
{
	FileText file = read_index(ask, stop);

	if (file.state == FileState::Unread) {
		return std::nullopt;
	}

	Index stored = parse_index(file.text);
	Index index;

	for (RawRow &raw : stored.raws) {
		if (!is_old(raw.end_wall_ms, ask.wall_ms) && judge(raw, ask, stop)) {
			index.raws.push_back(raw);
		}
	}

	sweep(ask.folder, index.raws);

	index.clips = std::move(stored.clips);

	return index;
}

bool ShelfReads::begin()
{
	if (reading || phase == Phase::Read) {
		return false;
	}

	reading = true;

	return true;
}

bool ShelfReads::end(bool was_read)
{
	bool again = !was_read && !timed;

	reading = false;
	phase = was_read ? Phase::Read : Phase::Unread;
	timed = timed || again;

	return again;
}

void ShelfReads::due()
{
	timed = false;
}

bool ShelfReads::unread() const
{
	return phase == Phase::Unread;
}

std::string UnsavedLines::index(const std::string &fault)
{
	return line("the index", fault);
}

std::string UnsavedLines::halves(const std::string &fault)
{
	return line("the list of halves", fault);
}

std::string UnsavedLines::line(const std::string &what, const std::string &fault)
{
	std::string words = what + " was not saved (" + fault + ")";
	bool is_new = !fault.empty() && told.insert(words).second;

	return is_new ? words : "";
}

std::string clear_halves(const fs::path &folder)
{
	std::optional<std::vector<std::string>> halves = read_halves(folder);

	if (!halves.has_value()) {
		return UNREAD_REASON;
	}

	halves->erase(std::remove_if(halves->begin(), halves->end(), took_away), halves->end());

	return write_halves(folder, *halves);
}

std::string write_index(const fs::path &folder, const Index &index)
{
	fs::path file = folder / INDEX_FILE;
	std::error_code error;

	if (index.raws.empty() && index.clips.empty()) {
		std::string fault = drop_file(file);

		remove_file(folder);

		return fault;
	}

	fs::create_directories(folder, error);

	return write_file(text_of(file), index_text(index));
}

void remove_raws(const fs::path &folder, const std::vector<std::string> &ids)
{
	for (const std::string &id : ids) {
		if (is_id(id)) {
			remove_file(folder / raw_file(id));
		}
	}
}

void remove_all_raws(const fs::path &folder)
{
	sweep(folder, {});
}

FileFacts look_at_raw(const RawAsk &ask, int tries, const std::atomic<bool> &stop)
{
	if (is_absent(ask.file)) {
		return {"missing", "", 0, 0};
	}

	std::function<bool()> wait = rests_until(stop, ask.pause);
	Probe seen = probe_safely(ask.file, ask.probe_file);

	for (int i = 1; seen.reason == UNREAD_REASON && i < tries && wait(); i++) {
		seen = probe_safely(ask.file, ask.probe_file);
	}

	return {seen.reason, "", seen.ms, size_of(ask.file)};
}

std::optional<FileFacts> look_at_saved(const RawAsk &ask, const std::atomic<bool> &stop)
{
	FileFacts facts = look_at_raw(ask, HELD_TRIES, stop);

	if (facts.reason == UNREAD_REASON && stop) {
		return std::nullopt;
	}

	return facts;
}

FileFacts make_clip(const MakeAsk &ask, const CutFile &cut_file, const std::atomic<bool> &stop)
{
	std::error_code error;
	bool held = !stop && look_at_raw(ask.raw, HELD_TRIES, stop).reason == UNREAD_REASON;

	if (stop) {
		return {"stopped", "", 0, 0};
	}

	if (held) {
		return {UNREAD_REASON, "", 0, 0};
	}

	fs::create_directories(ask.folder, error);

	if (error) {
		return {"write", "", 0, 0};
	}

	fs::path target = free_path(ask.folder, ask.stem);
	Cut cut = cut_safely(ask, target, [&ask, &cut_file, &stop](const fs::path &file) {
		return cut_file(ask.raw.file, file, ask.window, stop);
	});

	if (cut.reason == "write" && free_bytes(ask.folder) < size_of(ask.raw.file)) {
		return {"space", "", 0, 0};
	}

	if (!cut.reason.empty()) {
		return {cut.reason, "", 0, 0};
	}

	return {"", text_of(target), cut.ms, cut.bytes};
}

bool is_file(const fs::path &path)
{
	std::error_code error;

	return fs::is_regular_file(path, error);
}

Shelf::ClipLook look_at_clips(const std::vector<ClipRow> &clips, const IsThere &is_there, const std::atomic<bool> &stop)
{
	Shelf::ClipLook look;

	for (const ClipRow &clip : clips) {
		if (stop) {
			break;
		}

		look.asked.push_back(clip.id);

		if (is_there(path_of(clip.path))) {
			look.present.push_back(clip.id);
		}
	}

	return look;
}

long long free_bytes(const fs::path &folder)
{
	std::error_code error;
	fs::path place = folder;

	while (!place.empty() && !fs::exists(place, error) && place.has_parent_path() && place != place.parent_path()) {
		place = place.parent_path();
	}

	if (place.empty()) {
		return 0;
	}

	fs::space_info space = fs::space(place, error);

	return error ? 0 : static_cast<long long>(space.available);
}

fs::path clips_folder(const std::string &record_path, const std::string &videos)
{
	fs::path records = path_of(record_path);
	std::error_code error;
	bool usable = record_path.find("://") == std::string::npos && records.is_absolute() &&
		      fs::is_directory(records, error);

	return (usable ? records : path_of(videos)) / "overlay.uz";
}

} // namespace overlay::clip
