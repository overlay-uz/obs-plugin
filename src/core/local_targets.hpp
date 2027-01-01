/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "multistream_plan.hpp"
#include "stream_target.hpp"
#include "youtube_canvas.hpp"

namespace overlay::local {

/*
 * Площадки мультистрима в OBS: цели, которые стример вводит в окне плагина «overlay.uz · Мультистрим и вертикаль».
 *
 * Заметки:
 * - Цели и ключи живут только в настройках плагина на этом ПК, ключ — под DPAPI (решение владельца
 *   «Ключи площадок — в OBS»). Серверу уходит только состояние: id, площадка, хост, холст и слово.
 * - Строки события собираются из целей без открытого ключа и без адреса; `clean_state` на пути к серверу
 *   — вторая преграда: только свои поля, id `t1`…, подпись «YouTube» или хост с точкой.
 */

const size_t NAME_LIMIT = 64; // подпись цели в окне

/* MainKind — сервис основного эфира OBS: Twitch, YouTube (любой вид OBS) или иной. */
enum class MainKind { Twitch, YouTube, Custom };

/* main_word — `twitch`, `youtube` или `custom`, как на проводе. */
const char *main_word(MainKind main);

/* ServiceFacts — что OBS знает о сервисе основного эфира. */
struct ServiceFacts {
	std::string id;     // `rtmp_common`, `rtmp_custom`, `whip_custom`…
	std::string name;   // имя сервиса из списка OBS: «Twitch», «YouTube - RTMPS»…
	std::string server; // адрес сервера у своего
};

/* main_kind_of — вид основного эфира: по имени сервиса из списка OBS, у своего — по хосту адреса. */
MainKind main_kind_of(const ServiceFacts &service);

/* offered_platforms — площадки окна: всё, кроме площадки основного эфира. */
std::vector<stream::Platform> offered_platforms(MainKind main);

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
	bool own_picture = false; // своя картинка YouTube: только у YouTube 16:9
};

/* TargetForm — что стример ввёл в окне; пустой ключ при правке — прежний. */
struct TargetForm {
	stream::Platform platform = stream::Platform::YouTube;
	std::string name;
	std::string url;
	std::string key;
	stream::Canvas canvas = stream::Canvas::Main;
	bool enabled = true;
	bool own_picture = false;
};

/* fits_picture — может ли цель взять свою картинку: только YouTube 16:9. */
bool fits_picture(stream::Platform platform, stream::Canvas canvas);

/* wants_picture — заказана ли своя картинка у цели, и годится ли цель под неё. */
bool wants_picture(const StoredTarget &target);

/*
 * own_picture_wanted — нужен ли холст «Overlay · YouTube»: включена цель со своей картинкой.
 *
 * Заметки:
 * - Холст и его вторая страница оверлея живут, только пока он нужен: стример без своей картинки за них
 *   не платит.
 */
bool own_picture_wanted(const std::vector<StoredTarget> &targets);

/*
 * is_main_target — цель на той же площадке и холсте, что основной эфир: она не стартует, окно пишет «это ваш
 * основной эфир».
 *
 * Заметки:
 * - Вертикаль YouTube при основном YouTube стартует: YouTube ждёт её вторым ключом той же трансляции.
 * - Площадка цели — `stream::counted_platform`: своя RTMP на приём Twitch при основном Twitch — тоже основной эфир.
 */
bool is_main_target(const StoredTarget &target, MainKind main);

/*
 * check_form — ключ слова отказа окна (`Targets.Bad*`) или пусто; `before` — правимая цель, у новой пусто.
 *
 * Заметки:
 * - Пустой ключ оставляет прежний, только пока площадка и адрес те же: ключ не уедет на другой хост молча.
 */
std::string check_form(const TargetForm &form, const StoredTarget *before);

/*
 * stored_url — адрес цели к записи из проверенной формы: свой у Twitch и своего RTMP, у YouTube пусто.
 *
 * Заметки:
 * - Сервер Twitch хранится как выбран (`auto` или адрес приёма): без него цель не стартует и не включается.
 */
std::string stored_url(const TargetForm &form);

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

/*
 * canvas_wanted — нужен ли холст вертикали: включена цель 9:16 или двойной формат, чей холст — наш.
 *
 * Заметки:
 * - Холст и его видео поднимаются только тогда: стример без 9:16 не платит за второй рендер.
 */
bool canvas_wanted(const std::vector<StoredTarget> &targets, bool dual_format);

/* on_air_ids — что стартует со стартом основного эфира, без слова сервера: включённые цели. */
std::vector<std::string> on_air_ids(const std::vector<StoredTarget> &targets);

