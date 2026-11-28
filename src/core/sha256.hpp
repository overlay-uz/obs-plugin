/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <string>

namespace overlay {

/*
 * SHA-256 (FIPS 180-4) и HMAC-SHA-256 (RFC 2104) на байтах строки, без сторонних библиотек.
 *
 * Заметки:
 * - Нужны только отпечаткам целей мультистрима (`target_seal`): OBS не даёт плагину своей
 *   криптографии, а тянуть OpenSSL ради одной функции дороже, чем держать её здесь под векторами
 *   NIST и RFC 4231.
 */

/* sha256 — 32 байта хеша. */
std::string sha256(const std::string &bytes);

/* hmac_sha256 — 32 байта кода `message` под ключом `key`. */
std::string hmac_sha256(const std::string &key, const std::string &message);

/* hex — байты → строчные шестнадцатеричные знаки. */
std::string hex(const std::string &bytes);

} // namespace overlay
