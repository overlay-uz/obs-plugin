/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "dock_fit_layout.hpp"

#include <QWidget>

#include "../core/dock_fit.hpp"

namespace overlay {

namespace {

const int DEFAULT_GAP = 6; // раскладка без своего зазора и без стиля — как у Yami

int gap_of(const QLayout &layout)
{
	return layout.spacing() >= 0 ? layout.spacing() : DEFAULT_GAP;
}

QLayoutItem *item_at(const std::vector<QLayoutItem *> &items, int index)
{
	return index >= 0 && index < static_cast<int>(items.size()) ? items[static_cast<size_t>(index)] : nullptr;
}

QLayoutItem *take_at(std::vector<QLayoutItem *> &items, int index)
{
	QLayoutItem *item = item_at(items, index);

	if (item != nullptr) {
		items.erase(items.begin() + index);
	}

	return item;
}

void delete_items(std::vector<QLayoutItem *> &items)
{
	for (QLayoutItem *item : items) {
		delete item;
	}

	items.clear();
}

} // namespace

FitGrid::~FitGrid()
{
	delete_items(items);
}

void FitGrid::set_declared(int columns)
{
	declared = std::max(1, columns);
	invalidate();
}

void FitGrid::put(const std::vector<QWidget *> &widgets)
{
	delete_items(items);

	for (QWidget *widget : widgets) {
		addWidget(widget);
	}

	invalidate();
}

QLayoutItem *FitGrid::itemAt(int index) const
{
	return item_at(items, index);
}

QLayoutItem *FitGrid::takeAt(int index)
{
	return take_at(items, index);
}

int FitGrid::gap() const
{
	return gap_of(*this);
}

int FitGrid::widest() const
{
	int width = 0;

	for (QLayoutItem *item : items) {
		width = std::max(width, item->sizeHint().width());
	}

	return width;
}

int FitGrid::row_height() const
{
	int height = 0;

	for (QLayoutItem *item : items) {
		height = std::max(height, item->sizeHint().height());
	}

	return height;
}

int FitGrid::columns_for(int width) const
{
	dock::FitInput input;

	input.width = width;
	input.declared = std::min(declared, std::max(1, count()));
	input.widest = widest();
	input.gap = gap();
	input.count = count();

	return dock::fit_columns(input);
}

QSize FitGrid::sizeHint() const
{
	int columns = std::min(declared, std::max(1, count()));
	int rows = dock::rows_for(count(), columns);

	return QSize(columns * widest() + (columns - 1) * gap(), rows * row_height() + std::max(0, rows - 1) * gap());
}

QSize FitGrid::minimumSize() const
{
	int width = 0;

	for (QLayoutItem *item : items) {
		width = std::max(width, item->minimumSize().width());
	}

	return QSize(width, row_height());
}

int FitGrid::heightForWidth(int width) const
{
	int rows = dock::rows_for(count(), columns_for(width));

	return rows * row_height() + std::max(0, rows - 1) * gap();
}

void FitGrid::setGeometry(const QRect &rect)
{
	QLayout::setGeometry(rect);

	int columns = columns_for(rect.width());
	int cell = std::max(0, (rect.width() - (columns - 1) * gap()) / columns);
	int height = row_height();

	for (size_t i = 0; i < items.size(); i++) {
		int column = static_cast<int>(i) % columns;
		int row = static_cast<int>(i) / columns;
		QRect place(rect.x() + column * (cell + gap()), rect.y() + row * (height + gap()), cell, height);

		items[i]->setGeometry(place);
	}
}

FlowRow::~FlowRow()
{
	delete_items(items);
}

QLayoutItem *FlowRow::itemAt(int index) const
{
	return item_at(items, index);
}

QLayoutItem *FlowRow::takeAt(int index)
{
	return take_at(items, index);
}

int FlowRow::gap() const
{
	return gap_of(*this);
}

QSize FlowRow::sizeHint() const
{
	int width = 0;
	int height = 0;

	for (QLayoutItem *item : items) {
		width += item->sizeHint().width() + (width > 0 ? gap() : 0);
		height = std::max(height, item->sizeHint().height());
	}

	return QSize(width, height);
}

QSize FlowRow::minimumSize() const
{
	int width = 0;
	int height = 0;

	for (QLayoutItem *item : items) {
		width = std::max(width, item->minimumSize().width());
		height = std::max(height, item->sizeHint().height());
	}

	return QSize(width, height);
}

int FlowRow::heightForWidth(int width) const
{
	return place(QRect(0, 0, width, 0), false);
}

void FlowRow::setGeometry(const QRect &rect)
{
	QLayout::setGeometry(rect);
	place(rect, true);
}

/* place — строки частей по ядру (`flow_lines`); `move` ставит части, ответ — высота всех строк. */
int FlowRow::place(const QRect &rect, bool move) const
{
	dock::FlowInput input;

	input.width = rect.width();
	input.gap = gap();

	for (QLayoutItem *item : items) {
		input.widths.push_back(item->sizeHint().width());
	}

	std::vector<int> lines = dock::flow_lines(input);
	int line_height = sizeHint().height();
	int x = rect.x();
	int last = 0;

	for (size_t i = 0; i < items.size(); i++) {
		x = i == 0 || lines[i] != lines[i - 1] ? rect.x() : x;

		QRect spot(x, rect.y() + lines[i] * (line_height + gap()), input.widths[i], line_height);

		if (move) {
			items[i]->setGeometry(spot);
		}

		x += input.widths[i] + gap();
		last = lines[i];
	}

	return items.empty() ? 0 : (last + 1) * line_height + last * gap();
}

} // namespace overlay
