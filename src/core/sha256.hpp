/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <string>

namespace overlay {

/*
 * sha256_hex — SHA-256 байтов (FIPS 180-4) шестнадцатеричной строкой в нижнем регистре.
 *
 * Заметки:
 * - Свой код, а не зависимость: libobs хэшей не отдаёт, а файл стингера проверяется до того, как OBS его откроет.
 */
std::string sha256_hex(const std::string &bytes);

} // namespace overlay
