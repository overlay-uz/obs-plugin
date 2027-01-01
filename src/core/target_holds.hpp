/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include "local_targets.hpp"
#include "room_flags.hpp"
#include "room_links.hpp"

namespace overlay {

/*
 * Заслоны старта цели мультистрима: одно правило и для старта с эфиром, и для строки окна и провода.
 *
 * Заметки:
 * - Заслон решается до ключа и до выхода OBS: цель вне тарифа не открывает печать и не звонит площадке.
 */

/* HoldFacts — от чего зависит старт цели: сервис основного эфира, привязки площадок и флаги комнаты. */
struct HoldFacts {
	local::MainKind main = local::MainKind::Custom;
	RoomLinks links;
	RoomFlags flags;
};

/* put_holds — заслоны цели в её жизнь: площадка основного эфира, нет привязки, вне тарифа. */
void put_holds(const local::StoredTarget &target, const HoldFacts &facts, local::Live &live);

/* StartWay — как цель стартует: с эфиром или заново посреди эфира, на общей картинке после своей. */
enum class StartWay { OnAir, Restart };

/* Hold — что держит цель перед стартом: ничего, основной эфир, нет привязки или тариф. */
enum class Hold { None, MainStream, Unlinked, Tier };

/*
 * start_hold — держит ли что цель перед стартом; `Hold::None` — пора открыть ключ и сделать выход.
 *
 * Заметки:
 * - Заново (`StartWay::Restart`) стартует цель, что шла в этом эфире: тариф её не держит, она доживает
 *   эфир; основной эфир и привязка держат как всегда.
 */
Hold start_hold(const local::StoredTarget &target, const HoldFacts &facts, StartWay way);

/* hold_word — почему цель не стартует, для лога; у `Hold::None` и `Hold::MainStream` пусто. */
const char *hold_word(Hold hold);

/* SaveAnswer — ответ окну на правку цели: ключ слова отказа (цель не записана) или заметки (записана). */
struct SaveAnswer {
	std::string refusal;
	std::string note;
};

/*
 * save_answer — что окно скажет о форме до печати ключа: отказ без привязки, заметка «в Pro» вне тарифа.
 *
 * Заметки:
 * - Без привязки включённая цель не записывается: её привязка — шаг стримера в панели. Вне тарифа она
 *   записывается и ждёт Pro.
 */
SaveAnswer save_answer(const local::TargetForm &form, const HoldFacts &facts);

} // namespace overlay
