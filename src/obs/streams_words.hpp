/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <string>
#include <vector>

#include "../core/dock_own.hpp"
#include "../core/local_targets.hpp"

namespace overlay {

/* main_name — площадка основного эфира словами: «Twitch», «YouTube» или «основной эфир». */
std::string main_name(local::MainKind main);

/* unlinked_line — строка беды: идёт цель на площадку, что не привязана в панели. */
dock::OwnLine unlinked_line(stream::Platform platform);

/*
 * section_lines — строки секции «Мультистрим и вертикаль» словами плагина (`ru` или `en` по языку OBS):
 * «YouTube 9:16 · 5.9 Мбит/с», «Twitch (основной) · 6.0 Мбит/с · потеряно 0.3%», беда — с кодом словами.
 */
std::vector<dock::OwnLine> section_lines(const std::vector<local::SectionRow> &rows, int dropped_tenths);

} // namespace overlay
