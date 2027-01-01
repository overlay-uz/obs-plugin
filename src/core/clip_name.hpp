/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <filesystem>
#include <string>

namespace overlay::clip {

const size_t NAME_LIMIT = 80; // знаков имени без даты

/*
 * clean_name — имя клипа словами сервера → то, что можно положить в имя файла.
 *
 * Заметки:
 * - Список разрешённого, а не запрещённого: латиница с расширениями, кириллица, цифры, пробел и
 *   `ʼ ʻ · - _ ( ) , . ' + !`; прочее — пробел. Разделителя пути, двоеточия и знаков направления в нём нет.
 * - Режется между знаками UTF-8, а не байтами.
 */
std::string clean_name(const std::string &text);

/* local_stamp — местные дата и время: `2026-12-23 21-40`. */
std::string local_stamp(long long wall_ms);

/* file_stem — имя файла без расширения: дата впереди, поэтому зарезервированным именем Windows оно не бывает. */
std::string file_stem(long long wall_ms, const std::string &name);

/* free_path — свободный путь клипа в папке: занятое имя получает ` (2)`, ` (3)`… */
std::filesystem::path free_path(const std::filesystem::path &folder, const std::string &stem);

} // namespace overlay::clip
