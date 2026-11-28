/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "streams_section.hpp"

#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QStyle>
#include <QToolButton>
#include <QVBoxLayout>

#include <obs-module.h>

#include "fold_arrow.hpp"

namespace overlay {

namespace {

QString word(const char *key)
{
	return QString::fromUtf8(obs_module_text(key));
}

/* restyle — класс темы OBS для строки: беда — `text-danger`, иначе ничего. */
void restyle(QLabel *label, bool trouble)
{
	label->setProperty("class", trouble ? "text-danger" : "");
	label->style()->unpolish(label);
	label->style()->polish(label);
}

} // namespace

StreamsSection::StreamsSection(QWidget *parent, std::function<void()> settings) : QWidget(parent)
{
	QVBoxLayout *layout = new QVBoxLayout(this);
	QHBoxLayout *top = new QHBoxLayout();
	QLabel *title = new QLabel(word("Streams.Title"), this);
	QPushButton *button = new QPushButton(word("Streams.Settings"), this);

	arrow = new QToolButton(this);
	style_fold_button(arrow);
	title->setStyleSheet("font-weight: bold;");
	top->addWidget(arrow);
	top->addWidget(title, 1);
	layout->addLayout(top);

	body = new QWidget(this);
	rows = new QVBoxLayout(body);
	rows->setContentsMargins(0, 0, 0, 0);
	rows->addWidget(button);
	layout->addWidget(body);

	connect(arrow, &QToolButton::clicked, this, [this] { fold(!open); });
	connect(button, &QPushButton::clicked, this, [settings] {
		if (settings) {
			settings();
		}
	});

	fold(true);
}

void StreamsSection::show_lines(const std::vector<SectionLine> &lines)
{
	while (labels.size() > lines.size()) {
		delete labels.back();
		labels.pop_back();
	}

	while (labels.size() < lines.size()) {
		QLabel *label = new QLabel(body);

		label->setTextFormat(Qt::PlainText);
		label->setWordWrap(true);
		rows->insertWidget(static_cast<int>(labels.size()), label);
		labels.push_back(label);
	}

	for (size_t i = 0; i < lines.size(); i++) {
		labels[i]->setText(QString::fromStdString(lines[i].text));
		restyle(labels[i], lines[i].trouble);
	}
}

void StreamsSection::fold(bool now_open)
{
	open = now_open;
	body->setVisible(open);
	set_fold(arrow, open);
}

} // namespace overlay
