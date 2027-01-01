/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <functional>
#include <string>
#include <vector>

#include "../core/local_targets.hpp"
#include "../core/room_links.hpp"
#include "../core/target_holds.hpp"

namespace overlay {

/* DualLine — двойной формат для окна: включён ли, можно ли (сервис Twitch и холст есть), идёт ли эфир. */
struct DualLine {
	bool on = false;
	bool available = false;
	bool on_air = false;
	bool own_enabled = false; // улучшенное вещание включил плагин: «выкл» доступно и без холста
	bool service_ok = false;  // сервис основного эфира — Twitch с улучшенным вещанием
	bool asked = false;       // двойной формат заказан, холст ещё ставится
	bool restart = false;     // включён, но заработает только после перезапуска OBS
	bool shown = false;       // флаг комнаты `vertical` открыт или есть что выключить
};

/* PictureLine — своя картинка YouTube для окна: видна ли (флаг `youtube-canvas`) и кодирует ли видеокарта. */
struct PictureLine {
	bool shown = false;
	bool hardware = true;
};

/* TargetsActions — что окно просит у плагина; всё — из потока интерфейса. */
struct TargetsActions {
	std::function<std::vector<local::StoredTarget>()> list;
	std::function<std::vector<local::Row>()> rows; // цели с жизнью их выходов
	std::function<bool()> on_air;                  // идёт эфир: окно только смотрит
	std::function<SaveAnswer(const std::string &id, const local::TargetForm &form)>
		save; // отказ (не записана) или заметка (записана)
	std::function<void(const std::string &id)> remove;
	std::function<DualLine()> dual;
	std::function<std::string(bool on)> set_dual;                    // ключ слова отказа или пусто
	std::function<local::MainKind()> main;                           // сервис основного эфира сейчас
	std::function<std::vector<stream::ServerItem>()> twitch_servers; // серверы Twitch из OBS
	std::function<RoomLinks()> links;                                // площадки, привязанные в панели
	std::function<void()> connect;                                   // «Подключить в панели»: страница в браузере
	std::function<PictureLine()> picture;                            // своя картинка YouTube для окна правки
};

/*
 * open_targets_window — окно «overlay.uz · Мультистрим и вертикаль»: цели мультистрима, их ключи и двойной формат
 * Twitch; одно окно разом, второе нажатие поднимает первое.
 *
 * Заметки:
 * - Слова — плагина, `ru` или `en` по языку OBS; ключ вводится полем пароля и показывается только как
 *   `••••` и последние 4 знака.
 * - Ни ключа, ни адреса окно серверу не отдаёт: цели живут только в настройках плагина на этом ПК.
 */
void open_targets_window(TargetsActions actions);

/* refresh_targets_window — открытое окно заново: эфир начался, кончился или сменились числа. */
void refresh_targets_window();

} // namespace overlay
