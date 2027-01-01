/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <string>
#include <vector>

#include "setup.hpp"
#include "url.hpp"

namespace overlay::vertical {

/*
 * Вертикаль без OBS: разбор `OverlayVerticalSetup`, места элементов,
 * решение двойного формата по значениям профиля и ворота холста.
 *
 * Заметки:
 * - Адреса — только наш хост и пути своих страниц с `out=vertical`, камера и игра — входы стримера по
 *   uuid внутри 1080×1920: сломанный сервер не поставит в OBS чужую страницу и не создаст входа.
 * - API холстов OBS помечен нестабильным, поэтому каждый шаг идёт через `gate_of`, а холст в эфире не
 *   создаётся и не сбрасывается (502).
 */

const char *const SETUP_REQUEST = "OverlayVerticalSetup";
const char *const STATE_EVENT = "OverlayVerticalState";
const char *const CANVAS_NAME = "Overlay · Вертикаль";
const char *const SCENE_NAME = "Overlay · Вертикаль";
const char *const BACKGROUND_NAME = "Overlay · Вертикаль · Фон";
const char *const OVERLAY_NAME = "Overlay · Вертикаль · Оверлей";
const int WIDTH = 1080;
const int HEIGHT = 1920;
const size_t FEEDS_LIMIT = 2;
const int STREAM_RUNNING = 502;   // obs-websocket: StreamRunning — нельзя в эфире
const int NOT_FOUND = 600;        // obs-websocket: ResourceNotFound — холста или входа нет
const int NAME_TAKEN = 601;       // obs-websocket: ResourceAlreadyExists — под нашим именем чужое
const int NOT_ON_PROGRAM = 604;   // obs-websocket: InvalidResourceState — вход не в сцене эфира
const int NOT_CONFIGURABLE = 606; // obs-websocket: ResourceNotConfigurable — сервис без улучшенного вещания

/* Role — что за вход стримера стоит в вертикали. */
enum class Role { Camera, Game };

/* Crop — обрезка входа в его пикселях, как `obs_sceneitem_crop`. */
struct Crop {
	int left = 0;
	int top = 0;
	int right = 0;
	int bottom = 0;
};

/* Feed — вход стримера основного холста и его место в 1080×1920. */
struct Feed {
	Role role = Role::Camera;
	std::string source_uuid;
	int left = 0;
	int top = 0;
	int width = 0;
	int height = 0;
	Crop crop;
};

/* Setup — что просит сервер; при `on: false` остальное не читается. */
struct Setup {
	bool on = false;
	std::string background;
	std::string overlay;
	std::vector<Feed> feeds;
};

/* SetupParsed — разобранный `OverlayVerticalSetup` или слова отказа (903). */
struct SetupParsed {
	Setup setup;
	std::string refusal;
};

/* parse_setup — `{on, backgroundUrl, overlayUrl, feeds}`. */
SetupParsed parse_setup(const std::string &data, const AppOrigin &origin);

/* sources_of — наши два источника вертикали: «Фон» внизу, «Оверлей» вверху, оба звуком через OBS. */
std::vector<setup::Source> sources_of(const Setup &setup);

/*
 * hidden_in_mixer — прячется ли наш источник из микшера звука OBS: оба браузера вертикали — да.
 *
 * Заметки:
 * - Они молчат нарочно (без дорожек, страница `out=vertical` без звука), и микшер OBS 33 показывал бы их
 *   «Unassigned», как ошибку настройки. Браузеры основного холста микшер и так не показывает: «Фон» без
 *   звука через OBS, а «Оверлей» звучит по-настоящему.
 */
bool hidden_in_mixer(const std::string &name);

/*
 * browser_settings — настройки браузера вертикали: адрес, 1080×1920 и флаги.
 *
 * Заметки:
 * - `shutdown`: страница выгружается, пока холст не показывает сцену, и вертикаль, которой никто не ждёт, не
 *   рендерит браузеры.
 */
std::string browser_settings(const setup::Source &source);

/* Placement — элемент входа: левый верх и рамка в холсте, обрезка в пикселях входа. */
struct Placement {
	float x = 0;
	float y = 0;
	float width = 0;
	float height = 0;
	Crop crop;
};

/* place — место входа: рамка из раскладки, вход заполняет её с обрезкой по краям рамки. */
Placement place(const Feed &feed);

/*
 * keeps_item — остаётся ли элемент в сцене вертикали: наш браузер — всегда, вход стримера — только пока
 * он в сцене эфира основного холста.
 *
 * Заметки:
 * - Вертикаль показывает только то, что уже идёт в основной эфир: сломанный сервер не выведет в неё
 *   спрятанную камеру или захват экрана.
 */
bool keeps_item(bool ours, bool on_program);

/* Gate — можно ли работать с холстом. */
enum class Gate { Ready, Missing, NoVideo };

/* CanvasFacts — что OBS сказал о холсте с нашим именем. */
struct CanvasFacts {
	bool found = false;
	bool removed = false;
	bool has_video = false;
};

/* gate_of — удалённый холст равен отсутствию; без видео он есть, но рисовать нечем. */
Gate gate_of(const CanvasFacts &facts);

/*
 * heals_video — вернуть ли видео холсту, что нашёлся без видео: да, если на нём ничего не идёт.
 *
 * Заметки:
 * - Коллекция OBS сохраняет холст без настроек видео: после перезапуска наш холст есть, а видео у него
 *   нет, и цель 9:16 ответила бы `canvas`, а двойной формат остался бы без картинки.
 * - Без видео выхода на холсте быть не может; проверка — на случай, если OBS решит иначе.
 */
bool heals_video(Gate gate, bool canvas_busy);

/* ShowFacts — что решает, показывает ли канал холста нашу сцену. */
struct ShowFacts {
	bool scene = false;     // на нашем холсте есть наша сцена
	bool wanted = false;    // 9:16 нужна (`local::canvas_wanted`)
	bool flag_open = false; // флаг комнаты `vertical` открыт
};

/*
 * shows_scene — показать ли нашу сцену в канале 0 холста: есть, нужна и флаг открыт.
 *
 * Заметки:
 * - Слова сервера здесь нет: он нужен, только чтобы холст построить. Холст, построенный раньше,
 *   показывает картинку и без связи с сервером, иначе цель 9:16 ушла бы в эфир чёрной.
 */
bool shows_scene(const ShowFacts &facts);

/* CanvasStep — что сделать с холстом перед сценой. */
enum class CanvasStep { Use, Create, Reset, Refuse };

/* canvas_step — создать или сбросить холст можно только вне эфира: в эфире — отказ 502. */
CanvasStep canvas_step(Gate gate, bool streaming);

/* setup_answer — `{canvas, background, overlay}`: `created`, `found` или `updated`. */
std::string setup_answer(CanvasStep canvas, const std::vector<setup::Step> &steps);

/* DualFacts — профиль OBS и что плагин помнит о двойном формате. */
struct DualFacts {
	bool on = false;
	bool streaming = false;
	bool has_multitrack_url = false; // у сервиса основного эфира есть улучшенное вещание (Twitch)
	bool enabled = false;            // `Stream1/EnableMultitrackVideo`
	std::string extra_canvas;        // `Stream1/MultitrackExtraCanvas`
	std::string our_uuid;            // uuid нашего холста
	bool extra_alive = false;        // холст `extra_canvas` сейчас есть в OBS, наш он или нет
	bool own = false;                // `OverlayUz/DualFormatOwn` профиля: `EnableMultitrackVideo` включал плагин
	bool own_noted = false;          // `DualFormatOwn` в профиле есть: двойной формат здесь когда-то ставил плагин
	std::string written;             // `OverlayUz/DualFormatCanvas`: последний uuid, что записал плагин
	bool waits = false;              // `OverlayUz/DualFormatWaits`: двойной формат снят до возвращения холста
	bool built_enabled = true; // улучшенное вещание было включено, когда OBS в этом запуске ставил свои выходы
};

/* NOTHING_WRITTEN — `DualFormatCanvas` профиля 0.6–0.7.x, где нашего uuid не нашлось: дальше профиль не «старый». */
const char *const NOTHING_WRITTEN = "none";

/* DualPlan — что записать в профиль; `code` не 0 — ничего, отказ. */
struct DualPlan {
	int code = 0;
	bool set_enabled = false;
	bool enabled = false;
	bool set_canvas = false;
	bool remove_canvas = false;
	bool own = false;
	std::string written;
	bool waits = false;
};

/*
 * dual_plan — двойной формат: только вне эфира и только при улучшенном вещании сервиса.
 *
 * Заметки:
 * - «Выкл» убирает только наш uuid и выключает `EnableMultitrackVideo`, только если его включал плагин:
 *   улучшенное вещание, которое стример включил сам, остаётся.
 */
DualPlan dual_plan(const DualFacts &facts);

/*
 * follow_plan — двойной формат вслед за холстом: наш uuid в профиле не должен пережить наш холст.
 *
 * Заметки:
 * - OBS не начинает эфир, если холста из профиля нет, а холст живёт в коллекции сцен: другой наш холст — новый
 *   uuid, никакого — ключ и включённое плагином улучшенное вещание уходят, и метка `waits` вернёт их с холстом.
 * - Чужой uuid не трогается никогда. В профиле 0.6–0.7.x (`DualFormatOwn` есть, `DualFormatCanvas` нет) своим
 *   считается и uuid, которого в OBS нет: иначе эфир остался бы запертым.
 */
DualPlan follow_plan(const DualFacts &facts);

/*
 * plan_writes — меняет ли план профиль: ключи OBS или своё из `OverlayUz`.
 *
 * Заметки:
 * - План без перемен ничего не пишет: «вкл» поверх включённого стримером улучшенного вещания не
 *   делает его «нашим».
 */
bool plan_writes(const DualFacts &facts, const DualPlan &plan);

/*
 * outputs_see — включено ли улучшенное вещание для выходов OBS, когда профиль загружен или сменён; `facts.built_enabled`
 * — каким выходы видели его до того.
 *
 * Заметки:
 * - Копию и переименование профиля OBS тоже называет сменой, но выходов не ставит (`rebuilt` ложно): в копии того же
 *   профиля они видят то же, что видели, а в новом профиле улучшенного вещания нет.
 */
bool outputs_see(const DualFacts &facts, bool rebuilt);

/*
 * dual_waits_for_restart — двойной формат включён, а заработает только после перезапуска OBS.
 *
 * Заметки:
 * - `EnableMultitrackVideo` OBS читает, лишь когда ставит свои выходы: включённое плагином позже он до перезапуска не
 *   видит. Включённое самим стримером OBS подхватил, сохраняя настройки.
 */
bool dual_waits_for_restart(const DualFacts &facts);

/* dual_word — `on`, `off` или `unavailable` для `OverlayVerticalState` и ответа. */
const char *dual_word(const DualFacts &facts);

/* StateFacts — данные `OverlayVerticalState`. */
struct StateFacts {
	bool ready = false;
	bool on = false;
	std::string dual_format = "unavailable";
	bool scene = false;
};

/* state_data — `{canvas: "none" | "ready", on, dualFormat, scene}`. */
std::string state_data(const StateFacts &facts);

/* clean_state — данные события на пути к серверу: только его четыре поля; кривые — пусто. */
std::string clean_state(const std::string &data);

} // namespace overlay::vertical
