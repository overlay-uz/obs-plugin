/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <string>

#include "../core/look_download.hpp"

namespace overlay::look {

/*
 * Файлы стингеров в кэше плагина (`plugin_config/overlay-uz/looks/<sha256>.webm`) и их загрузка с нашего хоста для
 * `StingerDownloads`.
 *
 * Заметки:
 * - Хэш и размер проверяются перед каждым использованием, и у файла из кэша тоже: битый или подменённый файл
 *   скачивается заново, а OBS не открывает непроверенное.
 * - Загрузка без переадресаций; её прогресс читает флаг обрыва не реже раза в секунду, и выход OBS её не ждёт.
 * - Файл пишется под временным именем и встаёт на место только проверенным.
 */
DownloadOptions download_options();

/* prune_cache — после постановки стингера убрать из кэша лишнее (`files_to_prune`); из потока запросов. */
void prune_cache(const CacheNow &now);

} // namespace overlay::look
