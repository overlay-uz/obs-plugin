/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <cstddef>
#include <string>

namespace overlay::road {

/*
 * Приветствие TLS, с которого обязан начаться разговор по дороге: `ClientHello`, что открыто называет хост её места.
 *
 * Заметки:
 * - За одним адресом у Cloudflare стоят тысячи сайтов, и сайт выбирает имя внутри приветствия: место дороги — это её
 *   хост и это имя вместе.
 * - Дальше приветствия плагин не смотрит: там уже шифр, и что в нём, он не знает.
 */

const size_t HELLO_BYTES = 16 * 1024; // приветствие приходит целиком не позже стольких байт

/* HelloVerdict — годится ли начало разговора: ещё не всё, то самое или чужое. */
enum class HelloVerdict { More, Right, Wrong };

/*
 * judge_hello — первые байты дороги к хосту `host`.
 *
 * Заметки:
 * - Годится одно: запись рукопожатия с `ClientHello`, где `server_name` стоит один раз, в нём одно имя вида
 *   `host_name`, и оно равно `host` (регистр не в счёт). Зашифрованное приветствие (`encrypted_client_hello`) — чужое:
 *   открытое имя в нём ничего не доказывает.
 * - Приветствие бывает в нескольких записях и приходит кусками любой длины; за край того, что пришло, разбор не
 *   читает.
 */
HelloVerdict judge_hello(const std::string &bytes, const std::string &host);

} // namespace overlay::road
