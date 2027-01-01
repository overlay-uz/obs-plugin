/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "targets_window.hpp"

#include "secret.hpp"
#include "target_form.hpp"

#include <algorithm>
#include <optional>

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

/* dual_note_key — строка под двойным форматом: эфир, холст ставится, почему нельзя, ждёт перезапуска или цена. */
const char *dual_note_key(const DualLine &line)
{
	if (line.on_air) {
		return "Targets.DualOnAir";
	}

	if (line.asked) {
		return "Targets.DualSetting";
	}

	if (!line.available && !line.service_ok) {
		return "Targets.DualUnavailable";
	}

	return line.restart ? "Targets.DualRestart" : "Targets.DualCost";
}

/* target_line — строка цели в списке: площадка или хост, холст, подпись и `••••` с подсказкой. */
QString target_line(const local::StoredTarget &target)
{
	QString place = QString::fromStdString(stream::shown_name(local::target_of(target, "")));
	QString canvas = target.canvas == stream::Canvas::Vertical ? QStringLiteral("9:16") : QStringLiteral("16:9");
	QString name = target.name.empty() ? QString() : QStringLiteral(" · ") + QString::fromStdString(target.name);

	return place + " " + canvas + name + " · " + QString::fromUtf8(DOTS) + QString::fromStdString(target.hint);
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

	if (local::waits_for_pro(row.live)) {
		second << word("Targets.InPro");
	}

	if (row.live.picture != youtube::Picture::None) {
		second << word(row.live.picture == youtube::Picture::Own ? "Targets.PictureOn"
									 : "Targets.PictureFallback");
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
	form.own_picture = target.own_picture;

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
	void saved(const SaveAnswer &answer);
	void tell(QMessageBox::Icon icon, const std::string &key);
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

		if (local::held(row.live)) {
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
	std::optional<local::StoredTarget> current; // своя копия: `shown` собирают заново и под открытой формой
	local::TargetForm form;

	if (!adding && chosen) {
		current = shown[static_cast<size_t>(index)];
	}

	FormContext context = {current ? &*current : nullptr, actions.main(), actions.twitch_servers(),
			       actions.picture()};

	if ((!adding && !current) || actions.on_air() || !ask_form(this, context, form)) {
		return;
	}

	SaveAnswer answer = actions.save(current ? current->id : "", form);

	wipe(form.key);
	saved(answer);
}

/* saved — ответ на правку: отказ — предупреждением, заметка «в Pro» — сразу, поверх уже серой строки. */
void Window::saved(const SaveAnswer &answer)
{
	refresh();

	if (!answer.refusal.empty()) {
		tell(QMessageBox::Warning, answer.refusal);
	} else if (!answer.note.empty()) {
		tell(QMessageBox::Information, answer.note);
	}
}

/*
 * tell — сообщение поверх окна целей: показывается, никого не держит и удаляется само, когда его закрыли.
 *
 * Заметки:
 * - Не `QMessageBox::warning` и её соседи: те держат сообщение на стеке, пока крутится их `exec`, и OBS, удаляя окно
 *   целей вместе с детьми, освободила бы память стека.
 */
void Window::tell(QMessageBox::Icon icon, const std::string &key)
{
	QMessageBox *box = new QMessageBox(icon, word("Targets.Title"), word(key.c_str()), QMessageBox::Ok, this);

	box->setAttribute(Qt::WA_DeleteOnClose);
	box->open();
}

void Window::toggled(QListWidgetItem *item)
{
	int index = list->row(item);

	if (refreshing || index < 0 || static_cast<size_t>(index) >= shown.size() || actions.on_air()) {
		return;
	}

	local::TargetForm form = form_of(shown[static_cast<size_t>(index)]);

	form.enabled = item->checkState() == Qt::Checked;

	SaveAnswer answer = actions.save(shown[static_cast<size_t>(index)].id, form);

	QTimer::singleShot(0, this, [this, answer] { saved(answer); });
}

void Window::dual_toggled(bool on)
{
	saved({actions.set_dual(on), ""});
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
