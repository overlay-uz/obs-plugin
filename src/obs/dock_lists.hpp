/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <QPointer>

#include <vector>

#include "dock_elements.hpp"
#include "dock_fit_layout.hpp"

namespace overlay {

/*
 * ButtonSet — кнопки вида в одной сетке: та же кнопка по id переживает новый вид.
 *
 * Заметки:
 * - Нажатие читает кнопку текущего вида по id, а не ту, что была при создании: `arg` мог смениться.
 * - Сетка (`FitGrid`) берёт колонок сколько помещается, а подпись, которой мало и одной, сокращается.
 */
class ButtonSet {
public:
	/* ButtonSet — `columns` колонок в `grid`, нажатия — в `input`. */
	ButtonSet(FitGrid *grid, DockInput input);

	/* ~ButtonSet — кнопки, которые ещё не удалены, больше сюда не зовут. */
	~ButtonSet();

	ButtonSet(const ButtonSet &) = delete;
	ButtonSet &operator=(const ButtonSet &) = delete;

	/* show_buttons — кнопки нового вида. */
	void show_buttons(const std::vector<dock::Button> &buttons, int columns);

	/* refresh — запертые и взведённые кнопки. */
	void refresh(const DockLive &live);

private:
	struct Pressable {
		dock::Button button;
		QPointer<ElidedButton> widget;
	};

	ElidedButton *make(const dock::Button &button);

	FitGrid *grid;
	DockInput input;
	std::vector<Pressable> items;
};

/* make_buttons — элемент `buttons`. */
ElementWidget *make_buttons(QWidget *parent, const DockInput &input);

/* make_list — элемент `list`. */
ElementWidget *make_list(QWidget *parent, const DockInput &input);

/* make_cards — элемент `cards`. */
ElementWidget *make_cards(QWidget *parent, const DockInput &input);

} // namespace overlay
