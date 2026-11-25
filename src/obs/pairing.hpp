/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <atomic>
#include <functional>
#include <string>
#include <thread>

#include "../core/overlay.hpp"

namespace overlay {

/* PairingOptions — куда звонить и кому рассказывать; зовутся из потока привязки. */
struct PairingOptions {
	std::string server;
	std::function<std::string()> hello;
	std::function<void(const std::string &code)> code;
	std::function<void()> show_code;
	std::function<void(const std::string &token)> paired;
	std::function<void(PairEnd end)> ended;
};

/*
 * Pairing — сокет привязки: открывается только по нажатию «Привязать».
 *
 * Заметки:
 * - Сервер сразу шлёт код и держит сокет до 10 минут. `PluginHello` идёт и сюда: без него окно
 *   подтверждения в панели не знает версий OBS и плагина.
 * - Токен приходит здесь один раз и больше никогда; в журнал он не идёт.
 * - Сам сокет не перезванивает: новый код — новое нажатие.
 *
 * Подробно: книга overlay.uz о плагине «Плагин»
 */
class Pairing {
public:
	/* start — открыть сокет; идущая привязка сначала отменяется. */
	void start(PairingOptions options);

	/* cancel — закрыть сокет и дождаться потока; можно звать повторно. */
	void cancel();

private:
	void run();

	PairingOptions options;
	std::thread thread;
	std::atomic<bool> running{false};
};

} // namespace overlay
