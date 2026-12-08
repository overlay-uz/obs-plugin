/* SPDX-License-Identifier: GPL-2.0-only */

#pragma once

#include <mutex>

#include <QPointer>

#include <obs-frontend-api.h>
#include <obs.h>

#include "preview_display.hpp"
#include "store.hpp"

class QLabel;
class QPoint;

namespace overlay {

/* CanvasDockSpec — какой это док: id в OBS, ключи заголовка и строки «холста нет», id в `placed`, 9:16 ли он. */
struct CanvasDockSpec {
	const char *obs_id = nullptr;    // id дока в OBS
	const char *title_key = nullptr; // слово после «overlay.uz · »
	const char *off_key = nullptr;   // строка, пока холста нет: как его включить
	const char *placed_id = nullptr; // в `placed` `config.json`: первый показ уже был
	bool vertical = false;           // 9:16: ширина по картинке, строка о входах, меню и зоны площадок
};

/*
 * CanvasDock — док OBS с последним кадром холста плагина: экран (`PreviewDisplay`) или строка, пока холста нет.
 *
 * Заметки:
 * - Холст док держит своей ссылкой и отдаёт экрану на каждый кадр новой (`CanvasSupply`); прежнюю он
 *   отпускает только после кадра, что её взял (`settle`), так что последней ссылкой поток графики не владеет.
 * - Дока нет, пока его флаг комнаты закрыт: он заводится и убирается по флагу (`allow`).
 * - Холст в доке стоит один спрайт и вывод своего окна, только пока док виден: кадр холста OBS рендерит и без него.
 */
class CanvasDock {
public:
	explicit CanvasDock(CanvasDockSpec spec);

	CanvasDock(const CanvasDock &) = delete;
	CanvasDock &operator=(const CanvasDock &) = delete;

	/* start — в `post_load`: флаг из `config.json` открыт — док сразу, до того как OBS вернёт раскладку. */
	void start(Store &store, bool open);

	/* allow — флаг дока открыт или закрыт; из любого потока, работа — в потоке интерфейса. */
	void allow(bool open);

	/* show — холст для экрана или пусто; только поток интерфейса, до того как холст уйдёт. */
	void show(obs_canvas_t *canvas);

	/* feedless — в сцене вертикали нет ни камеры, ни игры: строка «Настроить» над картинкой; поток интерфейса. */
	void feedless(bool none);

	/* on_frontend_event — загрузка OBS (первый показ дока) и выход (экран и ссылка уходят). */
	void on_frontend_event(enum obs_frontend_event event);

private:
	void add();
	void remove();
	void place();
	void shut();
	void refresh();
	obs_canvas_t *supply();
	QWidget *make_hint(QWidget *parent);
	void listen_menu(QWidget *widget);
	void menu(const QPoint &where);
	void pick_zones(zones::Pick pick);
	void fit();
	void open_layouts();

	CanvasDockSpec spec;
	Store *store = nullptr;
	std::mutex mutex;               // `canvas`: его читает поток графики
	obs_canvas_t *canvas = nullptr; // своя ссылка; пусто — холста нет
	QPointer<QWidget> panel;
	QPointer<PreviewDisplay> display;
	QPointer<QLabel> line;
	QPointer<QWidget> hint; // строка «Камера и игра не выбраны» с кнопкой «Настроить»
	bool bare = false;      // в сцене вертикали нет входов стримера
	bool loaded = false;    // `FINISHED_LOADING` прошёл: OBS уже вернул раскладку
	bool ended = false;     // OBS выходит: дока больше не будет
};

} // namespace overlay
