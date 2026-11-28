/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "dock_lists.hpp"

#include <algorithm>

#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

#include "../core/dock_look.hpp"

namespace overlay {

namespace {

const char *const DOT = "\xE2\x97\x8F"; // ●

/* look_class — класс темы OBS для вида кнопки; выключенной — никакого, её рисует `:disabled` темы. */
QString look_class(dock::Look look)
{
	switch (look) {
	case dock::Look::Danger:
		return "text-danger";
	case dock::Look::Primary:
		return "button-primary";
	case dock::Look::Plain:
		break;
	}

	return "";
}

QString dot_class(dock::Mark mark)
{
	if (mark == dock::Mark::Up) {
		return "text-success";
	}

	return mark == dock::Mark::Down ? "text-danger" : "text-muted";
}

QLabel *plain_label(QWidget *parent, const std::string &text)
{
	QLabel *label = new QLabel(parent);

	label->setTextFormat(Qt::PlainText);
	label->setWordWrap(true);
	label->setText(plain(text));

	return label;
}

void clear_layout(QLayout *layout)
{
	while (QLayoutItem *item = layout->takeAt(0)) {
		if (item->widget() != nullptr) {
			item->widget()->deleteLater();
		}

		if (item->layout() != nullptr) {
			clear_layout(item->layout());
		}

		delete item;
	}
}

/* ButtonsWidget — элемент `buttons`: сетка в 1..4 колонки. */
class ButtonsWidget : public ElementWidget {
public:
	ButtonsWidget(QWidget *parent, const DockInput &input)
		: ElementWidget(parent),
		  grid(new FitGrid(this)),
		  buttons(grid, input)
	{
		grid->setContentsMargins(0, 0, 0, 0);
	}

	void show_element(const dock::Element &element) override
	{
		buttons.show_buttons(element.buttons, element.columns);
	}

	void refresh(const DockLive &live) override { buttons.refresh(live); }

private:
	FitGrid *grid;
	ButtonSet buttons;
};

/*
 * ListWidget — элемент `list`: строки с точкой, именем, заметкой и кнопкой.
 *
 * Заметки:
 * - Изменённый список рисует строки заново: в них нет ни фокуса, ни правки.
 * - Колонки вида — наибольшие: в узком доке список ложится в одну (`FitGrid`).
 */
class ListWidget : public ElementWidget {
public:
	ListWidget(QWidget *parent, const DockInput &given)
		: ElementWidget(parent),
		  input(given),
		  grid(new FitGrid(this))
	{
		grid->setContentsMargins(0, 0, 0, 0);
	}

	void show_element(const dock::Element &element) override
	{
		std::vector<QWidget *> cells;

		clear_layout(grid);
		rows.clear();

		for (const dock::Row &row : element.rows) {
			cells.push_back(make_row(row));
		}

		grid->set_declared(element.columns);
		grid->put(cells);
	}

	void refresh(const DockLive &live) override
	{
		for (std::unique_ptr<ButtonSet> &set : rows) {
			set->refresh(live);
		}
	}

private:
	QWidget *make_row(const dock::Row &row)
	{
		QWidget *cell = new QWidget(this);
		QGridLayout *layout = new QGridLayout(cell);
		QLabel *dot = plain_label(cell, DOT);
		QLabel *name = plain_label(cell, row.name);

		layout->setContentsMargins(0, 0, 0, 0);
		set_class(dot, dot_class(row.dot));
		set_class(name, tone_class(row.tone));
		layout->addWidget(dot, 0, 0);
		layout->addWidget(name, 0, 1);
		layout->setColumnStretch(1, 1);

		if (!row.note.empty()) {
			QLabel *note = plain_label(cell, row.note);

			set_class(note, "text-muted");
			layout->addWidget(note, 0, 2);
		}

		if (row.button.has_value()) {
			FitGrid *button_grid = new FitGrid();

			layout->addLayout(button_grid, 0, 3);
			rows.push_back(std::make_unique<ButtonSet>(button_grid, input));
			rows.back()->show_buttons({*row.button}, 1);
		}

		return cell;
	}

	DockInput input;
	FitGrid *grid;
	std::vector<std::unique_ptr<ButtonSet>> rows;
};

/* CardsWidget — элемент `cards`: донаты, ждущие решения, каждый со своими кнопками. */
class CardsWidget : public ElementWidget {
public:
	CardsWidget(QWidget *parent, const DockInput &given)
		: ElementWidget(parent),
		  input(given),
		  layout(new QVBoxLayout(this))
	{
		layout->setContentsMargins(0, 0, 0, 0);
	}

	void show_element(const dock::Element &element) override
	{
		all = element.cards;
		rebuild();
	}

	void refresh(const DockLive &live) override
	{
		for (std::unique_ptr<ButtonSet> &set : cards) {
			set->refresh(live);
		}
	}

private:
	/* rebuild — первые карточки по очереди и строка «ещё N», раскрытые — все и «свернуть». */
	void rebuild()
	{
		int waiting = static_cast<int>(all.size());
		int shown = dock::cards_shown(waiting, expanded);

		clear_layout(layout);
		cards.clear();

		for (int i = 0; i < shown; i++) {
			add_card(all[static_cast<size_t>(i)]);
		}

		if (waiting > dock::CARDS_AT_ONCE) {
			add_more(waiting - shown);
		}
	}

