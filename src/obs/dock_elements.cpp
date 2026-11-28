/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "dock_elements.hpp"

#include <QCheckBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QProgressBar>
#include <QSlider>
#include <QStyle>
#include <QTimer>
#include <QVBoxLayout>

#include "../core/dock_time.hpp"
#include "dock_switch.hpp"
#include "../core/level.hpp"
#include "dock_fit_layout.hpp"
#include "dock_lists.hpp"

namespace overlay {

namespace {

const char *const DOT = "\xE2\x97\x8F"; // ●
const char *const LIVE_WORD = "LIVE";   // знак эфира, как в веб-доке: не переводится

QLabel *plain_label(QWidget *parent)
{
	QLabel *label = new QLabel(parent);

	label->setTextFormat(Qt::PlainText);
	label->setWordWrap(true);

	return label;
}

void set_text(QLabel *label, const QString &text)
{
	if (label->text() != text) {
		label->setText(text);
	}
}

/* dot_color — цвет точки связи: зелёная, серая или красная, одна на обе темы. */
QString dot_color(dock::Mark mark)
{
	if (mark == dock::Mark::Up) {
		return "#22C55E";
	}

	return mark == dock::Mark::Down ? "#EF4444" : "#71717A";
}

/* dot_text — точка цветом связи и имя цветом текста: строка `status` веб-дока. */
QString dot_text(const dock::LinkMark &mark)
{
	return "<span style='color:" + dot_color(mark.state) + "'>" + QString::fromUtf8(DOT) + "</span>&nbsp;" +
	       plain(mark.name).toHtmlEscaped();
}

/*
 * StatusWidget — элемент `status`: LIVE с аптаймом и связи точками.
 *
 * Заметки:
 * - Аптайм считается от `since` по часам сервера (`DockLive.server_now`), не по часам стены OBS.
 * - Связи, которым не хватает места, переносятся на следующую строку (`FlowRow`).
 */
class StatusWidget : public ElementWidget {
public:
	explicit StatusWidget(QWidget *parent) : ElementWidget(parent), row(new FlowRow(this))
	{
		row->setContentsMargins(0, 0, 0, 0);
		live = plain_label(this);
		live->setObjectName("dock-live");
		live->setWordWrap(false);
		row->addWidget(live);
	}

	void show_element(const dock::Element &element) override
	{
		since = element.live_since;
		set_class(live, since.has_value() ? "text-danger" : "text-muted");

		for (QLabel *link : links) {
			link->deleteLater();
		}

		links.clear();

		for (const dock::LinkMark &mark : element.links) {
			QLabel *link = plain_label(this);

			link->setWordWrap(false);
			link->setTextFormat(Qt::RichText);
			link->setText(dot_text(mark));
			link->setToolTip(plain(mark.name));
			row->addWidget(link);
			links.push_back(link);
		}
	}

	void refresh(const DockLive &state) override
	{
		QString uptime = since.has_value() ? QString(" ") + plain(dock::uptime_text(*since, state.server_now))
						   : "";

		set_text(live, QString(LIVE_WORD) + uptime);
	}

private:
	FlowRow *row;
	QLabel *live = nullptr;
	std::vector<QLabel *> links;
	std::optional<long long> since;
};

/* AlarmWidget — элемент `alarm`: строка тревоги, со временем от `since`, если оно есть. */
class AlarmWidget : public ElementWidget {
public:
	explicit AlarmWidget(QWidget *parent) : ElementWidget(parent), label(plain_label(this))
	{
		QVBoxLayout *layout = new QVBoxLayout(this);

		layout->setContentsMargins(0, 0, 0, 0);
		layout->addWidget(label);
	}

	void show_element(const dock::Element &element) override
	{
		line.text = element.since.has_value() ? element.text + " \xC2\xB7 {t}" : element.text;
		line.since = element.since;
		set_class(label, element.tone == dock::Tone::Warn ? "text-warning" : "text-danger");
	}

	void refresh(const DockLive &live) override { set_text(label, plain(dock::line_text(line, live.server_now))); }

private:
	QLabel *label;
	dock::Line line;
};

/* TextWidget — элемент `text`: строки со своим оттенком и часами `{t}`. */
class TextWidget : public ElementWidget {
public:
	explicit TextWidget(QWidget *parent) : ElementWidget(parent), layout(new QVBoxLayout(this))
	{
		layout->setContentsMargins(0, 0, 0, 0);
	}

