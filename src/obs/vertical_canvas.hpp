/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <string>

#include <obs.h>

#include "../core/dispatch.hpp"
#include "../core/vertical.hpp"
#include "program_facts.hpp"

namespace overlay {

/* VerticalOptions — куда говорить о холсте и кого будить, когда его не стало. */
struct VerticalOptions {
	std::function<void(const char *type, const std::string &data)> event; // через фильтр событий к серверу
	std::function<void()> lost;                                           // холст удалён: гасить его цели
	std::function<bool()> busy;                                           // на холсте идёт наш выход
	std::function<bool()> wanted;                                         // нужен ли холст (`local::canvas_wanted`)
	std::function<bool()> flag_open;                                      // флаг комнаты `vertical` открыт
	std::function<void()> ready;                                          // настройка поставила холст
	std::function<void(obs_canvas_t *canvas)> picture;                    // доку «Вертикаль»: показан или пусто
	std::function<void(bool none)> feedless;                              // доку: в сцене нет камеры и игры
	AppOrigin origin;
};

/*
 * VerticalCanvas — холст «Overlay · Вертикаль»: найти, поставить сцену, включить канал, двойной формат.
 *
 * Заметки:
 * - Холст фронтенда сохраняет коллекция сцен OBS; плагин держит на него ссылку и отпускает её до
 *   `ClearCanvases` (смена коллекции, выход), ничего не удаляя.
 * - Всё идёт в потоке интерфейса: список холстов — вектор окна OBS.
 * - Поиск и создание по образцу Aitum Vertical (`vertical-canvas.cpp`, GPL-2.0): имя одно, второй
 *   холст с ним не создаётся никогда.
 */
class VerticalCanvas {
public:
	~VerticalCanvas();

	/* start — запомнить, куда говорить; из потока интерфейса, до первого запроса. */
	void start(VerticalOptions options);

	/* find — найти наш холст по имени: загрузка, смена коллекции, `CANVAS_ADDED` и `…_REMOVED`. */
	void find();

	/*
	 * program_changed — сцена эфира сменилась: входы вертикали видимы, только пока показаны в ней.
	 *
	 * Заметки:
	 * - Её сигналы `item_add`, `item_remove` и `item_visible` и сигналы вложенных сцен будят то же самое:
	 *   спрятанная в эфире камера прячется и в вертикали.
	 */
	void program_changed();

	/* set_clearing — коллекция сцен снимается или OBS выходит: `Setup` и `DualFormat` отвечают 702. */
	void set_clearing(bool on);

	/*
	 * refresh_wanted — холст по нужде: нужен — видео и сцена в канале (`vertical::shows_scene`), не нужен —
	 * пустой канал; только поток интерфейса.
	 *
	 * Заметки:
	 * - Снять видео холста OBS 32 и 33 не дают: `obs_canvas_clear_mix` внутренний, а `obs_canvas_reset_video`
	 *   только пересоздаёт смесь. Видео остаётся до перезапуска, где лечение без нужды его не поднимет.
	 * - `obs_canvas_reset_video` отказывает, пока идёт любой выход OBS (`obs_video_active`): холст без видео
	 *   поднимается только вне эфира.
	 */
	void refresh_wanted();

	/* drop — отпустить свои ссылки: коллекция меняется или OBS выходит. */
	void drop();

	/*
	 * video — видео холста для цели вертикали сейчас; холста нет — пусто. Только из потока интерфейса.
	 *
	 * Заметки:
	 * - Не запоминается: `obs_reset_video` (смена частоты или размера в настройках) освобождает смеси
	 *   холстов без события фронтенда.
	 * - Холст без видео (так он приходит из коллекции после перезапуска) сначала лечится (`heal`).
	 */
	video_t *video();

	/* setup — `OverlayVerticalSetup`: из потока запросов, работа — в потоке интерфейса. */
	Answer setup(const vertical::Setup &setup);

	/*
	 * dual_format — двойной формат Twitch из окна «Мультистрим и вертикаль»; только поток интерфейса.
	 *
	 * Заметки:
	 * - Только вне эфира и у сервиса с улучшенным вещанием; «выкл» возвращает только включённое плагином в
	 *   этом профиле.
	 */
	Answer dual_format(bool on);

	/* DualView — что показать в окне: включён ли, можно ли (Twitch), идёт ли эфир. */
	struct DualView {
		bool on = false;
		bool available = false;
		bool on_air = false;
		bool own_enabled = false; // `EnableMultitrackVideo` включил плагин в этом профиле
		bool service_ok = false;  // сервис основного эфира — с улучшенным вещанием (Twitch)
	};

	/* dual_view — двойной формат сейчас; только поток интерфейса. */
	DualView dual_view();

	/* tell_state — `OverlayVerticalState` серверу: после hello и на каждую смену. */
	void tell_state();

private:
	Answer setup_here(const vertical::Setup &setup);
	vertical::Gate gate();
	std::string state_here();
	void queue_refresh();
	void heal();
	bool reset(obs_canvas_t *target);
	void tell_picture();
	bool shown(obs_scene_t *scene);

	VerticalOptions options;
	std::mutex mutex;               // `last_state`: его читает поток связи после hello
	obs_canvas_t *canvas = nullptr; // только поток интерфейса
	std::string last_state;
	std::vector<vertical::Feed> feeds; // входы последней настройки: их обрезка и место; только поток интерфейса
	ProgramWatch program;
	std::atomic<bool> clearing{true}; // до `FINISHED_LOADING` коллекции ещё нет
	std::atomic<bool> queued{false};
	std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>>(true);
};

} // namespace overlay
