/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "targets_window.hpp"

#include "secret.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPointer>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>

#include <obs-frontend-api.h>
#include <obs-module.h>

namespace overlay {

namespace {

const char *const DOTS = "\xe2\x80\xa2\xe2\x80\xa2\xe2\x80\xa2\xe2\x80\xa2"; // четыре точки перед подсказкой ключа

QString word(const char *key)
{
	return QString::fromUtf8(obs_module_text(key));
}

QLabel *note_of(QWidget *parent, const QString &text)
{
	QLabel *label = new QLabel(text, parent);

	label->setWordWrap(true);
	label->setTextFormat(Qt::PlainText);

	return label;
}

/* target_line — строка цели в списке: площадка или хост, холст, подпись и `••••` с подсказкой. */
QString target_line(const local::StoredTarget &target)
{
	QString place = target.platform == stream::Platform::YouTube
				? QStringLiteral("YouTube")
				: QString::fromStdString(stream::host_of(target.url));
	QString canvas = target.canvas == stream::Canvas::Vertical ? QStringLiteral("9:16") : QStringLiteral("16:9");
	QString name = target.name.empty() ? QString() : QStringLiteral(" · ") + QString::fromStdString(target.name);

	return place + " " + canvas + name + " · " + QString::fromUtf8(DOTS) + QString::fromStdString(target.hint);
}

/* FormFields — поля окна правки цели. */
struct FormFields {
	QComboBox *platform;
	QLineEdit *name;
	QLineEdit *url;
	QLineEdit *key;
	QComboBox *canvas;
	QCheckBox *enabled;
};

FormFields fields_of(QDialog *dialog, const local::StoredTarget *current)
{
	FormFields fields = {new QComboBox(dialog), new QLineEdit(dialog),
			     new QLineEdit(dialog), new QLineEdit(dialog),
			     new QComboBox(dialog), new QCheckBox(word("Targets.Enabled"), dialog)};

	fields.platform->addItem(word("Targets.YouTube"));
	fields.platform->addItem(word("Targets.Custom"));
	fields.canvas->addItem(word("Targets.Main"));
	fields.canvas->addItem(word("Targets.Vertical"));
	fields.key->setEchoMode(QLineEdit::Password);
	fields.url->setPlaceholderText(QStringLiteral("rtmps://live.example/app"));
	fields.enabled->setChecked(current == nullptr || current->enabled);

	if (current != nullptr) {
		fields.platform->setCurrentIndex(current->platform == stream::Platform::Custom ? 1 : 0);
		fields.name->setText(QString::fromStdString(current->name));
		fields.url->setText(QString::fromStdString(current->url));
		fields.canvas->setCurrentIndex(current->canvas == stream::Canvas::Vertical ? 1 : 0);
		fields.key->setPlaceholderText(
			word("Targets.KeyKeep").arg(QString::fromUtf8(DOTS) + QString::fromStdString(current->hint)));
	}

	fields.url->setEnabled(fields.platform->currentIndex() == 1);
	QObject::connect(fields.platform, &QComboBox::currentIndexChanged, fields.url,
			 [url = fields.url](int index) { url->setEnabled(index == 1); });

	return fields;
}

/* ask_form — окно правки цели; ложь — стример отменил. */
bool ask_form(QWidget *parent, const local::StoredTarget *current, local::TargetForm &form)
{
	QDialog dialog(parent);
	QFormLayout *layout = new QFormLayout(&dialog);
	FormFields fields = fields_of(&dialog, current);
	QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);

	dialog.setWindowTitle(current == nullptr ? word("Targets.Add") : word("Targets.Edit"));
	layout->addRow(word("Targets.Platform"), fields.platform);
	layout->addRow(word("Targets.Name"), fields.name);
	layout->addRow(word("Targets.Url"), fields.url);
	layout->addRow(word("Targets.Key"), fields.key);
	layout->addRow(word("Targets.Canvas"), fields.canvas);
	layout->addRow(fields.enabled);
	layout->addRow(buttons);
	QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
	QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

	if (dialog.exec() != QDialog::Accepted) {
		return false;
	}

	form.platform = fields.platform->currentIndex() == 1 ? stream::Platform::Custom : stream::Platform::YouTube;
	form.name = fields.name->text().trimmed().toStdString();
	form.url = fields.url->text().trimmed().toStdString();
	QString key = fields.key->text().trimmed();

	form.key = key.toStdString();
	key.fill(QChar(u'\0'));
	key.clear();
	form.canvas = fields.canvas->currentIndex() == 1 ? stream::Canvas::Vertical : stream::Canvas::Main;
	form.enabled = fields.enabled->isChecked();
	fields.key->clear();

	return true;
}

/* form_of — цель как форма без ключа: правка только включателя ключ не трогает. */
local::TargetForm form_of(const local::StoredTarget &target)
{
	local::TargetForm form;

	form.platform = target.platform;
	form.name = target.name;
	form.url = target.url;
	form.canvas = target.canvas;
	form.enabled = target.enabled;

	return form;
}

/*
 * Window — само окно: список целей с включателями, кнопки и двойной формат.
 *
 * Заметки:
 * - Без Q_OBJECT и moc: кнопки — лямбдами, как в доке плагина.
 * - Список не пересобирается изнутри своего `itemChanged`: перерисовка откладывается на следующий круг.
 */
class Window : public QDialog {
public:
	Window(QWidget *parent, TargetsActions given) : QDialog(parent), actions(std::move(given)) { build(); }

