/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <string>

namespace overlay {

/*
 * AppOrigin — чей адрес считать нашим: хост сервера из настроек и требуется ли https.
 *
 * Заметки:
 * - Сервер на `wss://` — наша страница только `https://`; `ws://` (разработка) разрешает и
 *   `http://`.
 */
struct AppOrigin {
	std::string host;
	bool secure = true;
};

/* app_origin — адрес сервера из настроек → хост и схема наших страниц. */
AppOrigin app_origin(const std::string &server);

/*
 * url_host — хост адреса страницы в нижнем регистре, без порта; не адрес страницы — пусто.
 *
 * Заметки:
 * - Адрес с логином (`@`) или обратной чертой — пусто: браузер прочёл бы его хост иначе, чем мы
 *   (`https://app.overlay.uz@evil.example/`, `https://evil.example\@app.overlay.uz/`).
 */
std::string url_host(const std::string &url);

/* is_ours — адрес ведёт на наши страницы: схема и хост сходятся с `origin`. */
bool is_ours(const std::string &url, const AppOrigin &origin);

/* base64_encode — байты → base64 со стандартным алфавитом. */
std::string base64_encode(const std::string &bytes);

/* base64_decode — base64 → байты; `ok` ложно — знак не из алфавита или длина не та. */
std::string base64_decode(const std::string &text, bool &ok);

} // namespace overlay
