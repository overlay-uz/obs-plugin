/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <functional>
#include <mutex>
#include <string>
#include <vector>

#include "../core/config_file.hpp"

namespace overlay {

/* module_config_path — путь в папке настроек плагина; пустое имя — сама папка. */
std::string module_config_path(const char *file);

/*
 * module_file_door — дверь к своему файлу в папке настроек плагина; самой папки ещё нет — заводит её.
 *
 * Заметки:
 * - Паузы чтений у всех таких файлов общие: `run.json` и `config.json` читает при загрузке модуля поток окна OBS.
 */
FileDoor module_file_door(const char *file);

/*
 * Store — `config.json` плагина: чтение при запуске и правки из разных потоков.
 *
 * Заметки:
 * - Запись через временный файл: обрыв питания не оставит файл наполовину.
 * - Токен в журнал не идёт.
 */
class Store {
public:
	/* load — прочитать файл; его нет — написать с умолчаниями. */
	void load();

	/* read_again — файл, который при запуске не прочитался, ещё раз; правда — прочитался сейчас. */
	bool read_again();

	/* config — снимок настроек. */
	Config config();

	/* save_mic — вход микрофона. */
	void save_mic(const MicTarget &target);

	/* save_token — печать токена устройства. */
	void save_token(const std::string &sealed);

	/* forget_pairing — устройство отвязано: токена больше нет, флаги комнаты закрыты. */
	void forget_pairing();

	/* save_room_flags — флаги комнаты от сервера. */
	void save_room_flags(const RoomFlags &flags);

	/* save_room_links — привязанные площадки от сервера. */
	void save_room_links(const RoomLinks &links);

	/* save_targets — площадки мультистрима из окна плагина; ключи уже запечатаны. */
	void save_targets(const std::vector<local::StoredTarget> &targets);

	/* save_look_own — своё в OBS от частей оформления. */
	void save_look_own(const look::Own &own);

	/* save_docks — правка того, что помнят доки: запомненные доки, `placed`, `cues`, зоны дока «Вертикаль». */
	void save_docks(const std::function<void(Config &config)> &edit);

private:
	void change(const std::function<void(Config &config)> &edit);
	void tell_read_late(const char *effect);
	void tell_problem();

	std::mutex mutex;
	ConfigFile file;
};

} // namespace overlay
