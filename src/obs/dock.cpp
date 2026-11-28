/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "dock.hpp"

#include <QClipboard>
#include <QDesktopServices>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QMetaObject>
#include <QPushButton>
#include <QStackedLayout>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

#include <obs-module.h>
#include <plugin-support.h>

#include "../vendor/browser-panel.hpp"

namespace overlay {

namespace {

const int KNOWN_PANEL_VERSION = 3; // obs-browser OBS 32.0.4 и 33.0.1: `BROWSER_PANEL_VERSION`
const int POLL_MS = 100;
const int POLL_LIMIT = 300; // 30 с: CEF не поднялся — панель Qt

QString word(const char *key)
{
	return QString::fromUtf8(obs_module_text(key));
}

QLabel *plain_label(QWidget *parent)
{
	QLabel *label = new QLabel(parent);

	label->setTextFormat(Qt::PlainText);
	label->setWordWrap(true);

	return label;
}

void open_in_browser(const std::string &url)
{
	QDesktopServices::openUrl(QUrl(QString::fromStdString(url)));
}

} // namespace

int panel_version()
{
	return obs_browser_qcef_version();
}

DockPanel::DockPanel(QWidget *parent, DockActions given) : QWidget(parent), actions(std::move(given))
{
	QVBoxLayout *layout = new QVBoxLayout(this);

	layout->setContentsMargins(0, 0, 0, 0);

	link_line = plain_label(this);
	link_line->hide();
	layout->addWidget(link_line);

	QHBoxLayout *also_row = new QHBoxLayout();
	targets_button = new QPushButton(word("Targets.Button"), this);
	targets_button->hide();

	also_line = plain_label(this);
	also_line->hide();
	also_row->addWidget(also_line, 1);
	also_row->addWidget(targets_button);
	layout->addLayout(also_row);

	connect(targets_button, &QPushButton::clicked, this, [this] {
		if (actions.targets) {
			actions.targets();
		}
	});

	QHBoxLayout *update_row = new QHBoxLayout();

	update_line = plain_label(this);
	update_line->hide();
	update_button = new QPushButton(word("Dock.UpdateOpen"), this);
	update_button->hide();
	update_row->addWidget(update_line, 1);
	update_row->addWidget(update_button);
	layout->addLayout(update_row);

	connect(update_button, &QPushButton::clicked, this, [this] { open_in_browser(update_url); });

	pages = new QStackedLayout();
	layout->addLayout(pages, 1);

	build_pair_page();
	build_fallback_page();

	browser_page = new QWidget(this);
	browser_page->setLayout(new QVBoxLayout());
	browser_page->layout()->setContentsMargins(0, 0, 0, 0);
	pages->addWidget(browser_page);

	show_unpaired(nullptr);
}

void DockPanel::post(std::function<void()> work)
{
	QPointer<DockPanel> guard(this);

	QMetaObject::invokeMethod(
		this,
		[guard, work = std::move(work)] {
			if (guard != nullptr) {
				work();
			}
		},
		Qt::QueuedConnection);
}

void DockPanel::build_pair_page()
{
	pair_page = new QWidget(this);

	QVBoxLayout *layout = new QVBoxLayout(pair_page);

	pair_note = plain_label(pair_page);
	pair_code = plain_label(pair_page);
	pair_code->setAlignment(Qt::AlignCenter);
	pair_code->setTextInteractionFlags(Qt::TextSelectableByMouse);

	QFont big = pair_code->font();

	big.setPointSize(big.pointSize() * 2);
	big.setBold(true);
	pair_code->setFont(big);

	pair_button = new QPushButton(word("Pair.Button"), pair_page);
	reopen_button = new QPushButton(word("Pair.Reopen"), pair_page);
	copy_link_button = new QPushButton(word("Pair.CopyLink"), pair_page);
	cancel_button = new QPushButton(word("Pair.Cancel"), pair_page);

	layout->addWidget(pair_note);
	layout->addWidget(pair_code);
	layout->addWidget(pair_button);
	layout->addWidget(reopen_button);
	layout->addWidget(copy_link_button);
	layout->addWidget(cancel_button);
	layout->addStretch(1);

	connect(pair_button, &QPushButton::clicked, this, [this] { actions.pair(); });
	connect(reopen_button, &QPushButton::clicked, this, [this] { open_in_browser(pair_url); });
	connect(copy_link_button, &QPushButton::clicked, this,
		[this] { QGuiApplication::clipboard()->setText(QString::fromStdString(pair_url)); });
	connect(cancel_button, &QPushButton::clicked, this, [this] { actions.cancel(); });

	pages->addWidget(pair_page);
}

void DockPanel::build_fallback_page()
{
	fallback_page = new QWidget(this);

	QVBoxLayout *layout = new QVBoxLayout(fallback_page);
	QLabel *note = plain_label(fallback_page);
	QPushButton *open_button = new QPushButton(word("Fallback.Open"), fallback_page);

	note->setText(word("Fallback.Note"));

	layout->addWidget(note);
	layout->addWidget(open_button);
	layout->addStretch(1);

	connect(open_button, &QPushButton::clicked, this, [this] { open_in_browser(dock_page.url()); });

	pages->addWidget(fallback_page);
}

void DockPanel::show_unpaired(const char *note_key)
{
	if (browser != nullptr) {
		browser->closeBrowser();
		delete browser;
		browser = nullptr;
	}

	dock_page.revoke();
	pair_url.clear();
	link_line->hide();

	pair_note->setText(note_key == nullptr ? word("Pair.Intro") : word(note_key));
	pair_code->hide();
	pair_button->show();
	reopen_button->hide();
	copy_link_button->hide();
	cancel_button->hide();

	pages->setCurrentWidget(pair_page);
}

void DockPanel::show_pending(const std::string &code, const std::string &page_url)
{
	pair_url = page_url;

	pair_note->setText(word("Pair.ConfirmInBrowser"));
	pair_code->setText(QString::fromStdString(shown_code(code)));
	pair_code->hide();
	pair_button->hide();
	reopen_button->show();
	copy_link_button->show();
	cancel_button->show();

	pages->setCurrentWidget(pair_page);
	open_in_browser(page_url);
}

void DockPanel::reveal_code()
{
	pair_note->setText(word("Pair.TypeCode"));
	pair_code->show();
}

void DockPanel::show_waiting(const char *note_key)
{
	pair_note->setText(word(note_key));
	pair_code->hide();
	pair_button->hide();
	reopen_button->hide();
	copy_link_button->hide();
	cancel_button->hide();

	pages->setCurrentWidget(pair_page);
}

void DockPanel::adopt_native(QWidget *panel)
{
	native_page = panel;
	pages->addWidget(panel);
}

void DockPanel::show_native()
{
	if (native_page == nullptr || pages->currentWidget() == native_page) {
		return;
	}

	if (browser != nullptr) {
		browser->closeBrowser();
		delete browser;
		browser = nullptr;
	}

	dock_page.revoke();
	link_line->hide();
	pages->setCurrentWidget(native_page);
}

void DockPanel::show_dock(const std::string &url)
{
	if (!dock_page.take(url)) {
		return;
	}

	if (browser != nullptr) {
		browser->setURL(url);

		return;
	}

	start_browser();
}

/*
 * start_browser — поднять браузерную панель, если её версию мы знаем.
 *
 * Заметки:
 * - `init_browser` запускает CEF и отвечает ложью, пока он не поднялся: это не отказ. Готовность
 *   спрашивает таймер, интерфейс OBS не замирает, а панель Qt — только после 30 с без CEF.
 */
void DockPanel::start_browser()
{
	if (browser_timer != nullptr) {
		return;
	}

	if (cef == nullptr && panel_version() == KNOWN_PANEL_VERSION) {
		cef = obs_browser_init_panel();
	}

	if (cef == nullptr) {
		use_fallback();

		return;
	}

	cef->init_browser();

	browser_waits = 0;
	browser_timer = new QTimer(this);

	connect(browser_timer, &QTimer::timeout, this, [this] { poll_browser(); });

	browser_timer->start(POLL_MS);
	poll_browser();
}

void DockPanel::poll_browser()
{
	browser_waits++;

	if (cef->initialized()) {
		browser_timer->stop();
		browser_timer->deleteLater();
		browser_timer = nullptr;
		make_browser();

		return;
	}

	if (browser_waits >= POLL_LIMIT) {
		browser_timer->stop();
		browser_timer->deleteLater();
		browser_timer = nullptr;
		use_fallback();
	}
}

void DockPanel::make_browser()
{
	if (dock_page.url().empty()) {
		return;
	}

	browser = cef->create_widget(browser_page, dock_page.url(), nullptr);

	if (browser == nullptr) {
		use_fallback();

		return;
	}

	browser_page->layout()->addWidget(browser);
	pages->setCurrentWidget(browser_page);
}

void DockPanel::use_fallback()
{
	obs_log(LOG_WARNING, "the browser panel is unavailable: the dock offers the browser");

	pages->setCurrentWidget(fallback_page);
}

void DockPanel::show_link(LinkState state)
{
	if (state == LinkState::Connected) {
		link_line->hide();

		if (dock_page.url().empty()) {
			pair_note->setText(word("Pair.Waiting"));
		}

		return;
	}

	link_line->setText(word(state == LinkState::Replaced ? "Link.Replaced" : "Link.Lost"));
	link_line->setVisible(native_page == nullptr || pages->currentWidget() != native_page);
}

void DockPanel::show_targets(bool shown)
{
	targets_button->setVisible(shown);
}

void DockPanel::show_also(const std::string &line)
{
	also_line->setText(word("Multistream.Also").arg(QString::fromStdString(line)));
	also_line->setVisible(!line.empty());
}

void DockPanel::show_update(const Update *update)
{
	if (update == nullptr) {
		update_line->hide();
		update_button->hide();

		return;
	}

	update_url = update->url;
	update_line->setText(word("Dock.Update").arg(QString::fromStdString(update->version)));
	update_line->show();
	update_button->show();
}

void DockPanel::shut()
{
	if (browser_timer != nullptr) {
		browser_timer->stop();
	}

	if (browser != nullptr) {
		browser->closeBrowser();
	}
}

} // namespace overlay
