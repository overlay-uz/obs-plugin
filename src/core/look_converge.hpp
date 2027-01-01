/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "look_parts.hpp"

namespace overlay::look {

/*
 * Схождение частей оформления: решения `look_parts` над дверью в OBS. Дверь в плагине — libobs и интерфейс OBS
 * (`src/obs/look_parts.cpp`), в тестах — подделка со списком переходов и фильтрами.
 *
 * Заметки:
 * - Шаги идут только через дверь: тест видит каждый тронутый объект, и чужой не тронут ни одним шагом.
 * - Дверь ничего не решает сама: какой стингер наш и какой переход вернуть, решает этот модуль.
 */

/* TransitionEntry — переход из списка OBS. */
struct TransitionEntry {
	std::string uuid;
	std::string name;
	std::string kind;
};

/* TransitionDoor — что схождение спрашивает и делает с переходами OBS. */
struct TransitionDoor {
	std::function<std::vector<TransitionEntry>()> list; // список переходов интерфейса OBS
	std::function<std::string()> current;               // uuid текущего перехода интерфейса
	std::function<bool()> running;                      // переход в канале 0 идёт
	std::function<StingerSettings(const std::string &uuid)> read;
	std::function<void(const std::string &uuid, const StingerSettings &settings)> write;
	std::function<void(const std::string &uuid)> make_current;
};

/* TransitionResult — итог: слово ответа, запись для `lookOwn` и правился ли стингер (копии YouTube — снять заново). */
struct TransitionResult {
	TransitionWord word = TransitionWord::Cleared;
	std::optional<OwnTransition> own;
	bool edited = false;
};

/*
 * find_stinger — наш стингер в списке: имя из `TRANSITION_NAMES` и вид стингера; другого вида — не наш.
 *
 * Заметки:
 * - Усыновлённый (`adopted`, uuid из `lookOwn`) остаётся нашим, пока он в списке с нашим именем: стингер второго имени,
 *   добавленный позже, не трогается ни при постановке, ни при снятии.
 * - Усыновлённого нет — первое имя списка сильнее: есть оба — наш «Overlay · Переход», «Overlay · Transition» остаётся
 *   стримеру.
 */
std::optional<TransitionEntry> find_stinger(const std::vector<TransitionEntry> &list, const std::string &adopted);

/*
 * pick_previous — переход, что был текущим до нашего: по uuid, иначе по имени, а его нет — «Затухание», иначе «Срез»
 * (по виду); сам стингер — никогда.
 *
 * Заметки:
 * - Имя — запасной путь: коллекция, загруженная заново, могла дать переходам новые uuid.
 */
std::optional<TransitionEntry> pick_previous(const std::vector<TransitionEntry> &list, const OwnTransition &own);

/* converge_transition — к стингеру с этими настройками (`wanted`) или к снятию своего (`wanted` пусто). */
TransitionResult converge_transition(const std::optional<StingerSettings> &wanted,
				     const std::optional<OwnTransition> &own, const TransitionDoor &door);

/* FilterHere — что стоит на источнике под нашим именем фильтра; `NoSource` — источника нет в этой коллекции. */
enum class FilterHere { None, Ours, Foreign, NoSource };

/* CameraDoor — что схождение спрашивает и делает с фильтрами OBS. */
struct CameraDoor {
	std::function<bool(const std::string &source_uuid)> camera; // источник есть, и он камера
	std::function<FilterHere(const std::string &source_uuid)> filter;
	std::function<bool(const Camera &camera)> put; // наш фильтр: поставить или обновить; ложь — эффект не собрался
	std::function<void(const std::string &source_uuid)> remove; // только наш: имя и вид
};

/* CameraResult — итог: слово ответа и источник нашего фильтра для `lookOwn` (пусто — нигде). */
struct CameraResult {
	CameraWord word = CameraWord::Cleared;
	std::string own;
};

/*
 * converge_camera — к фильтру просьбы (`wanted`) или к снятию своего.
 *
 * Заметки:
 * - Запись о камере уходит только после снятия фильтра или когда источник есть, а нашего фильтра на нём нет: без
 *   источника (его нет в этой коллекции) она остаётся до его возвращения.
 */
CameraResult converge_camera(const std::optional<Camera> &wanted, const std::string &recorded, const CameraDoor &door);

} // namespace overlay::look
