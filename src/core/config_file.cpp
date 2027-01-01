/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "config_file.hpp"

#include <algorithm>

#include <nlohmann/json.hpp>

namespace overlay {

namespace {

using nlohmann::json;
using Targets = std::vector<local::StoredTarget>;

/* fields_of — поля настроек, как они лежат в файле. */
json fields_of(const Config &config)
{
	return json::parse(config_text("", config));
}

bool has_id(const Targets &targets, const std::string &id)
{
	return std::any_of(targets.begin(), targets.end(),
			   [&id](const local::StoredTarget &one) { return one.id == id; });
}

/*
 * typed_again — цель запуска, которой стример ввёл цель файла заново: те же площадка, адрес, холст и подсказка ключа.
 *
 * Заметки:
 * - Обе ушли бы в эфир на один ключ. Ключ короче 12 знаков подсказки не даёт, и такие цели остаются обе.
 */
Targets::const_iterator typed_again(const local::StoredTarget &target, const Targets &typed)
{
	return std::find_if(typed.begin(), typed.end(), [&target](const local::StoredTarget &one) {
		bool same_place = one.platform == target.platform && one.url == target.url &&
				  one.canvas == target.canvas;

		return same_place && !target.hint.empty() && one.hint == target.hint;
	});
}

/*
 * joined_targets — цели файла, за ними новые цели запуска; сверх предела не помещаются последние.
 *
 * Заметки:
 * - Введённая заново встаёт на место своей цели из файла: за остальными предел срезал бы и её, и сохранённой не
 *   осталось бы вовсе.
 */
Targets joined_targets(const Targets &file, const Targets &run)
{
	Targets joined;
	Targets known = file;

	known.insert(known.end(), run.begin(), run.end());

	for (local::StoredTarget target : file) {
		auto again = typed_again(target, run);

		if (again != run.end()) {
			target = *again;
		} else if (has_id(run, target.id)) {
			target.id = local::new_id(known);
			known.push_back(target);
		}

		if (!has_id(joined, target.id)) {
			joined.push_back(target);
		}
	}

	for (const local::StoredTarget &target : run) {
		if (!has_id(joined, target.id)) {
			joined.push_back(target);
		}
	}

	joined.resize(std::min(joined.size(), stream::TARGETS_LIMIT));

	return joined;
}

/* without_room — цели запуска, которых нет среди сложенных, словами журнала: id и площадка. */
std::vector<std::string> without_room(const Targets &run, const Targets &joined)
{
	std::vector<std::string> words;

	for (const local::StoredTarget &target : run) {
		if (!has_id(joined, target.id)) {
			words.push_back(target.id + " (" + stream::platform_word(target.platform) + ")");
		}
	}

	return words;
}

/* joined_look — записи файла о своём в OBS и записи запуска там, где у файла своей нет. */
look::Own joined_look(const look::Own &file, const look::Own &run)
{
	look::Own joined = file;

	for (const auto &[collection, own] : run.collections) {
		look::CollectionOwn &kept = joined.collections[collection];

		if (!kept.transition.has_value()) {
			kept.transition = own.transition;
		}

		if (kept.camera_source.empty()) {
			kept.camera_source = own.camera_source;
		}
	}

	return joined;
}

} // namespace

std::set<std::string> changed_fields(const Config &before, const Config &after)
{
	json old_fields = fields_of(before);
	json new_fields = fields_of(after);
	std::set<std::string> changed;

	for (auto field = new_fields.begin(); field != new_fields.end(); ++field) {
		if (old_fields[field.key()] != *field) {
			changed.insert(field.key());
		}
	}

	return changed;
}

Config with_run(const Config &file, const RunConfig &run)
{
	json fields = fields_of(file);
	json run_fields = fields_of(run.config);

	for (const std::string &field : run.changed) {
		fields[field] = run_fields[field];
	}

	Config config = parse_config(fields.dump()).config;

	if (run.changed.count("token") > 0) {
		take_pairing(config, run.config);
	}

	config.targets = joined_targets(file.targets, run.config.targets);
	config.look_own = joined_look(file.look_own, run.config.look_own);
	config.placed = file.placed;

	for (const std::string &id : run.config.placed) {
		if (std::find(config.placed.begin(), config.placed.end(), id) == config.placed.end()) {
			config.placed.push_back(id);
		}
	}

	return config;
}

FileState ConfigFile::load(FileDoor given)
{
	door = std::move(given);

	FileText file = read_patiently(door.read, door.wait);

	unread = file.state == FileState::Unread;

	if (!unread) {
		run.config = take(file);
	}

	if (file.state == FileState::Absent) {
		door.write(text);
	}

	return file.state;
}

bool ConfigFile::read_again()
{
	if (!unread) {
		return false;
	}

	FileText file = door.read();

	unread = file.state == FileState::Unread;

	if (unread) {
		return false;
	}

	Config joined = with_run(take(file), run);

	unplaced = without_room(run.config.targets, joined.targets);
	run.config = joined;
	run.changed.clear();

	return true;
}

SaveWord ConfigFile::change(const std::function<void(Config &config)> &edit)
{
	Config before = run.config;

	edit(run.config);

	if (unread) {
		run.changed.merge(changed_fields(before, run.config));
		read_again();
	}

	if (unread) {
		return SaveWord::Waits;
	}

	std::string next = config_text(text, run.config);

	if (!door.write(next)) {
		return SaveWord::Failed;
	}

	text = next;

	return SaveWord::Saved;
}

/* take — настройки файла, а его нет — умолчания; текст остаётся основой следующей записи. */
Config ConfigFile::take(const FileText &file)
{
	text = file.state == FileState::Absent ? default_config_text() : file.text;

	ConfigRead read = parse_config(text);

	wrong = read.problem;

	return read.config;
}

} // namespace overlay
