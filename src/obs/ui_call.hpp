/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <chrono>
#include <functional>

#include "../core/dispatch.hpp"

namespace overlay {

/*
 * ui_call — выполнить работу в потоке интерфейса OBS и дождаться её ответа из потока запросов.
 *
 * Заметки:
 * - Холсты фронтенда и профиль OBS живут в потоке интерфейса: список холстов — вектор окна OBS без замка.
 * - Ожидание ограничено: занятый интерфейс или выход из OBS дают отказ 702, а не повисший поток запросов,
 *   и работа после отказа уже не начнётся (`CallTicket`); начатую ждущий дожидается до конца.
 */
Answer ui_call(std::function<Answer()> work, std::chrono::milliseconds wait);

/* ui_close — OBS выходит: ждущие отказываются сразу (702), новых вызовов нет; не начатая работа не начнётся. */
void ui_close();

} // namespace overlay
