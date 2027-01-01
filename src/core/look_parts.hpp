/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "dispatch.hpp"
#include "url.hpp"

namespace overlay::look {

/*
 * Части оформления в OBS без OBS (`OverlayLook`): разбор и пределы запроса, запись своего в `config.json` (`lookOwn`)
 * и решения — что сделать со стингером «Overlay · Переход» (или «Overlay · Transition») и фильтром «Overlay · Камера».
 *
 * Заметки:
 * - Сервер шлёт всё желаемое состояние, плагин сходится к нему; `null` — убрать своё.
 * - Свои — только стингер нашего имени, который стример добавил сам (усыновление по имени: свой переход плагин не
 *   создаёт), и фильтр нашего имени и нашего вида; чужое не трогается никогда.
 * - Снятие возвращает переход, что был текущим до нашего, и настройки стингера до нас.
 */

const char *const REQUEST = "OverlayLook";
const char *const TRANSITION_NAMES[] = {"Overlay · Переход", "Overlay · Transition"}; // первое найденное — наше
const char *const STINGER_KIND = "obs_stinger_transition";
const char *const FILTER_NAME = "Overlay · Камера";
const char *const FILTER_KIND = "overlay_look_camera";
const char *const STINGERS_PATH = "/looks/stingers/";
const int LOOK_VERSION = 1;                // контракт частей в hello
const size_t FILE_LIMIT = 8 * 1024 * 1024; // байт в файле стингера
const long long STINGER_LIMIT_MS = 2000;   // длина стингера
const long long CUT_FLOOR_MS = 100;        // точка среза не раньше
const double STRENGTH_LIMIT = 1.0;         // `strength` в [0, 1]
const char *const FLAG_OFF = "the room flag lookObs is off";

/* effect_names — эффекты фильтра камеры по порядку: `grade`, `vhs`, `night`, `scan`; они же уходят в hello. */
const std::vector<std::string> &effect_names();

/* effect_index — место эффекта в `effect_names`; незнакомый — -1. */
int effect_index(const std::string &name);

/* Stinger — стингер вида: файл на нашем хосте, его SHA-256, длина и точка среза. */
struct Stinger {
	std::string url;
	std::string sha256;
	long long ms = 0;
	long long cut_ms = 0;
};

/* Camera — фильтр камеры: источник, эффект и его сила. */
struct Camera {
	std::string source_uuid;
	std::string effect;
	double strength = 0.0;
};

/* Ask — желаемое состояние; пусто — своё убрать. */
struct Ask {
	std::optional<Stinger> transition;
	std::optional<Camera> camera;
};

/* Parsed — разобранный запрос или слова отказа (903). */
struct Parsed {
	Ask ask;
	std::string refusal;
};

/*
 * parse — данные `{transition, camera}` → просьба.
 *
 * Заметки:
 * - Оба поля обязательны: кривой кадр без поля не снимает своё молча.
 * - Адрес — только наш хост и путь `/looks/stingers/<sha256>.webm`, без запроса и якоря, имя файла — тот же хэш.
 */
Parsed parse(const std::string &data, const AppOrigin &origin);

/* file_refusal — годится ли файл стингера: не больше `FILE_LIMIT` и тот же SHA-256; слова отказа или пусто. */
std::string file_refusal(const std::string &bytes, const std::string &sha256);

/* StingerSettings — что плагин пишет в стингер: файл и точка среза (`tp_type` 0 — по времени, `transition_point` в мс). */
struct StingerSettings {
	std::string path;
	long long point_type = 0;
	long long point = 0;

