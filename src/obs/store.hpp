/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <functional>
#include <mutex>
#include <string>

#include "../core/config.hpp"

namespace overlay {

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

	/* config — снимок настроек. */
	Config config();

	/* save_mic — вход микрофона. */
	void save_mic(const MicTarget &target);

	/* save_token — печать токена устройства. */
	void save_token(const std::string &sealed);

	/* forget_pairing — устройство отвязано: токена больше нет. */
	void forget_pairing();

	/* save_docks — правка того, что родной док помнит: запомненные доки, `placed`, `cues`. */
	void save_docks(const std::function<void(Config &config)> &change);

private:
	void write();

	std::mutex mutex;
	Config current;
	std::string path;
};

} // namespace overlay
