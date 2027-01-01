/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <atomic>
#include <functional>
#include <memory>
#include <string>

#include <obs-frontend-api.h>
#include <obs.h>

#include "../core/url.hpp"
#include "../core/youtube_canvas.hpp"
#include "youtube_twin.hpp"

class QTimer;

namespace overlay {

/* YoutubeOptions — когда холст нужен, кто его держит и кому сказать. */
struct YoutubeOptions {
	std::function<AppOrigin()> origin;                 // чьи страницы наши
	std::function<bool()> wanted;                      // включена цель со своей картинкой, флаг открыт
	std::function<bool()> busy;                        // цель своей картинки идёт: холст не пересоздаётся
	std::function<void(obs_canvas_t *canvas)> picture; // док «overlay.uz · YouTube»; пусто — холста нет
	std::function<void()> changed;                     // холст появился, ушёл или двойник стал неполным
};

/*
 * YoutubeCanvas — холст своей картинки YouTube «Overlay · YouTube»: частный холст libobs с видео
 * основного, где канал 0 — свой переход, а в нём двойник сцены программы (`YoutubeTwin`).
 *
 * Заметки:
 * - Холст частный и создаётся сразу с видео (`obs_canvas_create_private`): его нет в списке холстов
 *   фронтенда и в выборе двойного формата Twitch, коллекция его не сохраняет, а сброс видео, что
 *   отказывает при любом идущем выходе, ему не нужен.
 * - Смена сцены идёт тем же переходом, что у основного: его частная копия стартует по сигналу
 *   `transition_start` перехода в канале 0; сцена — то, что этот канал показывает, а не программа
 *   фронтенда (она меняется в конце перехода, а в студийном режиме — оригинал копии в эфире).
 * - Холст не пересоздаётся и не убирается, пока цель своей картинки идёт (`busy`).
 */
class YoutubeCanvas {
public:
	YoutubeCanvas();
	~YoutubeCanvas();

	YoutubeCanvas(const YoutubeCanvas &) = delete;
	YoutubeCanvas &operator=(const YoutubeCanvas &) = delete;

	/* start — в потоке интерфейса после загрузки модулей. */
	void start(YoutubeOptions options);

	/* refresh — холст по `wanted`: создать, убрать или пересоздать под новое видео; поток интерфейса. */
	void refresh();

	/* video — видео холста для своего кодировщика; холста нет или видео не основное — пусто. */
	video_t *video();

	/* facts — холст для отчёта: есть ли он и весь ли двойник; из любого потока. */
	youtube::CanvasFacts facts();

	/* on_frontend_event — сцена, переход, коллекция, профиль, выход OBS. */
	void on_frontend_event(enum obs_frontend_event event);

	/* on_transition — переход основного холста стартовал; из любого потока. */
	void on_transition();

	/* on_change — сигнал сцены двойника; из любого потока. */
	void on_change(TwinChange change);

	/* follow_copy — копия перехода OBS за его сменой или правкой (стингер оформления); поток интерфейса. */
	void follow_copy();

private:
	void create();
	void remove();
	void rebuild(bool animated);
	void check();
	void hook();
	void unhook();
	void later(std::function<void()> work, int delay_ms);
	void swap_transition();
	bool matches_main();
	obs_source_t *make_transition();

	YoutubeOptions options;
	std::unique_ptr<YoutubeTwin> twin;
	obs_canvas_t *canvas = nullptr;          // только поток интерфейса
	obs_source_t *transition = nullptr;      // свой переход в канале 0
	obs_source_t *hooked = nullptr;          // источник канала 0 основного холста: его старт слушается
	std::string last_signature;              // подпись двойника при сборке
	std::string copied_mark;                 // метка перехода OBS, с которого снята своя копия
	QTimer *timer = nullptr;                 // сверка раз в 5 с
	bool clearing = false;                   // коллекция меняется или OBS выходит
	std::atomic<bool> ready{false};          // холст есть с видео
	std::atomic<bool> partial{false};        // двойник без части наших страниц
	std::atomic<bool> rebuild_queued{false}; // пересборка уже ждёт в очереди
	std::atomic<bool> copy_queued{false};    // новая копия перехода ждёт конца своего
	std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>>(true);
};

} // namespace overlay