	void refresh();

private:
	void build();
	void add_buttons(QVBoxLayout *layout);
	void edit(bool adding);
	void saved(const std::string &refusal);
	void toggled(QListWidgetItem *item);
	void dual_toggled(bool on);

	TargetsActions actions;
	std::vector<local::StoredTarget> shown;
	QListWidget *list = nullptr;
	QCheckBox *dual = nullptr;
	QLabel *dual_note = nullptr;
	QLabel *hint = nullptr;
	bool refreshing = false;
};

void Window::build()
{
	QVBoxLayout *layout = new QVBoxLayout(this);

	setWindowTitle(word("Targets.Title"));
	setAttribute(Qt::WA_DeleteOnClose);
	list = new QListWidget(this);
	hint = note_of(this, word("Targets.PairHint"));
	dual = new QCheckBox(word("Targets.Dual"), this);
	dual_note = note_of(this, word("Targets.DualCost"));

	layout->addWidget(note_of(this, word("Targets.Intro")));
	layout->addWidget(list, 1);
	add_buttons(layout);
	layout->addWidget(hint);
	layout->addWidget(dual);
	layout->addWidget(dual_note);

	connect(list, &QListWidget::itemChanged, this, [this](QListWidgetItem *item) { toggled(item); });
	connect(dual, &QCheckBox::clicked, this, [this](bool on) { dual_toggled(on); });

	refresh();
}

void Window::add_buttons(QVBoxLayout *layout)
{
	QHBoxLayout *row = new QHBoxLayout();
	QPushButton *add = new QPushButton(word("Targets.Add"), this);
	QPushButton *change = new QPushButton(word("Targets.Edit"), this);
	QPushButton *remove = new QPushButton(word("Targets.Delete"), this);

	row->addWidget(add);
	row->addWidget(change);
	row->addWidget(remove);
	row->addStretch(1);
	layout->addLayout(row);

	connect(add, &QPushButton::clicked, this, [this] { edit(true); });
	connect(change, &QPushButton::clicked, this, [this] { edit(false); });
	connect(remove, &QPushButton::clicked, this, [this] {
		int index = list->currentRow();
		bool chosen = index >= 0 && static_cast<size_t>(index) < shown.size();

		if (chosen) {
			actions.remove(shown[static_cast<size_t>(index)].id);
			refresh();
		}
	});
}

void Window::refresh()
{
	DualLine line = actions.dual();

	refreshing = true;
	shown = actions.list();
	list->clear();

	for (const local::StoredTarget &target : shown) {
		QListWidgetItem *item = new QListWidgetItem(target_line(target), list);

		item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
		item->setCheckState(target.enabled ? Qt::Checked : Qt::Unchecked);
	}

	hint->setVisible(local::youtube_vertical_alone(shown));
	dual->setVisible(line.shown);
	dual_note->setVisible(line.shown);
	dual->setChecked(line.on || line.own_enabled);
	dual->setEnabled(!line.on_air && (line.available || line.own_enabled));
	const char *note = line.available ? "Targets.DualCost" : "Targets.DualUnavailable";

	dual_note->setText(word(line.on_air ? "Targets.DualOnAir" : note));
	refreshing = false;
}

void Window::edit(bool adding)
{
	int index = list->currentRow();
	bool chosen = index >= 0 && static_cast<size_t>(index) < shown.size();
	const local::StoredTarget *current = adding || !chosen ? nullptr : &shown[static_cast<size_t>(index)];
	local::TargetForm form;

	if ((!adding && current == nullptr) || !ask_form(this, current, form)) {
		return;
	}

	std::string refusal = actions.save(current != nullptr ? current->id : "", form);

	wipe(form.key);
	saved(refusal);
}

void Window::saved(const std::string &refusal)
{
	if (!refusal.empty()) {
		QMessageBox::warning(this, word("Targets.Title"), word(refusal.c_str()));
	}

	refresh();
}

void Window::toggled(QListWidgetItem *item)
{
	int index = list->row(item);

	if (refreshing || index < 0 || static_cast<size_t>(index) >= shown.size()) {
		return;
	}

	local::TargetForm form = form_of(shown[static_cast<size_t>(index)]);

	form.enabled = item->checkState() == Qt::Checked;

	std::string refusal = actions.save(shown[static_cast<size_t>(index)].id, form);

	QTimer::singleShot(0, this, [this, refusal] { saved(refusal); });
}

void Window::dual_toggled(bool on)
{
	std::string refusal = actions.set_dual(on);

	if (!refusal.empty()) {
		QMessageBox::warning(this, word("Targets.Title"), word(refusal.c_str()));
	}

	refresh();
}

QPointer<Window> &opened()
{
	static QPointer<Window> window;

	return window;
}

} // namespace

void open_targets_window(TargetsActions actions)
{
	QPointer<Window> &window = opened();

	if (window == nullptr) {
		window = new Window(static_cast<QWidget *>(obs_frontend_get_main_window()), std::move(actions));
	}

	window->refresh();
	window->show();
	window->raise();
	window->activateWindow();
}

} // namespace overlay
