/* SPDX-License-Identifier: GPL-2.0-only */

#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>

#include <QWidget>

#include <obs.h>

#include "../core/safe_zones.hpp"

namespace overlay {

/* CanvasSupply — холст для кадра: новая ссылка, которую экран отпустит после отрисовки, или пусто. */
using CanvasSupply = std::function<obs_canvas_t *()>;

/*
 * PreviewDisplay — виджет со своим окном, где экран OBS (`obs_display_*`) рисует готовый кадр холста,
 * вписанный по центру с полосами.
 *
 * Заметки:
 * - По образцу `OBSQTDisplay` OBS 32 (GPL-2.0-or-later): своё окно (`WA_NativeWindow`), экран создаётся,
 *   когда окно показано, меняет размер в пикселях экрана и уходит вместе с поверхностью окна.
 * - Скрытый виджет не рисует: экран выключен (`obs_display_set_enabled`), поток графики его пропускает.
 * - Какой холст рисовать, экран не знает: его даёт `CanvasSupply` на каждый кадр. Зоны площадок
 *   ложатся поверх картинки, только если их выбрали (`set_zones`).
 */
class PreviewDisplay : public QWidget {
public:
	PreviewDisplay(QWidget *parent, CanvasSupply supply);
	~PreviewDisplay() override;

	PreviewDisplay(const PreviewDisplay &) = delete;
	PreviewDisplay &operator=(const PreviewDisplay &) = delete;

	/* end — убрать экран и больше не создавать: OBS выходит, а графика ещё жива. */
	void end();

	/* settle — дождаться кадра, что идёт сейчас: после этого прежний холст поставщика экран не держит. */
	void settle();

	/* set_zones — какие зоны площадок рисовать поверх картинки со следующего кадра; из любого потока. */
	void set_zones(zones::Pick pick);

	QPaintEngine *paintEngine() const override;

protected:
	void paintEvent(QPaintEvent *event) override;
	void resizeEvent(QResizeEvent *event) override;
	void moveEvent(QMoveEvent *event) override;
	void showEvent(QShowEvent *event) override;
	void hideEvent(QHideEvent *event) override;
	bool event(QEvent *event) override;
	bool eventFilter(QObject *watched, QEvent *event) override;

private:
	static void draw(void *param, uint32_t cx, uint32_t cy);

	void create();
	void destroy();
	void follow(bool shown);
	void rescreen();

	CanvasSupply supply;
	std::mutex drawing;                  // кадр в потоке графики; `settle` ждёт его
	obs_display_t *display = nullptr;    // только поток интерфейса
	QMetaObject::Connection screen_link; // смена монитора у окна верхнего уровня, где сейчас виджет
	bool ended = false;
	std::atomic<int> zones_pick{static_cast<int>(zones::Pick::Off)}; // читает поток графики
	std::atomic<int> zones_line{1};                                  // толщина рамки зон в пикселях экрана
};

} // namespace overlay