	void show_element(const dock::Element &element) override
	{
		lines = element.lines;

		while (labels.size() < lines.size()) {
			labels.push_back(plain_label(this));
			layout->addWidget(labels.back());
		}

		while (labels.size() > lines.size()) {
			labels.back()->deleteLater();
			labels.pop_back();
		}

		for (size_t i = 0; i < lines.size(); i++) {
			set_class(labels[i], tone_class(lines[i].tone));
		}
	}

	void refresh(const DockLive &live) override
	{
		for (size_t i = 0; i < lines.size(); i++) {
			set_text(labels[i], plain(dock::line_text(lines[i], live.server_now)));
		}
	}

private:
	QVBoxLayout *layout;
	std::vector<QLabel *> labels;
	std::vector<dock::Line> lines;
};

/*
 * ToggleWidget — элемент `toggle`.
 *
 * Заметки:
 * - Щелчок не переключает флажок: он остаётся по виду до ответа сервера и нового вида. Свой
 *   переключатель плагина (`local: "cues"`) переключается сразу и на сервер не уходит.
 */
class ToggleWidget : public ElementWidget {
public:
	ToggleWidget(QWidget *parent, const DockInput &input) : ElementWidget(parent), box(new SwitchCheck(this))
	{
		QVBoxLayout *layout = new QVBoxLayout(this);

		layout->setContentsMargins(0, 0, 0, 0);
		layout->addWidget(box);

		QObject::connect(box, &QCheckBox::clicked, this, [this, input](bool checked) {
			if (!local) {
				box->setChecked(served);
			}

			input.toggle(id, checked, local);
		});
	}

	void show_element(const dock::Element &element) override
	{
		id = element.id;
		served = element.on;
		local = element.local_cues;
		disabled = element.disabled;
		box->show_label(plain(dock::button_text(element.label)), plain(element.label));
		box->setChecked(local ? box->isChecked() : served);
	}

	void refresh(const DockLive &live) override
	{
		box->setEnabled(!disabled && (local || !live.locked(id)));

		if (local && box->isChecked() != live.cues) {
			box->setChecked(live.cues);
		}
	}

private:
	SwitchCheck *box;
	std::string id;
	bool served = false;
	bool local = false;
	bool disabled = false;
};

/* SliderWidget — элемент `slider`: уходит после 150 мс тишины; новый вид не двигает тянущийся. */
class SliderWidget : public ElementWidget {
public:
	SliderWidget(QWidget *parent, const DockInput &input)
		: ElementWidget(parent),
		  label(plain_label(this)),
		  slider(new QSlider(Qt::Horizontal, this)),
		  timer(new QTimer(this))
	{
		QVBoxLayout *layout = new QVBoxLayout(this);

		layout->setContentsMargins(0, 0, 0, 0);
		layout->addWidget(label);
		layout->addWidget(slider);
		slider->setRange(0, 100);
		timer->setSingleShot(true);

		QObject::connect(slider, &QSlider::valueChanged, this, [this](int value) {
			send.move(value, Clock::now());
			timer->start(static_cast<int>(dock::SLIDER_QUIET.count()));
		});
		QObject::connect(timer, &QTimer::timeout, this, [this, input] {
			std::optional<int> value = send.due(Clock::now());

			if (value.has_value()) {
				input.slide(id, *value);
			}
		});
	}

	void show_element(const dock::Element &element) override
	{
		id = element.id;
		set_text(label, plain(element.label));

		if (send.waiting() || slider->isSliderDown()) {
			return;
		}

		QSignalBlocker quiet(slider);

		slider->setValue(static_cast<int>(element.value.value_or(0)));
	}