/*
 * edits_allowed — можно ли менять цели в окне: только вне эфира.
 *
 * Заметки:
 * - Новый ключ или сервер в эфире роняет площадку (у YouTube новый ключ — бывает и другая трансляция), а новая
 *   9:16 подняла бы холст и его браузеры посреди эфира, рывком для основного потока.
 */
bool edits_allowed(bool on_air);

/* Live — что OBS знает о цели: идёт ли её выход, его состояние и код `OBS_OUTPUT_*` последнего стопа. */
struct Live {
	bool running = false;
	multistream::State state = multistream::State::Stopped;
	int code = 0;
	int kbps = -1;
	bool main_stream = false;                          // цель на площадке и холсте основного эфира: она не стартует
	bool unlinked = false;                             // площадка цели не привязана в панели: цель не стартует
	bool locked = false;                               // площадка вне тарифа комнаты: цель не стартует
	youtube::Picture picture = youtube::Picture::None; // своя картинка: идёт, уступила или не заказана
	youtube::Refusal refusal = youtube::Refusal::None; // почему уступила
};

/*
 * held — не стартует ли цель с эфиром: она на площадке основного эфира, её площадка не привязана или вне
 * тарифа.
 *
 * Заметки:
 * - Заслон смотрится только на старте: идущая цель доживает эфир, когда площадку отвязали или тариф сузился.
 */
bool held(const Live &live);

/* waits_for_pro — пишет ли строка окна «в Pro»: цель вне тарифа и не идёт; идущая доживает эфир. */
bool waits_for_pro(const Live &live);

/*
 * wire_state — слово цели на проводе: `off` (выключена), `waiting` (ждёт эфира), `starting`, `live`,
 * `reconnecting`, `failed`.
 */
const char *wire_state(const StoredTarget &target, const Live &live);

/*
 * wire_hold — что не даёт включённой цели стартовать: `main` (это сам основной эфир), `unlinked` (площадка не
 * привязана), `tier` (вне тарифа); ничто не держит — пусто.
 *
 * Заметки:
 * - Идёт только со словом `off`: цель, что уже идёт, заслон не трогает, и причина рядом с `live` солгала бы.
 */
const char *wire_hold(const StoredTarget &target, const Live &live);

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
	bool air = false; // основной эфир идёт: от `STREAMING_STARTED` до `STOPPING`
	bool dual_format = false;
	MainKind main = MainKind::Custom;
	bool vertical_wanted = false;        // нужен холст: цель 9:16 или двойной формат, включённый или заказанный
	youtube::CanvasFacts youtube_canvas; // холст своей картинки YouTube
};

/*
 * state_data — данные `OverlayMultistreamState` версии 2: цели, двойной формат, пара YouTube, вид основного
 * эфира и `verticalWanted`.
 *
 * Заметки:
 * - `verticalWanted` без холста — знак серверу поставить вертикаль самому (`OverlayVerticalSetup`).
 * - `youtubeCanvas` и `picture` цели — своя картинка YouTube: их наличие говорит серверу, что плагин её
 *   умеет.
 * - `ingest` своей цели — `youtube` или `twitch`, если её адрес — их приём (`stream::counted_platform`):
 *   сервер судит привязку и тариф тем же словом, что и плагин.
 */
std::string state_data(const StateInput &input);

/* clean_state — данные события только из своих полей нужного вида; кривые — пусто, событие не уходит. */
std::string clean_state(const std::string &data);

/* SectionRow — строка секции «Мультистрим и вертикаль»: что идёт, куда и как. */
struct SectionRow {
	std::string name;      // «YouTube», «Twitch» или хост
	bool vertical = false; // 9:16
	bool main = false;     // основной эфир OBS
	bool dual = false;     // вертикаль Twitch двойным форматом
	std::string state;     // `live`, `reconnecting`, `failed`
	int kbps = -1;
	const char *code = "";
	bool trouble = false;
};

/* MainLine — основной эфир для секции: имя площадки, идёт ли, кбит/с. */
struct MainLine {
	std::string name;
	bool live = false;
	int kbps = -1;
};

/*
 * section_rows — строки секции в эфире: основной первым, затем выходы, что шлют, переподключаются или упали,
 * и вертикаль Twitch двойным форматом; вне эфира — пусто.
 *
 * Заметки:
 * - Строки — из состояния выходов самого плагина: сервер не может спрятать, куда уходит видео.
 */
std::vector<SectionRow> section_rows(const MainLine &main, const std::vector<Row> &rows, bool dual_format);

/* mbps_text — «5.9»: кбит/с в Мбит/с с одной цифрой после точки. */
std::string mbps_text(int kbps);

} // namespace overlay::local
