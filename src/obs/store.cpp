/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "store.hpp"

#include <obs-module.h>
#include <util/platform.h>
#include <plugin-support.h>

namespace overlay {

std::string module_config_path(const char *file)
{
	char *found = obs_module_config_path(file);
	std::string copy = found == nullptr ? "" : found;

	bfree(found);

	return copy;
}

FileDoor module_file_door(const char *file)
{
	static StartPauses pauses(rest_between_reads);
	std::string path = module_config_path(file);
	FileDoor door;

	door.read = [path] {
		return read_file(path);
	};
	door.write = [path](const std::string &text) {
		return os_quick_write_utf8_file_safe(path.c_str(), text.c_str(), text.size(), false, "tmp", nullptr);
	};
	door.wait = [] {
		return pauses.wait();
	};

	os_mkdirs(module_config_path("").c_str());

	return door;
}

/*
 * load — чтение при загрузке модуля; короткие повторы у файла, который держит другая программа.
 *
 * Заметки:
 * - Строки журнала без пути: в нём имя пользователя Windows.
 */
void Store::load()
{
	std::lock_guard<std::mutex> lock(mutex);
	FileState state = file.load(module_file_door("config.json"));

	if (state == FileState::Absent) {
		obs_log(LOG_INFO, "wrote the default config");
	}

	if (state == FileState::Unread) {
		obs_log(LOG_WARNING,
			"the config is there but cannot be read: defaults for now, nothing is written over it");
	}

	tell_problem();
}

bool Store::read_again()
{
	std::lock_guard<std::mutex> lock(mutex);

	if (!file.read_again()) {
		return false;
	}

	tell_read_late("its settings are back, joined with the changes of this run");

	return true;
}

Config Store::config()
{
	std::lock_guard<std::mutex> lock(mutex);

	return file.config();
}

void Store::save_mic(const MicTarget &target)
{
	change([&target](Config &config) { config.mic = target; });
}

void Store::save_token(const std::string &sealed)
{
	change([&sealed](Config &config) { config.token = sealed; });
}

void Store::forget_pairing()
{
	change([](Config &config) { overlay::forget_pairing(config); });
}

void Store::save_room_flags(const RoomFlags &flags)
{
	change([&flags](Config &config) { config.room_flags = flags; });
}

void Store::save_room_links(const RoomLinks &links)
{
	change([&links](Config &config) { config.room_links = links; });
}

void Store::save_targets(const std::vector<local::StoredTarget> &targets)
{
	change([&targets](Config &config) { config.targets = targets; });
}

void Store::save_look_own(const look::Own &own)
{
	change([&own](Config &config) { config.look_own = own; });
}

void Store::save_docks(const std::function<void(Config &config)> &edit)
{
	change(edit);
}

/*
 * change — правка и запись под замком; непрочитанный файл читается перед записью ещё раз (`ConfigFile`).
 *
 * Заметки:
 * - Прочитался здесь — запуск уже взял умолчания, и связь по файлу поднимет только старт OBS. Журнал не говорит
 *   «следующий»: запись доков на `FINISHED_LOADING` идёт раньше, чем запуск берёт токен.
 */
void Store::change(const std::function<void(Config &config)> &edit)
{
	std::lock_guard<std::mutex> lock(mutex);
	bool waited = file.is_unread();
	SaveWord word = file.change(edit);

	if (waited && !file.is_unread()) {
		tell_read_late("its settings are in memory, but only a start of OBS raises the link by them");
	}

	if (word == SaveWord::Waits) {
		obs_log(LOG_WARNING, "the config still cannot be read: the change waits in memory");
	}

	if (word == SaveWord::Failed) {
		obs_log(LOG_WARNING, "could not save the config");
	}
}

/* tell_read_late — файл прочитался не сразу: что из него в силе уже сейчас и какие цели не поместились. */
void Store::tell_read_late(const char *effect)
{
	obs_log(LOG_INFO, "the config is read at last: %s", effect);

	for (const std::string &target : file.left_out()) {
		obs_log(LOG_WARNING, "multistream target %s: no room for it, the config holds eight already",
			target.c_str());
	}

	tell_problem();
}

void Store::tell_problem()
{
	if (!file.problem().empty()) {
		obs_log(LOG_WARNING, "%s", file.problem().c_str());
	}
}

} // namespace overlay
