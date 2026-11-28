/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <string>

#include "../core/dispatch.hpp"

namespace overlay {

/*
 * camera_shot — `OverlayCameraShot`: 144 байта яркости источника, снятые на месте.
 *
 * Заметки:
 * - Заменяет `GetSourceScreenshot`: сервер не получит кадр ни одного источника, а поток в сеть —
 *   около 0,8 КБ/с вместо 48.
 * - Рисует через графику OBS (`obs_enter_graphics`), поэтому живёт только в потоке запросов.
 * - Снимает только показанное устройство захвата видео (`shot_verdict`) и скрытое не будит.
 */
Answer camera_shot(const std::string &source_uuid);

} // namespace overlay
