/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "dock_panel.hpp"

#include <QHBoxLayout>
#include <QLabel>
#include <QScrollArea>
#include <QStackedLayout>
#include <QToolButton>
#include <QVBoxLayout>

#include "../core/dock_look.hpp"

namespace overlay {

namespace {

QLabel *plain_label(QWidget *parent)
{
	QLabel *label = new QLabel(parent);

	label->setTextFormat(Qt::PlainText);
	label->setWordWrap(true);

	return label;
}

/* Part — шапка или тело секции: виджеты элементов по id в своём столбце. */
struct Part {
	QVBoxLayout *column = nullptr;
	std::map<std::string, ElementWidget *> widgets;
};

/* PartInput — элементы части нового вида и что с каждым делать. */
struct PartInput {
	const std::vector<dock::Element> &elements;
	const std::vector<dock::ElementPlan> &plans;
};

} // namespace

/*
 * SectionBox — секция дока: заголовок со стрелкой, шапка (видна и в свёрнутой), тело и строка
 * ошибки.
 *
 * Заметки:
 * - Свёрнута ли секция, помнит плагин (`FoldMemory`); `open` вида — только умолчание.
 */
class SectionBox : public QWidget {
public:
	SectionBox(QWidget *parent, const DockInput &given, const FoldMemory &memory)
		: QWidget(parent),
		  input(given),
		  folds(memory)
	{
		QVBoxLayout *layout = new QVBoxLayout(this);
		QHBoxLayout *top = new QHBoxLayout();

		arrow = new QToolButton(this);
		arrow->setAutoRaise(true);
		// Место нажатия — прежнее: меньше становится только сама стрелка.
		arrow->setMinimumSize(arrow->sizeHint());
		const int side = dock::fold_arrow_size(arrow->fontMetrics().height());
		arrow->setIconSize(QSize(side, side));
		title = plain_label(this);
		title->setWordWrap(true);
		// Класс темы `text-heading` в OBS — заголовок страницы (2,5 базы в Yami): только жирность.
		title->setStyleSheet("font-weight: bold;");
		summary = plain_label(this);
		set_class(summary, "text-muted");
		top->addWidget(arrow);
		top->addWidget(title);
		top->addWidget(summary, 1);
		layout->addLayout(top);

		head.column = new QVBoxLayout();
		layout->addLayout(head.column);
		body_box = new QWidget(this);
		body.column = new QVBoxLayout(body_box);
		body.column->setContentsMargins(0, 0, 0, 0);
		layout->addWidget(body_box);
		upgrade = plain_label(this);
		set_class(upgrade, "text-muted");
		upgrade->setText(input.word("Native.UpdatePlugin"));
		layout->addWidget(upgrade);
		error = plain_label(this);
		set_class(error, "text-danger");
		error->hide();
		layout->addWidget(error);

		QObject::connect(arrow, &QToolButton::clicked, this, [this] {
			fold(!open);
			folds.remember(id, open);
		});
	}

	void show_section(const dock::Section &section, const dock::SectionPlan &plan)
	{
		id = section.id;
		title->setText(plain(section.title));
		summary->setText(plain(section.summary));
		upgrade->setVisible(section.unknown > 0);

		for (const std::string &gone : plan.removed) {
			drop(head, gone);
			drop(body, gone);
		}

		apply(head, body, {section.head, plan.head});
		apply(body, head, {section.body, plan.body});

		if (plan.change == dock::Change::Add) {
			fold(folds.open(id).value_or(section.open));
		}
	}

	void refresh(const DockLive &live)
	{
		for (Part *part : {&head, &body}) {
			for (auto &entry : part->widgets) {
				entry.second->refresh(live);
			}
		}
	}

	void show_error(const QString &text)
	{
		error->setText(text);
		error->setVisible(!text.isEmpty());
	}

	NumberBox *number(const std::string &element) const
	{
		for (const Part *part : {&head, &body}) {
			auto found = part->widgets.find(element);

			if (found != part->widgets.end()) {
				return dynamic_cast<NumberBox *>(found->second);
			}
		}

		return nullptr;
	}

private:
	void fold(bool now_open)
	{
		open = now_open;
		body_box->setVisible(open);
		summary->setVisible(!open);
		arrow->setArrowType(open ? Qt::DownArrow : Qt::RightArrow);
	}

	static void drop(Part &part, const std::string &element)
	{
		auto found = part.widgets.find(element);

		if (found == part.widgets.end()) {
			return;
		}

		part.column->removeWidget(found->second);
		found->second->deleteLater();
		part.widgets.erase(found);
	}

