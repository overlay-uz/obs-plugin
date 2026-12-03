/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "targets_window.hpp"

#include "secret.hpp"

#include <algorithm>

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QStringList>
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

/* dual_note_key — строка под двойным форматом: эфир, холст ставится, цена или почему нельзя. */
const char *dual_note_key(const DualLine &line)
{
	if (line.on_air) {
		return "Targets.DualOnAir";
	}

	if (line.asked) {
		return "Targets.DualSetting";
	}

	return line.available || line.service_ok ? "Targets.DualCost" : "Targets.DualUnavailable";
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
	QString place = QString::fromStdString(stream::shown_name(local::target_of(target, "")));
	QString canvas = target.canvas == stream::Canvas::Vertical ? QStringLiteral("9:16") : QStringLiteral("16:9");
	QString name = target.name.empty() ? QString() : QStringLiteral(" · ") + QString::fromStdString(target.name);

	return place + " " + canvas + name + " · " + QString::fromUtf8(DOTS) + QString::fromStdString(target.hint);
}

/* FormFields — поля окна правки цели. */
struct FormFields {
	QComboBox *server;
	QComboBox *platform;
	QLineEdit *name;
	QLineEdit *url;
	QLabel *url_note;
	QLineEdit *key;
	QComboBox *canvas;
	QCheckBox *enabled;
};

/* platform_label — площадка в списке окна правки. */
QString platform_label(stream::Platform platform)
{
	switch (platform) {
	case stream::Platform::YouTube:
		return word("Targets.YouTube");
	case stream::Platform::Twitch:
		return word("Targets.Twitch");
	case stream::Platform::Custom:
		break;
	}

	return word("Targets.Custom");
}

/* FormContext — что окно правки знает: правимая цель (у новой пусто) и основной эфир. */
struct FormContext {
	const local::StoredTarget *current;
	local::MainKind main;
	std::vector<stream::ServerItem> servers;
};

/*
 * follow_platform — строки окна по площадке: адрес с подсказкой — только у своей, сервер — только у Twitch, у Twitch —
 * только 16:9.
 *
 * Заметки:
 * - Прячется строка целиком (`setRowVisible`): у спрятанного поля оставалась бы его подпись.
 */
void follow_platform(QFormLayout *layout, const FormFields &fields)
{
	auto platform = static_cast<stream::Platform>(fields.platform->currentData().toInt());
	bool twitch = platform == stream::Platform::Twitch;
	bool custom = platform == stream::Platform::Custom;

	layout->setRowVisible(fields.url, custom);
	layout->setRowVisible(fields.url_note, custom);
	layout->setRowVisible(fields.server, twitch);

	if (twitch) {
		fields.canvas->setCurrentIndex(0);
	}

	fields.canvas->setEnabled(!twitch);
}

FormFields fields_of(QDialog *dialog, const FormContext &context)
{
	const local::StoredTarget *current = context.current;
	std::vector<stream::Platform> platforms = local::offered_platforms(context.main);
	bool listed = current == nullptr ||
		      std::find(platforms.begin(), platforms.end(), current->platform) != platforms.end();
	FormFields fields = {new QComboBox(dialog),
			     new QComboBox(dialog),
			     new QLineEdit(dialog),
			     new QLineEdit(dialog),
			     note_of(dialog, word("Targets.UrlNote")),
			     new QLineEdit(dialog),
			     new QComboBox(dialog),
			     new QCheckBox(word("Targets.Enabled"), dialog)};

	if (!listed) {
		platforms.insert(platforms.begin(), current->platform);
	}

	for (const stream::ServerItem &server : context.servers) {
		QString name = server.name.empty() ? word("Targets.ServerAuto") : QString::fromStdString(server.name);

		fields.server->addItem(name, QString::fromStdString(server.value));
	}

	for (stream::Platform platform : platforms) {
		fields.platform->addItem(platform_label(platform), static_cast<int>(platform));
	}

	fields.canvas->addItem(word("Targets.Main"));
	fields.canvas->addItem(word("Targets.Vertical"));
	fields.key->setEchoMode(QLineEdit::Password);
	fields.name->setPlaceholderText(word("Targets.NameHint"));
	fields.url->setPlaceholderText(word("Targets.UrlHint"));
	fields.enabled->setChecked(current == nullptr || current->enabled);

	if (current != nullptr) {
		fields.platform->setCurrentIndex(fields.platform->findData(static_cast<int>(current->platform)));
		fields.name->setText(QString::fromStdString(current->name));
		fields.url->setText(current->platform == stream::Platform::Custom ? QString::fromStdString(current->url)
										  : QString());
		fields.server->setCurrentIndex(
			std::max(0, fields.server->findData(QString::fromStdString(current->url))));
		fields.canvas->setCurrentIndex(current->canvas == stream::Canvas::Vertical ? 1 : 0);
		fields.key->setPlaceholderText(
			word("Targets.KeyKeep").arg(QString::fromUtf8(DOTS) + QString::fromStdString(current->hint)));
	}

	return fields;
}