	/* add_more — плоская кнопка под карточками: раскрыть остальные или свернуть их. */
	void add_more(int hidden)
	{
		QPushButton *more = new QPushButton(this);

		more->setObjectName("dock-more");
		more->setFlat(true);
		more->setText(hidden > 0 ? input.word("Native.MoreCards").arg(hidden)
					 : input.word("Native.FewerCards"));
		layout->addWidget(more);

		QObject::connect(more, &QPushButton::clicked, this, [this] {
			expanded = !expanded;
			QMetaObject::invokeMethod(this, [this] { rebuild(); }, Qt::QueuedConnection);
		});
	}

	void add_card(const dock::Card &card)
	{
		QFrame *frame = new QFrame(this);
		QVBoxLayout *column = new QVBoxLayout(frame);
		QHBoxLayout *top = new QHBoxLayout();
		QLabel *title = plain_label(frame, card.title);
		QLabel *amount = plain_label(frame, card.amount);
		FitGrid *button_grid = new FitGrid();

		frame->setFrameShape(QFrame::StyledPanel);
		frame->setObjectName("dock-card");
		title->setObjectName("dock-card-title");
		amount->setObjectName("dock-card-amount");
		top->addWidget(title, 1);
		top->addWidget(amount);
		column->addLayout(top);

		if (!card.source.empty()) {
			QLabel *source = plain_label(frame, card.source);

			set_class(source, "text-muted");
			column->addWidget(source);
		}

		if (!card.text.empty()) {
			column->addWidget(plain_label(frame, card.text));
		}

		column->addLayout(button_grid);
		cards.push_back(std::make_unique<ButtonSet>(button_grid, input));
		cards.back()->show_buttons(card.buttons, static_cast<int>(std::max<size_t>(1, card.buttons.size())));
		layout->addWidget(frame);
	}

	DockInput input;
	QVBoxLayout *layout;
	std::vector<std::unique_ptr<ButtonSet>> cards;
	std::vector<dock::Card> all;
	bool expanded = false; // стример раскрыл всех ждущих
};

} // namespace

ButtonSet::ButtonSet(FitGrid *given_grid, DockInput given_input) : grid(given_grid), input(std::move(given_input)) {}

ButtonSet::~ButtonSet()
{
	for (Pressable &item : items) {
		if (item.widget != nullptr) {
			QObject::disconnect(item.widget, nullptr, nullptr, nullptr);
		}
	}
}

ElidedButton *ButtonSet::make(const dock::Button &button)
{
	ElidedButton *widget = new ElidedButton(grid->parentWidget());
	std::string id = button.id;

	QObject::connect(widget, &QPushButton::clicked, widget, [this, id] {
		auto found = std::find_if(items.begin(), items.end(),
					  [&id](const Pressable &item) { return item.button.id == id; });

		if (found != items.end()) {
			input.press(found->button);
		}
	});

	return widget;
}

void ButtonSet::show_buttons(const std::vector<dock::Button> &buttons, int columns)
{
	std::vector<Pressable> next;

	for (const dock::Button &button : buttons) {
		auto found = std::find_if(items.begin(), items.end(),
					  [&button](const Pressable &item) { return item.button.id == button.id; });
		ElidedButton *widget = found != items.end() && found->widget != nullptr ? found->widget.data()
											: make(button);

		widget->show_label(plain(dock::button_text(button.label)), plain(button.label));
		next.push_back({button, widget});
	}

	for (Pressable &item : items) {
		bool kept = std::any_of(next.begin(), next.end(),
					[&item](const Pressable &other) { return other.widget == item.widget; });

		if (!kept && item.widget != nullptr) {
			item.widget->deleteLater();
		}
	}

	items = next;

	std::vector<QWidget *> widgets;

	for (const Pressable &item : items) {
		widgets.push_back(item.widget);
	}

	grid->set_declared(dock::grid_columns(columns));
	grid->put(widgets);
}

void ButtonSet::refresh(const DockLive &live)
{
	for (Pressable &item : items) {
		if (item.widget == nullptr) {
			continue;
		}

		bool armed = live.armed(item.button.id);
		QString tip = armed ? input.word("Native.Confirm") : plain(item.button.label);
		QString label = armed ? tip : plain(dock::button_text(item.button.label));

		dock::ButtonState state;

		item.widget->setEnabled(!item.button.disabled && !live.locked(item.button.id));
		state.tone = item.button.tone;
		state.active = item.button.active;
		state.armed = armed;
		state.enabled = item.widget->isEnabled();
		set_class(item.widget, look_class(dock::button_look(state)));

		item.widget->show_label(label, tip);
	}
}

ElementWidget *make_buttons(QWidget *parent, const DockInput &input)
{
	return new ButtonsWidget(parent, input);
}

ElementWidget *make_list(QWidget *parent, const DockInput &input)
{
	return new ListWidget(parent, input);
}

ElementWidget *make_cards(QWidget *parent, const DockInput &input)
{
	return new CardsWidget(parent, input);
}

} // namespace overlay
