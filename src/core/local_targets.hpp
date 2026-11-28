/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "multistream_plan.hpp"
#include "stream_target.hpp"

namespace overlay::local {

/*
 * Площадки мультистрима в OBS: цели, которые стример вводит в окне плагина «overlay.uz · Площадки».
 *
 * Заметки:
 * - Цели и ключи живут только в настройках плагина на этом ПК, ключ — под DPAPI (решение владельца
 *   «Ключи площадок — в OBS»). Серверу уходит только состояние: id, площадка, хост, холст и слово.
 * - Строки события собираются из целей без открытого ключа и без адреса; `clean_state` на пути к серверу
 *   — вторая преграда: только свои поля, id `t1`…, подпись «YouTube» или хост с точкой.
 */

const size_t NAME_LIMIT = 64; // подпись цели в окне

/* StoredTarget — цель в `config.json`: ключ запечатан, подсказка — его последние 4 знака. */
struct StoredTarget {
	std::string id;
	stream::Platform platform = stream::Platform::YouTube;
	std::string name;
	std::string url; // только у своей площадки
	stream::Canvas canvas = stream::Canvas::Main;
	bool enabled = true;
	std::string sealed_key;
	std::string hint;
};

/* TargetForm — что стример ввёл в окне; пустой ключ при правке — прежний. */
struct TargetForm {
	stream::Platform platform = stream::Platform::YouTube;
	std::string name;
	std::string url;
	std::string key;
	stream::Canvas canvas = stream::Canvas::Main;
	bool enabled = true;
};

/*
 * check_form — ключ слова отказа окна (`Targets.Bad*`) или пусто; `before` — правимая цель, у новой пусто.
 *
 * Заметки:
 * - Пустой ключ оставляет прежний, только пока площадка и адрес те же: ключ не уедет на другой хост молча.
 */
std::string check_form(const TargetForm &form, const StoredTarget *before);

/* hint_of — подсказка ключа: последние 4 знака; у ключа короче 12 знаков подсказки нет, он почти весь в ней. */
std::string hint_of(const std::string &key);

/* new_id — свободный id новой цели: `t1`, `t2`… */
std::string new_id(const std::vector<StoredTarget> &targets);

/* read_targets — цели из файла: кривые пропущены, не больше 8. */
std::vector<StoredTarget> read_targets(const nlohmann::json &file);

/* targets_json — цели для файла. */
nlohmann::json targets_json(const std::vector<StoredTarget> &targets);

/* target_of — цель к старту: адрес YouTube — свой, ключ — открытый из печати. */
stream::Target target_of(const StoredTarget &stored, const std::string &key);

/*
 * youtube_vertical_alone — включена вертикаль YouTube без включённой горизонтальной YouTube.
 *
 * Заметки:
 * - YouTube показывает вертикаль только вместе с горизонтальной трансляцией: окно подсказывает добавить
 *   ключ «default» той же трансляции.
 */
bool youtube_vertical_alone(const std::vector<StoredTarget> &targets);

/* on_air_ids — что стартует со стартом основного эфира, без слова сервера: включённые цели. */
std::vector<std::string> on_air_ids(const std::vector<StoredTarget> &targets);

/* Change — что сделать с выходом цели после правки в окне. */
struct Change {
	bool stop = false;
	bool start = false;
};

/*
 * change_of — правка цели в эфире перезапускает только её: стоп, если она шла и стала другой, выключена
 * или удалена; старт, если она включена и новая или другая. Вне эфира — ничего.
 *
 * Заметки:
 * - Подпись не трогает выход: она только в окне.
 */
Change change_of(const StoredTarget *before, const StoredTarget *after, bool on_air);

/* Live — что OBS знает о цели: идёт ли её выход, его состояние и код `OBS_OUTPUT_*` последнего стопа. */
struct Live {
	bool running = false;
	multistream::State state = multistream::State::Stopped;
	int code = 0;
	int kbps = -1;
};

/*
 * wire_state — слово цели на проводе: `off` (выключена), `waiting` (ждёт эфира), `starting`, `live`,
 * `reconnecting`, `failed`.
 */
const char *wire_state(const StoredTarget &target, const Live &live);

/* code_word — `OBS_OUTPUT_CONNECT_FAILED` и подобные; успех или неизвестный — пусто. */
const char *code_word(int code);

/* Row — цель и её жизнь в OBS для `OverlayMultistreamState`. */
struct Row {
	StoredTarget target;
	Live live;
};

/* StateInput — всё, из чего собирается событие. */
struct StateInput {
	std::vector<Row> rows;
	bool dual_format = false;
};

/* state_data — данные `OverlayMultistreamState` версии 2: цели, двойной формат, пара YouTube. */
std::string state_data(const StateInput &input);

/* clean_state — данные события только из своих полей нужного вида; кривые — пусто, событие не уходит. */
std::string clean_state(const std::string &data);

} // namespace overlay::local
