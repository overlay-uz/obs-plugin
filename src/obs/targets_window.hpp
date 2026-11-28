/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <functional>
#include <string>
#include <vector>

#include "../core/local_targets.hpp"

namespace overlay {

/* DualLine — двойной формат для окна: включён ли, можно ли (сервис Twitch и холст есть), идёт ли эфир. */
struct DualLine {
	bool on = false;
	bool available = false;
	bool on_air = false;
	bool own_enabled = false; // улучшенное вещание включил плагин: «выкл» доступно и без холста
	bool shown = false;       // флаг комнаты `vertical` открыт или есть что выключить
};

/* TargetsActions — что окно просит у плагина; всё — из потока интерфейса. */
struct TargetsActions {
	std::function<std::vector<local::StoredTarget>()> list;
	std::function<std::string(const std::string &id, const local::TargetForm &form)>
		save; // ключ слова отказа или пусто
	std::function<void(const std::string &id)> remove;
	std::function<DualLine()> dual;
	std::function<std::string(bool on)> set_dual; // ключ слова отказа или пусто
};

/*
 * open_targets_window — окно «overlay.uz · Площадки»: цели мультистрима, их ключи и двойной формат
 * Twitch; одно окно разом, второе нажатие поднимает первое.
 *
 * Заметки:
 * - Слова — плагина, `ru` или `en` по языку OBS; ключ вводится полем пароля и показывается только как
 *   `••••` и последние 4 знака.
 * - Ни ключа, ни адреса окно серверу не отдаёт: цели живут только в настройках плагина на этом ПК.
 */
void open_targets_window(TargetsActions actions);

} // namespace overlay
