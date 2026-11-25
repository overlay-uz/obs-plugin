/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <algorithm>
#include <vector>

#include <QAbstractButton>
#include <QCheckBox>
#include <QLayout>
#include <QPushButton>
#include <QResizeEvent>

namespace overlay {

/*
 * Раскладки родного дока для узкой колонки: сетка кнопок, которая теряет колонки, и строка, которая
 * переносится. Сколько колонок и где перенос, решает ядро (`dock_fit`).
 *
 * Заметки:
 * - Без Q_OBJECT: `QLayout` и кнопки нужны только со своими виртуальными методами.
 * - Наименьшая ширина раскладки — ширина одной части, а не всех: так док не шире своей колонки.
 *
 * Подробно: книга overlay.uz о плагине «Родной док»
 */

const int ELIDED_MIN_WIDTH = 48; // кнопка уже этого не сжимается: на ней остаётся хоть «Пр…»

/* FitGrid — сетка кнопок: колонок столько, сколько помещается, но не больше, чем просит вид. */
class FitGrid : public QLayout {
public:
	explicit FitGrid(QWidget *parent = nullptr) : QLayout(parent) {}
	~FitGrid() override;

	/* set_declared — колонки вида; пересчёт при следующей раскладке. */
	void set_declared(int columns);

	/* put — кнопки по порядку: прежние части уходят из раскладки, виджеты не удаляются. */
	void put(const std::vector<QWidget *> &widgets);

	void addItem(QLayoutItem *item) override { items.push_back(item); }
	int count() const override { return static_cast<int>(items.size()); }
	QLayoutItem *itemAt(int index) const override;
	QLayoutItem *takeAt(int index) override;
	QSize sizeHint() const override;
	QSize minimumSize() const override;
	bool hasHeightForWidth() const override { return true; }
	int heightForWidth(int width) const override;
	void setGeometry(const QRect &rect) override;

private:
	int gap() const;
	int widest() const;
	int row_height() const;
	int columns_for(int width) const;

	std::vector<QLayoutItem *> items;
	int declared = 1;
};

/* FlowRow — части в строку с переносом: связи статуса не раздвигают док. */
class FlowRow : public QLayout {
public:
	explicit FlowRow(QWidget *parent = nullptr) : QLayout(parent) {}
	~FlowRow() override;

	void addItem(QLayoutItem *item) override { items.push_back(item); }
	int count() const override { return static_cast<int>(items.size()); }
	QLayoutItem *itemAt(int index) const override;
	QLayoutItem *takeAt(int index) override;
	QSize sizeHint() const override;
	QSize minimumSize() const override;
	bool hasHeightForWidth() const override { return true; }
	int heightForWidth(int width) const override;
	void setGeometry(const QRect &rect) override;

private:
	int gap() const;
	int place(const QRect &rect, bool move) const;

	std::vector<QLayoutItem *> items;
};

/*
 * Elided — кнопка или флажок, чья подпись сокращается с «…», когда места мало, и целиком видна в
 * подсказке.
 *
 * Заметки:
 * - `sizeHint` — по полной подписи: по нему сетка выбирает колонки; `minimumSizeHint` мал, и док
 *   не раздвигается подписью.
 */
template<typename Base> class Elided : public Base {
public:
	using Base::Base;

	/* show_label — полная подпись (уже с удвоенным `&`) и её же текст для подсказки. */
	void show_label(const QString &label, const QString &tip)
	{
		if (label == full) {
			return;
		}

		full = label;
		hint_tip = tip;
		Base::setText(full);
		hint = Base::sizeHint();
		fit();
		this->updateGeometry();
	}

	QSize sizeHint() const override { return hint.isValid() ? hint : Base::sizeHint(); }

	QSize minimumSizeHint() const override
	{
		QSize base = Base::minimumSizeHint();

		return QSize(std::min(base.width(), ELIDED_MIN_WIDTH), base.height());
	}

protected:
	void resizeEvent(QResizeEvent *event) override
	{
		Base::resizeEvent(event);
		fit();
	}

private:
	void fit()
	{
		int chrome = std::max(0, hint.width() - this->fontMetrics().horizontalAdvance(full));
		int room = std::max(0, this->width() - chrome);
		QString shown = this->width() >= hint.width()
					? full
					: this->fontMetrics().elidedText(full, Qt::ElideRight, room);

		if (shown != Base::text()) {
			Base::setText(shown);
		}

		this->setToolTip(shown == full ? QString() : hint_tip);
	}

	QString full;
	QString hint_tip;
	QSize hint;
};

using ElidedButton = Elided<QPushButton>;
using ElidedCheck = Elided<QCheckBox>;

} // namespace overlay
