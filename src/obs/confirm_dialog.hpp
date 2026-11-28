/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <functional>
#include <string>

namespace overlay {

/* ConfirmView — что окно показывает: всё из разбора плагина, ни слова от сервера. */
struct ConfirmView {
	std::string name; // «YouTube» или хост своей площадки
	std::string host;
	std::string hint;      // последние 4 знака ключа
	bool vertical = false; // цель несёт вертикальный холст, а не основной эфир
};

/*
 * ask_confirm — окно «Разрешить трансляцию?» поверх OBS: `done(true)` — «Разрешить», `done(false)` —
 * «Не разрешать», Esc или закрытие.
 *
 * Заметки:
 * - Только из потока интерфейса. Окно не ждёт само себя: OBS продолжает работать, пока оно открыто;
 *   одно окно разом стережёт вызывающий (604).
 * - Слова — плагина, `ru` или `en` по языку OBS: подпись цели из панели сервер в окно не положит.
 */
void ask_confirm(const ConfirmView &view, std::function<void(bool allowed)> done);

} // namespace overlay
