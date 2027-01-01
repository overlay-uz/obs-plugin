/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <cstdint>
#include <string>

#include "clip_mp4_plan.hpp"

namespace overlay::clip::mp4 {

/*
 * Заголовки клипа: `moov` целиком и начало `mdat`.
 *
 * Заметки:
 * - `moov` стоит перед данными, а места кадров в нём зависят от его же длины: он собирается дважды, длина от мест не
 *   меняется.
 * - Из исходника копируются описание кодека и хвост tkhd; группы кадров, `sdtp` и `udta` не переносятся: они
 *   рассказывали бы о кадрах, которых в клипе нет.
 */

/* heads_of — всё, что стоит в файле перед данными: `type` (бокс ftyp целиком), `moov`, заголовок `mdat`. */
std::string heads_of(const Plan &plan, const std::string &type);

} // namespace overlay::clip::mp4
