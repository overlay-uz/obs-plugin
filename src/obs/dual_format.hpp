/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <string>

#include "../core/dispatch.hpp"
#include "../core/vertical.hpp"

namespace overlay {

/*
 * Двойной формат Twitch в профиле OBS: `Stream1/EnableMultitrackVideo` и `Stream1/MultitrackExtraCanvas`.
 *
 * Заметки:
 * - Только из потока интерфейса и только вне эфира: OBS читает оба ключа при старте эфира, а окно
 *   настроек пишет тот же профиль.
 * - Своё (`DualFormatOwn`, `DualFormatCanvas`, `DualFormatWaits`) лежит в самом профиле, в `OverlayUz`: у каждого
 *   профиля OBS своё улучшенное вещание.
 * - Решение — `vertical::dual_plan` и `follow_plan`: здесь только чтение и запись профиля. Ключ сервиса не читается и
 *   никуда не идёт: плагину нужно лишь, есть ли у сервиса `multitrack_video_configuration_url`.
 */

/* dual_facts — профиль и сервис OBS сейчас, и своё `OverlayUz` этого профиля; `on` — от вызывающего. */
vertical::DualFacts dual_facts(const std::string &canvas_uuid);

/* apply_dual — записать план в профиль, только если он что-то меняет; ответ `{dualFormat}` или отказ плана. */
Answer apply_dual(const vertical::DualFacts &facts, const vertical::DualPlan &plan);

} // namespace overlay
