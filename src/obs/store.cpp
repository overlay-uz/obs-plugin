/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "store.hpp"

#include <obs-module.h>
#include <util/platform.h>
#include <plugin-support.h>

namespace overlay {

namespace {

/* module_config_path — путь в папке настроек плагина; пустое имя — сама папка. */
std::string module_config_path(const char *file)
{
	char *found = obs_module_config_path(file);
	std::string copy = found == nullptr ? "" : found;

	bfree(found);

	return copy;
}

std::string read_file(const std::string &path)
{
	char *text = os_quick_read_utf8_file(path.c_str());
	std::string copy = text == nullptr ? "" : text;

	bfree(text);

	return copy;
}

} // namespace

void Store::load()
{
	std::lock_guard<std::mutex> lock(mutex);

	path = module_config_path("config.json");

	if (!os_file_exists(path.c_str())) {
		std::string text = default_config_text();

		os_mkdirs(module_config_path("").c_str());
		os_quick_write_utf8_file(path.c_str(), text.c_str(), text.size(), false);
		obs_log(LOG_INFO, "wrote the default config");
	}

	std::string text = read_file(path);
	ConfigRead read = parse_config(text);

	if (!read.problem.empty()) {
		obs_log(LOG_WARNING, "%s", read.problem.c_str());
	}

	current = read.config;
}

Config Store::config()
{
	std::lock_guard<std::mutex> lock(mutex);

	return current;
}

void Store::save_mic(const MicTarget &target)
{
	std::lock_guard<std::mutex> lock(mutex);

	current.mic = target;
	write();
}

void Store::save_token(const std::string &sealed)
{
	std::lock_guard<std::mutex> lock(mutex);

	current.token = sealed;
	write();
}

void Store::forget_pairing()
{
	std::lock_guard<std::mutex> lock(mutex);

	overlay::forget_pairing(current);
	write();
}

void Store::save_room_flags(const RoomFlags &flags)
{
	std::lock_guard<std::mutex> lock(mutex);

	current.room_flags = flags;
	write();
}

void Store::save_room_links(const RoomLinks &links)
{
	std::lock_guard<std::mutex> lock(mutex);

	current.room_links = links;
	write();
}

void Store::save_targets(const std::vector<local::StoredTarget> &targets)
{
	std::lock_guard<std::mutex> lock(mutex);

	current.targets = targets;
	write();
}

void Store::save_docks(const std::function<void(Config &config)> &change)
{
	std::lock_guard<std::mutex> lock(mutex);

	change(current);
	write();
}

void Store::write()
{
	std::string text = config_text(read_file(path), current);

	if (!os_quick_write_utf8_file_safe(path.c_str(), text.c_str(), text.size(), false, "tmp", nullptr)) {
		obs_log(LOG_WARNING, "could not save the config");
	}
}

} // namespace overlay
