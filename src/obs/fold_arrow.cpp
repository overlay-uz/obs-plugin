/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "fold_arrow.hpp"

#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QToolButton>

#include "../core/dock_look.hpp"

namespace overlay {

namespace {

/* arrow_side — сторона стрелки в точках: ⅔ высоты строки текста кнопки. */
int arrow_side(const QWidget *widget)
{
	return dock::fold_arrow_size(widget->fontMetrics().height());
}

/* triangle — треугольник в квадрате `side`: вершиной вниз или вправо, с полями в шестую стороны. */
QPainterPath triangle(qreal side, bool open)
{
	qreal margin = side / 6.0;
	qreal low = margin;
	qreal high = side - margin;
	qreal middle = side / 2.0;
	QPainterPath path;

	if (open) {
		path.moveTo(low, low + margin / 2.0);
		path.lineTo(high, low + margin / 2.0);
		path.lineTo(middle, high - margin / 2.0);
	} else {
		path.moveTo(low + margin / 2.0, low);
		path.lineTo(high - margin / 2.0, middle);
		path.lineTo(low + margin / 2.0, high);
	}

	path.closeSubpath();

	return path;
}

} // namespace

QIcon fold_icon(const QWidget *widget, bool open)
{
	int side = arrow_side(widget);
	qreal ratio = widget->devicePixelRatioF();
	QPixmap pixmap(static_cast<int>(side * ratio), static_cast<int>(side * ratio));

	pixmap.setDevicePixelRatio(ratio);
	pixmap.fill(Qt::transparent);

	QPainter painter(&pixmap);

	painter.setRenderHint(QPainter::Antialiasing);
	painter.setPen(Qt::NoPen);
	painter.setBrush(widget->palette().color(QPalette::WindowText));
	painter.drawPath(triangle(side, open));
	painter.end();

	return QIcon(pixmap);
}

void style_fold_button(QToolButton *button)
{
	int side = arrow_side(button);

	button->setMinimumSize(button->sizeHint());
	button->setAutoRaise(true);
	button->setArrowType(Qt::NoArrow);
	button->setToolButtonStyle(Qt::ToolButtonIconOnly);
	button->setIconSize(QSize(side, side));
	button->setStyleSheet("QToolButton { border: none; background: transparent; padding: 0px; }");
}

void set_fold(QToolButton *button, bool open)
{
	button->setIcon(fold_icon(button, open));
}

} // namespace overlay