	bool operator==(const StingerSettings &other) const
	{
		return path == other.path && point_type == other.point_type && point == other.point;
	}
};

/* OwnTransition — усыновлённый стингер: он сам, какой переход был текущим до него и что стояло в нём до нас. */
struct OwnTransition {
	std::string uuid; // усыновлённый стингер; пусто — запись старого плагина, наш ищется по имени
	std::string previous_uuid;
	std::string previous_name;
	StingerSettings before; // настройки стингера до нас: их возвращает снятие
};

/* CollectionOwn — своё в одной коллекции сцен: стингер и источник, где стоит наш фильтр (пусто — нигде). */
struct CollectionOwn {
	std::optional<OwnTransition> transition;
	std::string camera_source;
};

/*
 * Own — своё в OBS (`lookOwn`) по коллекциям сцен: переходы и источники у OBS свои в каждой коллекции.
 *
 * Заметки:
 * - Запись коллекции не пропадает оттого, что её объекта нет в загруженной: вернётся коллекция — вернётся и снятие.
 */
struct Own {
	std::map<std::string, CollectionOwn> collections;
};

/* own_in — своё в коллекции; нет записи — ничего. */
CollectionOwn own_in(const Own &own, const std::string &collection);

/* with_own — запись коллекции заменена; пустая уходит из файла. */
Own with_own(const Own &own, const std::string &collection, const CollectionOwn &part);

/* read_own — `lookOwn` из `config.json`; кривое поле — ничего своего. */
Own read_own(const nlohmann::json &given);

/* own_json — `lookOwn` для `config.json`. */
nlohmann::json own_json(const Own &own);

/* TransitionWord — итог перехода в ответе. */
enum class TransitionWord { Set, Manual, Cleared, Busy };

/* CameraWord — итог камеры в ответе. */
enum class CameraWord { Set, Cleared, Missing, Failed };

/* TransitionFacts — что OBS знает сейчас о переходах. */
struct TransitionFacts {
	bool running = false;         // переход в канале 0 идёт
	bool found = false;           // в списке OBS есть стингер одного из `TRANSITION_NAMES`
	bool current_is_ours = false; // текущий переход интерфейса — он
	bool recorded = false;        // в `lookOwn` есть запись о нём
};

/* TransitionSteps — что сделать со стингером: шаги по порядку и слово ответа. */
struct TransitionSteps {
	TransitionWord word = TransitionWord::Cleared;
	bool remember = false;         // записать прежний текущий переход и настройки стингера до нас
	bool refresh_previous = false; // текущий не наш: он — новый прежний, настройки до нас те же
	bool write = false;            // файл и точку среза — в стингер
	bool make_current = false;     // стингер — текущим переходом
	bool restore_settings = false; // стингеру — настройки до нас
	bool restore_previous = false; // текущим — переход до нашего
	bool forget = false;           // убрать запись из `lookOwn`
};

/*
 * plan_transition — шаги к желаемому стингеру (`wanted`) или к снятию.
 *
 * Заметки:
 * - Пока идёт переход, не меняется ничего (`busy`): правка посреди перехода оборвала бы его в эфире.
 * - Стингера нашего имени нет — `manual` (шаг стримера ещё впереди), а запись остаётся: его нет и в другой коллекции.
 * - Текущим при снятии возвращается прежний переход, только если текущий всё ещё наш, а стример, выбравший другой
 *   после нас, делает выбранный новым прежним: его выбор остаётся его.
 */
TransitionSteps plan_transition(bool wanted, const TransitionFacts &facts);

/* CameraFacts — что OBS знает о камере просьбы и о нашем фильтре. */
struct CameraFacts {
	bool camera = false;     // источник по uuid есть, и он камера
	bool name_taken = false; // на нём чужой фильтр с нашим именем
	std::string recorded;    // где стоит наш фильтр по `lookOwn`
};

/* CameraSteps — что сделать с фильтром и слово ответа. */
struct CameraSteps {
	CameraWord word = CameraWord::Cleared;
	std::string remove_from; // источник, с которого убрать наш фильтр; пусто — ни с какого
	bool put = false;        // поставить наш фильтр на камеру просьбы или обновить его там
};

/*
 * plan_camera — шаги к желаемому фильтру или к снятию.
 *
 * Заметки:
 * - Нет камеры или её имя фильтра занято чужим — `missing`, и наш фильтр уходит и с прежней камеры: желаемое её
 *   больше не называет.
 */
CameraSteps plan_camera(const std::optional<Camera> &wanted, const CameraFacts &facts);

/* answer_data — `{transition, camera}` ответа словами провода. */
std::string answer_data(TransitionWord transition, CameraWord camera);

/* FlagClear — что делать со своим, когда флаг `lookObs` закрыт. */
enum class FlagClear { Nothing, Now, AfterStream };

/*
 * flag_clear — флаг закрыт и что-то своё стоит: убрать сейчас или после эфира.
 *
 * Заметки:
 * - В эфире своё не снимается: снятие посреди эфира поменяло бы переход на глазах у зрителей.
 */
FlagClear flag_clear(bool open, bool streaming, const CollectionOwn &own);

/* LookHandlers — что плагин делает по `OverlayLook`: открыт ли флаг и как сойтись к просьбе. */
struct LookHandlers {
	std::function<bool()> open;
	std::function<Answer(const Ask &ask)> apply;
};

/* LookRequest — данные запроса и чьи адреса считать нашими. */
struct LookRequest {
	std::string data;
	AppOrigin origin;
};

/* handle_request — `OverlayLook` → ответ: флаг закрыт или данные кривые — 903, иначе обработчик. */
Answer handle_request(const LookRequest &request, const LookHandlers &handlers);

/* hello_part — `look` для `PluginHello`: версия и эффекты. */
nlohmann::json hello_part();

} // namespace overlay::look