const int FORM_WIDTH_CHARS = 68; // ширина окна правки в средних знаках шрифта: адрес сервера виден целиком

/* ask_form — окно правки цели; ложь — стример отменил. */
bool ask_form(QWidget *parent, const FormContext &context, local::TargetForm &form)
{
	const local::StoredTarget *current = context.current;
	QDialog dialog(parent);
	QFormLayout *layout = new QFormLayout(&dialog);
	FormFields fields = fields_of(&dialog, context);
	QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);

	dialog.setWindowTitle(current == nullptr ? word("Targets.Add") : word("Targets.Edit"));
	dialog.setMinimumWidth(dialog.fontMetrics().averageCharWidth() * FORM_WIDTH_CHARS);
	layout->addRow(word("Targets.Platform"), fields.platform);
	layout->addRow(word("Targets.Name"), fields.name);
	layout->addRow(word("Targets.Url"), fields.url);
	layout->addRow(QString(), fields.url_note);
	layout->addRow(word("Targets.Server"), fields.server);
	layout->addRow(word("Targets.Key"), fields.key);
	layout->addRow(word("Targets.Canvas"), fields.canvas);
	layout->addRow(fields.enabled);
	layout->addRow(buttons);
	follow_platform(layout, fields);
	QObject::connect(fields.platform, &QComboBox::currentIndexChanged, &dialog, [layout, fields, &dialog](int) {
		follow_platform(layout, fields);
		dialog.adjustSize();
	});
	QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
	QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

	if (dialog.exec() != QDialog::Accepted) {
		return false;
	}

	form.platform = static_cast<stream::Platform>(fields.platform->currentData().toInt());
	form.name = fields.name->text().trimmed().toStdString();
	bool twitch = form.platform == stream::Platform::Twitch;

	form.url = twitch ? fields.server->currentData().toString().toStdString()
			  : fields.url->text().trimmed().toStdString();
	QString key = fields.key->text().trimmed();

	form.key = key.toStdString();
	key.fill(QChar(u'\0'));
	key.clear();
	form.canvas = fields.canvas->currentIndex() == 1 ? stream::Canvas::Vertical : stream::Canvas::Main;
	form.enabled = fields.enabled->isChecked();
	fields.key->clear();

	return true;
}

/* live_line — жизнь цели в эфире: Мбит/с, переподключение или отказ; вне эфира — пусто. */
QString live_line(const local::Row &row, bool live)
{
	std::string state = local::wire_state(row.target, row.live);

	if (!live || state == "off" || state == "waiting") {
		return QString();
	}

	if (state == "live" && row.live.kbps >= 0) {
		return word("Streams.Mbps").arg(QString::fromStdString(local::mbps_text(row.live.kbps)));
	}

	const char *key = state == "reconnecting" ? "Streams.Reconnecting" : state == "failed" ? "Streams.Failed" : "";

	return *key == '\0' ? QString() : word(key);
}

/*
 * row_text — строка списка: цель, а под ней, второй строкой, основной ли это эфир и жизнь в эфире.
 *
 * Заметки:
 * - Вторая строка, а не хвост первой: в ширину окна по умолчанию хвост обрезался бы.
 */
QString row_text(const local::Row &row, bool is_main, bool live)
{
	QStringList second;
	QString life = live_line(row, live);

	if (is_main) {
		second << word("Targets.IsMain");
	}

	if (row.live.unlinked) {
		std::optional<stream::Platform> needed = needed_link(row.target.platform, row.target.url);

		second << word(needed == stream::Platform::Twitch ? "Targets.NeedsTwitch" : "Targets.NeedsYouTube");
	}

	if (!life.isEmpty()) {
		second << life;
	}

	QString first = target_line(row.target);

	return second.isEmpty() ? first : first + "\n" + second.join(QStringLiteral(" · "));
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

const int WIDTH_CHARS = 80;  // ширина окна по умолчанию в средних знаках шрифта: строка цели целиком
const int HEIGHT_LINES = 30; // высота по умолчанию в строках шрифта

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
	QLabel *locked = nullptr;
	QLabel *links_note = nullptr;
	QPushButton *connect_button = nullptr;
	std::vector<QPushButton *> editors;
	bool refreshing = false;
};

