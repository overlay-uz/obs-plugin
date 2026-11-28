/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include "../core/dock_style.hpp"
#include "dock_fit_layout.hpp"

class QVariantAnimation;

namespace overlay {

/* style_input — цвета палитры темы OBS и шрифт виджета: из них своя таблица стилей и переключатель. */
dock::StyleInput style_input(const QWidget *widget);

/*
 * SwitchCheck — переключатель дока: круглая ручка на дорожке вместо галочки темы, подпись сокращается,
 * как у флажка.
 *
 * Заметки:
 * - Рисуется сам, цветами палитры темы в миг рисования: смена темы OBS перекрашивает его без картинок.
 * - Ручка ползёт `dock::switch_slide_ms`: в Windows с выключенными анимациями она прыгает сразу.
 */
class SwitchCheck : public ElidedCheck {
public:
	explicit SwitchCheck(QWidget *parent);

protected:
	void paintEvent(QPaintEvent *event) override;

private:
	void slide(bool on);

	QVariantAnimation *motion = nullptr;
	qreal knob = 0; // 0 — выключен, 1 — включён
};

} // namespace overlay
