/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "clip_shelf.hpp"

#include <algorithm>

namespace overlay::clip {

namespace {

const char *const WRITING = "writing";
const char *const CUTTING = "cutting";
const char *const READY = "ready";
const char *const FAILED = "failed";
const char *const UNREAD = "unread"; // только у сырого и только здесь: сервер этого слова не знает
const char *const GONE = "gone";
const char *const TAKEN = "taken";

bool holds(const std::vector<std::string> &ids, const std::string &id)
{
	return std::find(ids.begin(), ids.end(), id) != ids.end();
}

/* drop_if — убрать из списка всех, о ком `leaves` говорит «да». */
template<typename Item, typename Leaves> void drop_if(std::vector<Item> &items, const Leaves &leaves)
{
	items.erase(std::remove_if(items.begin(), items.end(), leaves), items.end());
}

/*
 * takes_place — занимает ли сырой место среди восьми и в двух гигабайтах. За неудачным нет файла, а о непроверенном
 * сервер не знает: отказ из-за него он принял бы за полный диск.
 */
bool takes_place(const std::string &state)
{
	return state == WRITING || state == READY;
}

/* leaves_floor — и с файлом, который сейчас ляжет, у стримера останется его запас диска. */
bool leaves_floor(long long free_bytes, long long file_bytes)
{
	return free_bytes - file_bytes >= FREE_BYTES_FLOOR;
}

} // namespace

std::vector<std::string> Shelf::load(const Index &index)
{
	std::vector<std::string> files;

	for (const RawRow &row : index.raws) {
		if (holds(early, row.id)) {
			files.push_back(row.id);
		} else {
			raws.push_back({row, std::nullopt, row.ready ? READY : UNREAD});
		}
	}

	for (const ClipRow &row : index.clips) {
		clips.push_back({row, row.gone ? GONE : READY, ""});
	}

	early.clear();
	ready = true;

	return files;
}

bool Shelf::loaded() const
{
	return ready;
}

std::string Shelf::take_save(const SaveAsk &ask, const Moment &now)
{
	if (!ready) {
		return "busy";
	}

	if (knows_raw(ask.id)) {
		return TAKEN;
	}

	if (!ask.running) {
		return "idle";
	}

	if (!writing().empty()) {
		return "busy";
	}

	if (last_save.has_value() && now.steady - *last_save < SAVE_GAP) {
		return "soon";
	}

	size_t saved = static_cast<size_t>(std::count_if(raws.begin(), raws.end(), [](const Raw &raw) {
		return takes_place(raw.state) && !is_tail_id(raw.row.id);
	}));

	if (saved >= RAWS_LIMIT) {
		return "full";
	}

	if (!has_space(ask.free_bytes, weigh().heaviest)) {
		return "space";
	}

	last_save = now.steady;

	return put_writing(ask.id, now);
}

bool Shelf::knows_raw(const std::string &id) const
{
	return std::any_of(raws.begin(), raws.end(),
			   [&id](const Raw &raw) { return raw.row.id == id && raw.state != FAILED; });
}

std::string Shelf::take_tail(long long free_bytes, const Moment &now)
{
	if (!ready || !writing().empty() || !has_space(free_bytes, 0)) {
		return "";
	}

	long long number = now.wall_ms / 1000;

	while (knows_raw("tail-" + std::to_string(number))) {
		number++;
	}

	std::string id = "tail-" + std::to_string(number);

	put_writing(id, now);

	return id;
}

std::string Shelf::writing() const
{
	for (const Raw &raw : raws) {
		if (raw.state == WRITING) {
			return raw.row.id;
		}
	}

	return dropped_writing;
}

std::string Shelf::overdue(const Moment &now) const
{
	return now.steady - write_began >= WRITE_LIMIT ? writing() : "";
}

bool Shelf::put_raw(const std::string &id, const FileFacts &facts)
{
	if (id == dropped_writing) {
		dropped_writing.clear();

		return true;
	}

	auto raw = std::find_if(raws.begin(), raws.end(),
				[&id](const Raw &one) { return one.row.id == id && one.state == WRITING; });

	if (raw == raws.end()) {
		return true;
	}

	bool failed = !facts.reason.empty();

	raw->state = failed ? FAILED : READY;
	raw->row.ready = !failed;
	raw->row.ms = facts.ms;
	raw->row.bytes = facts.bytes;

	return failed;
}

std::vector<std::string> Shelf::drop(const std::vector<std::string> &ids)
{
	std::vector<std::string> files;

	if (!ready) {
		early.insert(early.end(), ids.begin(), ids.end());

		return files;
	}

	for (const std::string &id : ids) {
		auto raw = std::find_if(raws.begin(), raws.end(), [&id](const Raw &one) { return one.row.id == id; });

		if (raw == raws.end()) {
			continue;
		}

		if (raw->state == WRITING) {
			dropped_writing = id;
		} else {
			files.push_back(id);
		}

		raws.erase(raw);
	}

	return files;
}

std::vector<std::string> Shelf::drop_all()
{
	std::vector<std::string> ids;

	for (const Raw &raw : raws) {
		ids.push_back(raw.row.id);
	}

	return drop(ids);
}

std::vector<std::string> Shelf::expire(const Moment &now)
{
	std::vector<std::string> ids;

	for (const Raw &raw : raws) {
		if (raw.state != WRITING && is_old(raw.row.end_wall_ms, now.wall_ms)) {
			ids.push_back(raw.row.id);
		}
	}

	return drop(ids);
}

Shelf::CutWord Shelf::take_cut(const CutAsk &ask, long long free_bytes, Clock::time_point now)
{
	if (!ready) {
		return {"busy", false, 0};
	}

	auto known = std::find_if(clips.begin(), clips.end(), [&ask](const Clip &clip) {
		return clip.row.id == ask.clip && (clip.state == CUTTING || clip.state == READY);
	});

	if (known != clips.end()) {
		return {TAKEN, false, 0};
	}

	auto raw = std::find_if(raws.begin(), raws.end(),
				[&ask](const Raw &one) { return one.row.id == ask.raw && one.state == READY; });

	if (raw == raws.end()) {
		return {"missing", false, 0};
	}

	if (std::any_of(clips.begin(), clips.end(), [](const Clip &clip) { return clip.state == CUTTING; })) {
		return {"busy", false, 0};
	}

	// клип не тяжелее сырого, из которого вырезан
	if (!leaves_floor(free_bytes, raw->row.bytes)) {
		return {"space", false, 0};
	}

	if (over_pace(now)) {
		return {"", false, 0};
	}

	cuts.push_back(now);

	Clip fresh;

	fresh.row.id = ask.clip;
	fresh.state = CUTTING;

	drop_if(clips, [&ask](const Clip &clip) { return clip.state == FAILED || clip.row.id == ask.clip; });
	clips.insert(clips.begin(), fresh);
	clips.resize(std::min(clips.size(), CLIPS_KEPT));

	return {TAKEN, true, raw->row.end_wall_ms - raw->row.ms + ask.window.from_ms};
}

/* over_pace — новых клипов за сутки уже `CUTS_LIMIT`: дальше предел держит плагин, а не сервер. */
bool Shelf::over_pace(Clock::time_point now)
{
	while (!cuts.empty() && now - cuts.front() >= CUTS_PERIOD) {
		cuts.pop_front();
	}

	return cuts.size() >= CUTS_LIMIT;
}

void Shelf::put_clip(const std::string &id, const FileFacts &facts)
{
	for (Clip &clip : clips) {
		if (clip.row.id == id && clip.state == CUTTING) {
			clip.state = facts.reason.empty() ? READY : FAILED;
			clip.reason = facts.reason;
			clip.row.path = facts.path;
			clip.row.ms = facts.ms;
			clip.row.bytes = facts.bytes;
		}
	}
}

bool Shelf::see_clips(const ClipLook &look)
{
	bool changed = false;

	for (Clip &clip : clips) {
		bool judged = (clip.state == READY || clip.state == GONE) && holds(look.asked, clip.row.id);
		bool gone = judged && !holds(look.present, clip.row.id);

		if (judged && gone != clip.row.gone) {
			clip.row.gone = gone;
			clip.state = gone ? GONE : READY;
			changed = true;
		}
	}

	return changed;
}

void Shelf::fill(State &state, const Moment &now) const
{
	for (const Raw &raw : raws) {
		if (raw.state == UNREAD) {
			continue;
		}

		std::chrono::milliseconds steady_ago = std::chrono::duration_cast<std::chrono::milliseconds>(
			now.steady - raw.end.value_or(now.steady));
		long long ago = raw.end.has_value() ? steady_ago.count() : now.wall_ms - raw.row.end_wall_ms;

		state.raws.push_back({raw.row.id, raw.state, std::max(ago, 0LL), raw.row.ms, raw.row.bytes});
	}

	for (const Clip &clip : clips) {
		state.clips.push_back({clip.row.id, clip.state, clip.reason, clip.row.ms, clip.row.bytes});
	}
}

void Shelf::told()
{
	drop_if(raws, [](const Raw &raw) { return raw.state == FAILED; });
}

Index Shelf::index() const
{
	Index kept;

	for (const Raw &raw : raws) {
		if (raw.state != FAILED) {
			kept.raws.push_back(raw.row);
		}
	}

	for (const Clip &clip : clips) {
		if (clip.state == READY || clip.state == GONE) {
			kept.clips.push_back(clip.row);
		}
	}

	return kept;
}

/* put_writing — новый сырой на полке: его последний кадр — сейчас. */
std::string Shelf::put_writing(const std::string &id, const Moment &now)
{
	Raw raw;

	raw.row.id = id;
	raw.row.end_wall_ms = now.wall_ms;
	raw.end = now.steady;
	raw.state = WRITING;

	drop_if(raws, [&id](const Raw &one) { return one.row.id == id; });
	raws.insert(raws.begin(), raw);
	write_began = now.steady;

	return TAKEN;
}

Shelf::Weight Shelf::weigh() const
{
	Weight weight;

	for (const Raw &raw : raws) {
		if (takes_place(raw.state)) {
			weight.total += raw.row.bytes;
			weight.heaviest = std::max(weight.heaviest, raw.row.bytes);
		}
	}

	return weight;
}

/*
 * has_space — ляжет ли ещё один сырой: на диск — весь буфер, на полку — `raw_bytes`.
 *
 * Заметки:
 * - Просьба ждёт сырого не легче самого тяжёлого на полке: так же полку считает сервер, и `space` для него — слово о
 *   диске. Весь буфер и здесь отказывал бы там, где сервер видит место, и сильный момент пропадал бы.
 * - Хвост ложится и сверх предела, если полка до него не тяжелее: полная оставляла бы без хвоста каждый эфир.
 */
bool Shelf::has_space(long long free_bytes, long long raw_bytes) const
{
	return leaves_floor(free_bytes, BUFFER_BYTES) && weigh().total + raw_bytes <= RAWS_BYTES_LIMIT;
}

bool is_old(long long end_wall_ms, long long wall_ms)
{
	long long age = wall_ms - end_wall_ms;

	return age >= RAW_LIFE_MS || age < -CLOCK_BACK_MS;
}

} // namespace overlay::clip
