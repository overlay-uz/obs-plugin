/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <string>

namespace overlay {

/*
 * Белый список: какие запросы obs-websocket сервер может попросить у плагина.
 *
 * Заметки:
 * - `GetStreamServiceSettings` выдал бы ключ трансляции, поэтому его здесь нет и не будет. Нет и
 *   `GetSourceScreenshot`: сервер мог бы вынести снимок экрана; камеру заменяет `OverlayCameraShot`.
 * - Два изменяющих запроса и `GetInputSettings` идут ещё и через лимиты (`limits.hpp`).
 * - Стережёт только запросы с сервера: свой `CallVendorRequest` плагина для уровня идёт мимо.
 *
 * Подробно: книга overlay.uz о плагине «Плагин»
 */
bool is_allowed(const std::string &request_type);

} // namespace overlay
