/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "dock_switch.hpp"

#include <QApplication>
#include <QPainter>
#include <QStyle>
#include <QStyleOptionButton>
#include <QVariantAnimation>

#ifdef _WIN32
#include <windows.h>
#endif

#include "../core/dock_look.hpp"

namespace overlay {

namespace {

const qreal KNOB_INSET = 2; // зазор ручки от края дорожки

/* system_animates — разрешает ли система движение: в Windows — флаг анимаций окон, иначе да. */
bool system_animates()
{
#ifdef _WIN32
	BOOL on = TRUE;

	if (!SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &on, 0)) {
		return true;
	}

	return on != FALSE;
#else
	return true;
#endif
}

dock::Rgb rgb_of(const QColor &color)
{
	return {color.red(), color.green(), color.blue()};
}

QColor color_of(dock::Rgb rgb)
{
	return QColor(rgb.red, rgb.green, rgb.blue);
}

/* blend — цвет дорожки на пути ручки: от выключенного к включённому. */
QColor blend(const QColor &off, const QColor &on, qreal share)
{
	auto part = [share](int from, int to) {
		return static_cast<int>(from + (to - from) * share);
	};

	return QColor(part(off.red(), on.red()), part(off.green(), on.green()), part(off.blue(), on.blue()));
}

} // namespace

dock::StyleInput style_input(const QWidget *widget)
{
	// Палитра приложения, а не виджета: своя таблица делает фон панели прозрачным.
	QPalette palette = QApplication::palette();
	dock::StyleInput input;
	qreal points = widget->font().pointSizeF();

	input.base = rgb_of(palette.color(QPalette::Base));
	input.window = rgb_of(palette.color(QPalette::Window));
	input.text = rgb_of(palette.color(QPalette::WindowText));
	input.button = rgb_of(palette.color(QPalette::Button));
	input.points = points > 0 ? points : input.points;

	return input;
}

SwitchCheck::SwitchCheck(QWidget *parent) : ElidedCheck(parent), motion(new QVariantAnimation(this))
{
	setObjectName("dock-switch");
	motion->setStartValue(0.0);
	motion->setEndValue(1.0);

	QObject::connect(motion, &QVariantAnimation::valueChanged, this, [this](const QVariant &value) {
		knob = value.toReal();
		update();
	});
	QObject::connect(this, &QCheckBox::toggled, this, [this](bool on) { slide(on); });
}

void SwitchCheck::slide(bool on)
{
	int duration = dock::switch_slide_ms(system_animates());
	qreal target = on ? 1.0 : 0.0;

	motion->stop();

	if (duration == 0 || !isVisible()) {
		knob = target;
		update();

		return;
	}

	motion->setDuration(duration);
	motion->setStartValue(knob);
	motion->setEndValue(target);
	motion->start();
}

void SwitchCheck::paintEvent(QPaintEvent *event)
{
	ElidedCheck::paintEvent(event);

	QStyleOptionButton option;

	initStyleOption(&option);

	QRectF track = style()->subElementRect(QStyle::SE_CheckBoxIndicator, &option, this);
	dock::StyleInput input = style_input(this);
	QColor on = color_of(dock::switch_track(input, true));
	QColor off = color_of(dock::switch_track(input, false));
	qreal side = track.height() - KNOB_INSET * 2;
	qreal left = track.left() + KNOB_INSET + (track.width() - side - KNOB_INSET * 2) * knob;
	QPainter painter(this);

	painter.setRenderHint(QPainter::Antialiasing);
	painter.setPen(Qt::NoPen);
	painter.setBrush(blend(off, on, knob));
	painter.setOpacity(isEnabled() ? 1.0 : 0.5);
	painter.drawRoundedRect(track, track.height() / 2, track.height() / 2);
	painter.setBrush(Qt::white);
	painter.drawEllipse(QRectF(left, track.top() + KNOB_INSET, side, side));
}

} // namespace overlay
