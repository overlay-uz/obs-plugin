/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <chrono>
#include <cstdint>

namespace overlay {

/*
 * Ожидание сокета связи: `poll()` в Linux и `WSAPoll()` в Windows.
 *
 * Заметки:
 * - Не `select()`: в Linux `FD_SET` с номером 1024 и выше пишет мимо `fd_set`, а OBS с
 *   десятками источников легко держит столько открытых файлов.
 *
 * Подробно: книга overlay.uz о плагине «Плагин»
 */

#ifdef _WIN32
using SocketHandle = std::uintptr_t; // `SOCKET` Windows
#else
using SocketHandle = int;
#endif

/* Wanted — чего ждать от сокета. */
enum class Wanted { Read, Write };

/* wait_ready — ждать, пока сокет готов к чтению или записи, не дольше `limit`; истина — готов. */
bool wait_ready(SocketHandle socket, Wanted wanted, std::chrono::milliseconds limit);

} // namespace overlay
