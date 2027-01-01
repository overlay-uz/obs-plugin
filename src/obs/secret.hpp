/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <string>

namespace overlay {

/*
 * Токен устройства на диске: запечатан DPAPI Windows (`CryptProtectData`, текущий пользователь).
 *
 * Заметки:
 * - Копия `config.json` на другой машине или под другим пользователем токена не даёт.
 * - Вне Windows печати нет: `seal` отвечает пусто, и токен живёт только до закрытия OBS. `unseal` берёт там
 *   base64 без печати: так проверка в настоящем OBS (`ci/obs-smoke`) отдаёт плагину токен подделки сервера.
 */

/* seal — текст → печать (base64); не вышло — пусто. */
std::string seal(const std::string &plain);

/* wipe — стереть открытый текст в памяти: `SecureZeroMemory` в Windows, иначе запись, которую не выкинет компилятор. */
void wipe(std::string &text);

/* unseal — печать (base64) → текст; не вышло — пусто. */
std::string unseal(const std::string &sealed);

} // namespace overlay