	/* apply — элементы одной части по плану; виджет ищется по id, а не берётся на веру. */
	void apply(Part &part, Part &other, const PartInput &given)
	{
		for (size_t i = 0; i < given.elements.size(); i++) {
			const dock::Element &element = given.elements[i];

			drop(other, element.id);

			auto found = part.widgets.find(element.id);
			dock::Change change = dock::widget_change(given.plans[i].change, found != part.widgets.end());

			if (change == dock::Change::Replace) {
				drop(part, element.id);
			}

			if (change == dock::Change::Add || change == dock::Change::Replace) {
				part.widgets[element.id] = make_element(element, this, input);
			}

			ElementWidget *widget = part.widgets.at(element.id);

			if (change != dock::Change::Keep) {
				widget->show_element(element);
			}

			if (part.column->indexOf(widget) != static_cast<int>(i)) {
				part.column->removeWidget(widget);
				part.column->insertWidget(static_cast<int>(i), widget);
			}
		}
	}

	DockInput input;
	FoldMemory folds;
	std::string id;
	bool open = true;
	QToolButton *arrow = nullptr;
	QLabel *title = nullptr;
	QLabel *summary = nullptr;
	QWidget *body_box = nullptr;
	QLabel *upgrade = nullptr;
	QLabel *error = nullptr;
	Part head;
	Part body;
};

ViewPanel::ViewPanel(QWidget *parent, DockInput given, FoldMemory memory)
	: QWidget(parent),
	  input(std::move(given)),
	  folds(std::move(memory))
{
	QVBoxLayout *layout = new QVBoxLayout(this);

	layout->setContentsMargins(0, 0, 0, 0);
	alarm = plain_label(this);
	set_class(alarm, "text-danger");
	alarm->hide();
	layout->addWidget(alarm);

	pages = new QStackedLayout();
	layout->addLayout(pages, 1);

	note = plain_label(this);
	note->setAlignment(Qt::AlignTop | Qt::AlignLeft);
	pages->addWidget(note);

	QScrollArea *scroll = new QScrollArea(this);

	scroll->setWidgetResizable(true);
	scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	scroll->setFrameShape(QFrame::NoFrame);
	content = new QWidget(scroll);
	column = new QVBoxLayout(content);
	column->addStretch(1);
	scroll->setWidget(content);
	pages->addWidget(scroll);

	show_note("Native.Unpaired");
}

void ViewPanel::show_note(const char *key)
{
	clear();
	note->setText(input.word(key));
	pages->setCurrentWidget(note);
}

void ViewPanel::show_dock(const dock::Dock &dock, const dock::DockPlan &plan)
{
	for (const std::string &gone : plan.removed) {
		auto found = sections.find(gone);

		if (found != sections.end()) {
			found->second->deleteLater();
			sections.erase(found);
		}
	}

	for (size_t i = 0; i < dock.sections.size(); i++) {
		const dock::Section &section = dock.sections[i];
		auto found = sections.find(section.id);
		SectionBox *box = found != sections.end() ? found->second : new SectionBox(content, input, folds);

		sections[section.id] = box;
		box->show_section(section, plan.sections[i]);
	}

	order(dock);
	pages->setCurrentIndex(1);
}

void ViewPanel::order(const dock::Dock &dock)
{
	for (size_t i = 0; i < dock.sections.size(); i++) {
		SectionBox *box = sections[dock.sections[i].id];

		if (column->indexOf(box) != static_cast<int>(i)) {
			column->removeWidget(box);
			column->insertWidget(static_cast<int>(i), box);
		}
	}
}

void ViewPanel::refresh(const DockLive &live)
{
	for (auto &entry : sections) {
		entry.second->refresh(live);
	}
}

void ViewPanel::show_alarm(const QString &text)
{
	alarm->setText(text);
	alarm->setVisible(!text.isEmpty());
	content->setEnabled(text.isEmpty());
}

void ViewPanel::show_error(const std::string &section, const QString &text)
{
	auto found = sections.find(section);

	if (found != sections.end()) {
		found->second->show_error(text);
	}
}

NumberBox *ViewPanel::number(const std::string &id) const
{
	for (const auto &entry : sections) {
		NumberBox *box = entry.second->number(id);

		if (box != nullptr) {
			return box;
		}
	}

	return nullptr;
}

void ViewPanel::clear()
{
	for (auto &entry : sections) {
		column->removeWidget(entry.second);
		entry.second->deleteLater();
	}

	sections.clear();
}

} // namespace overlay
