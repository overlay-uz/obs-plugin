/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <functional>
#include <optional>
#include <string>

#include <QWidget>

#include "../core/dock_input.hpp"
#include "../core/dock_view.hpp"

class QLabel;
class QLineEdit;

namespace overlay {

/* DockLive — что меняется между видами: запертые и взведённые кнопки и часы сервера. */
struct DockLive {
	std::function<bool(const std::string &id)> locked;
	std::function<bool(const std::string &id)> armed;
	long long server_now = 0;
	bool cues = true; // свой переключатель сигналов плагина
};

/* DockInput — что элемент отдаёт доку (нажатие, переключатель, ползунок) и откуда берёт свои слова. */
struct DockInput {
	std::function<QString(const char *key)> word;
	std::function<void(const dock::Button &button)> press;
	std::function<void(const std::string &id, bool on, bool local)> toggle;
	std::function<void(const std::string &id, int value)> slide;
	std::function<float()> mic_level; // уровень своего измерителя 0..1 для `meter`; пусто — 0
};

/*
 * ElementWidget — виджет одного элемента вида. Новый вид обновляет его на месте (`show_element`),
 * а запертые кнопки, взвод и часы — `refresh`.
 *
 * Заметки:
 * - Без Q_OBJECT: сигналы Qt идут в лямбды, как в `dock.cpp`.
 * - Текст — только `Qt::PlainText`, подпись кнопки — через `button_text`: вид не несёт разметки.
 *
 * Подробно: книга overlay.uz о плагине «Родной док»
 */
class ElementWidget : public QWidget {
public:
	explicit ElementWidget(QWidget *parent) : QWidget(parent) {}

	/* show_element — нарисовать элемент нового вида. */
	virtual void show_element(const dock::Element &element) = 0;

	/* refresh — запертые кнопки, взвод и часы без нового вида. */
	virtual void refresh(const DockLive &live) { (void)live; }
};

/*
 * NumberBox — поле `number`: своя правка держится до отправки.
 *
 * Заметки:
 * - Новый вид не пишет в поле, пока в нём фокус или своя правка (`NumberField`).
 */
class NumberBox : public ElementWidget {
public:
	explicit NumberBox(QWidget *parent);

	void show_element(const dock::Element &element) override;

	/* current — разобранный текст поля: годится ли и какое число. */
	dock::NumberText current() const;

	/* sent — кнопка отправила значение. */
	void sent();

private:
	dock::NumberField field;
	dock::NumberRange range;
	QLabel *label = nullptr;
	QLineEdit *edit = nullptr;
	QLabel *unit = nullptr;
};

/* make_element — виджет элемента его вида. */
ElementWidget *make_element(const dock::Element &element, QWidget *parent, const DockInput &input);

/* tone_class — класс темы OBS для оттенка: `text-danger`, `text-warning`, `text-success`, `text-muted`. */
QString tone_class(dock::Tone tone);

/* set_class — класс темы OBS у виджета; таблица стилей пересчитывается, только если он сменился. */
void set_class(QWidget *widget, const QString &name);

/* plain — QString из текста вида. */
QString plain(const std::string &text);

} // namespace overlay
