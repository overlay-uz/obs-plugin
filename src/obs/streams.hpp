/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <atomic>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include <QPointer>

#include <obs-frontend-api.h>

#include "../core/dock_own.hpp"
#include "../core/overlay.hpp"
#include "../core/ready_gate.hpp"
#include "canvas_dock.hpp"
#include "controls_button.hpp"
#include "multistream.hpp"
#include "store.hpp"
#include "targets_window.hpp"
#include "vertical_canvas.hpp"
#include "youtube_canvas.hpp"

namespace overlay {

/* VERTICAL_DOCK — док «overlay.uz · Вертикаль» холста вертикали, за флагом `vertical-preview`. */
inline const CanvasDockSpec VERTICAL_DOCK = {"overlay-uz-vertical-preview", "Preview.Title", "Preview.Off",
					     "vertical-preview", true};

/* YOUTUBE_DOCK — док «overlay.uz · YouTube» своей картинки YouTube, за флагом `youtube-canvas`. */
inline const CanvasDockSpec YOUTUBE_DOCK = {"overlay-uz-youtube-preview", "Preview.YouTubeTitle", "Preview.YouTubeOff",
					    "youtube-preview"};

/* StreamsOptions — куда идут события плагина (через фильтр к серверу) и строки своей секции дока. */
struct StreamsOptions {
	std::function<void(const char *type, const char *data)> event;
	std::function<void(std::vector<dock::OwnLine> lines)> own_lines; // в доке «Здоровье»; пусто — убрать
	std::function<AppOrigin()> origin;                               // чьи страницы наши
};

/*
 * Streams — эфир плагина сверх основного: цели мультистрима из окна «Мультистрим и вертикаль», холст вертикали и их связь
 * с событиями OBS.
 *
 * Заметки:
 * - Цели стартуют и гаснут сами, без сервера: старт эфира, его конец (и `STOPPING`, и упавший сам
 *   `STOPPED`), смена профиля, выход из OBS; смена коллекции гасит только цели вертикали (`failed`), холст
 *   уходит с коллекцией, а цели основного холста на общем кодировщике идут дальше.
 * - Всё новое стоит за флагами комнаты: закрытый `multistream` прячет кнопку площадок и свою секцию и не
 *   стартует цели (уже идущие доживают эфир), закрытый `vertical` прячет двойной формат, закрытый
 *   `vertical-preview` убирает док «Вертикаль», закрытый `youtube-canvas` — свою картинку YouTube и её док.
 * - Холст ищется при загрузке, смене коллекции и `CANVAS_*`, а отпускается до `ClearCanvases`; не стало
 *   холста — гаснут цели вертикали.
 */
class Streams {
public:
	explicit Streams(Store &store);

	/* start — из потока интерфейса после загрузки модулей. */
	void start(StreamsOptions options);

	/* put_handlers — свой запрос вертикали в обработчики плагина. */
	void put_handlers(OwnHandlers &handlers);

	/* on_frontend_event — событие интерфейса OBS. */
	void on_frontend_event(enum obs_frontend_event event);

	/* after_hello — состояние целей и холста серверу вслед за hello. */
	void after_hello();

	/* open_window — окно «overlay.uz · Мультистрим и вертикаль»: кнопка в «Управлении» и меню «Сервис»; закрытая комната — ничего. */
	void open_window();

	/* take_room_flags — флаги комнаты: от сервера (`OverlayRoomFlags`) или закрытые отвязкой. */
	void take_room_flags(const RoomFlags &flags);

	/* transition_edited — стингер оформления правился: копия перехода своей картинки YouTube — заново; поток интерфейса. */
	void transition_edited();

	/* take_room_links — привязанные площадки: от сервера (`OverlayRoomLinks`) или стёртые отвязкой. */
	void take_room_links(const RoomLinks &links);

private:
	void multistream_event(enum obs_frontend_event event);
	void tell_state();
	void note_dual();
	RoomFlags flags_now();
	RoomLinks links_now();
	SaveAnswer save_target(const std::string &id, const local::TargetForm &form);
	std::string set_dual(bool on);
	void canvas_ready();
	bool wanted_now();
	void detect_main();
	std::string main_codec();
	void sample_main();
	void show_section(const local::StateInput &input);
	void post_lines();
	void add_tools_item();
	DualLine dual_line();
	void vertical_event(enum obs_frontend_event event);
	void start_own_picture(const std::function<AppOrigin()> &origin);
	bool own_picture_wanted();
	PictureLine picture_line();

	Multistream multistream;
	VerticalCanvas vertical;
	CanvasDock preview{VERTICAL_DOCK};        // док «overlay.uz · Вертикаль»
	YoutubeCanvas youtube;                    // холст своей картинки YouTube
	CanvasDock youtube_preview{YOUTUBE_DOCK}; // док «overlay.uz · YouTube»
	Store &store;
	std::function<void(std::vector<dock::OwnLine> lines)> own_lines;
	std::mutex lines_mutex;                // `last_lines`: поток состояния пишет, поток флагов читает
	std::vector<dock::OwnLine> last_lines; // строки выходов последнего состояния
	ControlsButton controls;               // только поток интерфейса
	std::function<void(const char *type, const char *data)> send;
	std::atomic<bool> multistream_open{false}; // флаг комнаты `multistream`, из `config.json` и от сервера
	std::atomic<bool> vertical_open{false};    // флаг комнаты `vertical`
	std::atomic<bool> own_picture_flag{false}; // флаг комнаты `youtube-canvas`
	std::atomic<bool> main_hardware{true};     // кодировщик основного выхода — видеокарта или неизвестен
	std::atomic<int> main_encoder{0};          // `frontend::MainEncoder`: до загрузки OBS — из профиля
	std::atomic<bool> twitch_linked{false};    // Twitch привязан в панели, из `config.json` и от сервера
	std::atomic<bool> youtube_linked{false};   // YouTube привязан в панели
	std::atomic<bool> tools_added{false};      // пункт «Сервис» поставлен: убрать его у OBS нечем
	std::atomic<int> main_kind{static_cast<int>(local::MainKind::Custom)}; // сервис основного эфира
	std::atomic<bool> dual_needs{false}; // двойному формату профиля нужен наш холст: включён или ждёт его
	bool profile_leaving = false;        // OBS меняет профиль и поставит выходы заново; только поток интерфейса
	std::atomic<bool> dual_asked{false}; // двойной формат заказан, холста ещё нет
	std::atomic<int> main_kbps{-1};      // кбит/с основного эфира для секции
	std::atomic<int> main_dropped{0};    // потерянные кадры основного эфира, в десятых процента
	multistream::KbpsMeter main_meter;   // только поток интерфейса
	std::atomic<bool> dual_on{false}; // двойной формат из профиля: читается в потоке интерфейса, шлётся из любого

	std::mutex platforms_mutex;                        // пишет поток флагов, читают старт целей и окно
	std::optional<std::vector<std::string>> platforms; // `platforms`: площадки тарифа комнаты; нет — любые
	std::atomic<bool> platforms_warned{false};         // кривой `platforms` уже записан в журнал
};

} // namespace overlay