void Window::build()
{
	QVBoxLayout *layout = new QVBoxLayout(this);

	setWindowTitle(word("Targets.Title"));
	setAttribute(Qt::WA_DeleteOnClose);
	list = new QListWidget(this);
	list->setWordWrap(true);
	list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	list->setTextElideMode(Qt::ElideNone);
	hint = note_of(this, word("Targets.PairHint"));
	dual = new QCheckBox(word("Targets.Dual"), this);
	dual_note = note_of(this, word("Targets.DualCost"));

	layout->addWidget(note_of(this, word("Targets.Intro")));
	layout->addWidget(list, 1);
	locked = note_of(this, word("Targets.Locked"));
	layout->addWidget(locked);
	links_note = note_of(this, word("Targets.LinksNote"));
	connect_button = new QPushButton(word("Targets.Connect"), this);
	layout->addWidget(links_note);
	layout->addWidget(connect_button, 0, Qt::AlignLeft);
	connect(connect_button, &QPushButton::clicked, this, [this] { actions.connect(); });
	add_buttons(layout);
	layout->addWidget(hint);
	layout->addWidget(dual);
	layout->addWidget(dual_note);

	connect(list, &QListWidget::itemChanged, this, [this](QListWidgetItem *item) { toggled(item); });
	connect(dual, &QCheckBox::clicked, this, [this](bool on) { dual_toggled(on); });

	refresh();
	setSizeGripEnabled(true);
	resize(fontMetrics().averageCharWidth() * WIDTH_CHARS, fontMetrics().height() * HEIGHT_LINES);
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
	editors = {add, change, remove};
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

	bool live = actions.on_air();
	std::vector<local::Row> rows = actions.rows();

	refreshing = true;
	shown.clear();
	list->clear();
	locked->setVisible(live);

	for (QPushButton *button : editors) {
		button->setEnabled(!live);
	}

	local::MainKind main = actions.main();

	for (const local::Row &row : rows) {
		const local::StoredTarget &target = row.target;
		bool is_main = local::is_main_target(target, main);
		QListWidgetItem *item = new QListWidgetItem(row_text(row, is_main, live), list);

		shown.push_back(target);
		item->setFlags(live ? (item->flags() & ~Qt::ItemIsUserCheckable)
				    : (item->flags() | Qt::ItemIsUserCheckable));
		item->setCheckState(target.enabled ? Qt::Checked : Qt::Unchecked);

		if (is_main || row.live.unlinked) {
			item->setForeground(palette().color(QPalette::Disabled, QPalette::Text));
		}
	}

	RoomLinks links = actions.links();
	bool blocked = std::any_of(rows.begin(), rows.end(), [](const local::Row &row) { return row.live.unlinked; });
	bool asks_link = blocked || !links.youtube || !links.twitch;

	links_note->setVisible(asks_link);
	connect_button->setVisible(asks_link);
	hint->setVisible(local::youtube_vertical_alone(shown));
	dual->setVisible(line.shown);
	dual_note->setVisible(line.shown);
	dual->setChecked(line.on || line.own_enabled || line.asked);
	dual->setEnabled(!line.on_air && (line.available || line.own_enabled || line.service_ok));
	dual_note->setText(word(dual_note_key(line)));
	refreshing = false;
}

void Window::edit(bool adding)
{
	int index = list->currentRow();
	bool chosen = index >= 0 && static_cast<size_t>(index) < shown.size();
	const local::StoredTarget *current = adding || !chosen ? nullptr : &shown[static_cast<size_t>(index)];
	local::TargetForm form;

	FormContext context = {current, actions.main(), actions.twitch_servers()};

	if ((!adding && current == nullptr) || actions.on_air() || !ask_form(this, context, form)) {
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

	if (refreshing || index < 0 || static_cast<size_t>(index) >= shown.size() || actions.on_air()) {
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

void refresh_targets_window()
{
	QPointer<Window> &window = opened();

	if (window != nullptr) {
		window->refresh();
	}
}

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