	void refresh(const DockLive &live) override { slider->setEnabled(!live.locked(id) || slider->isSliderDown()); }

private:
	QLabel *label;
	QSlider *slider;
	QTimer *timer;
	dock::SliderSend send;
	std::string id;
};

/*
 * MeterWidget — элемент `meter`: полоса уровня микрофона из своего измерителя плагина, без трафика.
 *
 * Заметки:
 * - Полоса спрашивает уровень раз в 40 мс (`LEVEL_PERIOD`, такт измерителя) и только пока видна:
 *   скрытый или свёрнутый док не тратит ни такта.
 */
class MeterWidget : public ElementWidget {
public:
	MeterWidget(QWidget *parent, const DockInput &input)
		: ElementWidget(parent),
		  label(plain_label(this)),
		  bar(new QProgressBar(this)),
		  timer(new QTimer(this)),
		  level(input.mic_level)
	{
		QVBoxLayout *layout = new QVBoxLayout(this);

		layout->setContentsMargins(0, 0, 0, 0);
		layout->addWidget(label);
		layout->addWidget(bar);
		bar->setRange(0, BAR_TOP);
		bar->setTextVisible(false);
		bar->setValue(0);
		timer->setInterval(static_cast<int>(LEVEL_PERIOD.count()));

		QObject::connect(timer, &QTimer::timeout, this, [this] {
			int value = bar_of(level ? level() : 0.0f);

			if (bar->value() != value) {
				bar->setValue(value);
			}
		});
	}

	void show_element(const dock::Element &element) override { set_text(label, plain(element.label)); }

protected:
	void showEvent(QShowEvent *event) override
	{
		timer->start();
		ElementWidget::showEvent(event);
	}

	void hideEvent(QHideEvent *event) override
	{
		timer->stop();
		ElementWidget::hideEvent(event);
	}

private:
	QLabel *label;
	QProgressBar *bar;
	QTimer *timer;
	std::function<float()> level;
};

} // namespace

QString plain(const std::string &text)
{
	return QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size()));
}

QString tone_class(dock::Tone tone)
{
	switch (tone) {
	case dock::Tone::Muted:
		return "text-muted";
	case dock::Tone::Good:
		return "text-success";
	case dock::Tone::Warn:
		return "text-warning";
	case dock::Tone::Bad:
	case dock::Tone::Danger:
		return "text-danger";
	case dock::Tone::Plain:
		break;
	}

	return "";
}

void set_class(QWidget *widget, const QString &name)
{
	if (widget->property("class").toString() == name) {
		return;
	}

	widget->setProperty("class", name);
	widget->style()->unpolish(widget);
	widget->style()->polish(widget);
}

NumberBox::NumberBox(QWidget *parent) : ElementWidget(parent)
{
	QHBoxLayout *row = new QHBoxLayout(this);

	label = plain_label(this);
	edit = new QLineEdit(this);
	edit->setObjectName("dock-number");
	unit = plain_label(this);
	row->setContentsMargins(0, 0, 0, 0);
	row->addWidget(label);
	row->addWidget(edit);
	row->addWidget(unit);
	row->addStretch(1);

	QObject::connect(edit, &QLineEdit::textEdited, this, [this](const QString &text) {
		dock::NumberText read = dock::read_number(text.toStdString(), range);

		field.edit(read.value);
		set_class(edit, read.fits ? "" : "text-danger");
	});
}

void NumberBox::show_element(const dock::Element &element)
{
	range = {element.min, element.max};
	field.serve(element.value);
	set_text(label, plain(element.label));
	set_text(unit, plain(element.unit));
	label->setVisible(!element.label.empty());
	unit->setVisible(!element.unit.empty());
	edit->setPlaceholderText(plain(element.placeholder));

	if (field.edited() || edit->hasFocus()) {
		return;
	}

	std::optional<long long> shown = field.shown();

	edit->setText(shown.has_value() ? QString::number(*shown) : "");
	set_class(edit, "");
}

dock::NumberText NumberBox::current() const
{
	return dock::read_number(edit->text().toStdString(), range);
}

void NumberBox::sent()
{
	field.sent();
}

ElementWidget *make_element(const dock::Element &element, QWidget *parent, const DockInput &input)
{
	switch (element.kind) {
	case dock::Kind::Status:
		return new StatusWidget(parent);
	case dock::Kind::Alarm:
		return new AlarmWidget(parent);
	case dock::Kind::Text:
		return new TextWidget(parent);
	case dock::Kind::Buttons:
		return make_buttons(parent, input);
	case dock::Kind::Toggle:
		return new ToggleWidget(parent, input);
	case dock::Kind::Number:
		return new NumberBox(parent);
	case dock::Kind::Slider:
		return new SliderWidget(parent, input);
	case dock::Kind::List:
		return make_list(parent, input);
	case dock::Kind::Cards:
		return make_cards(parent, input);
	case dock::Kind::Meter:
		return new MeterWidget(parent, input);
	}

	return new TextWidget(parent);
}

} // namespace overlay
