/* SPDX-License-Identifier: GPL-2.0-or-later */

#include <QActionGroup>
#include <QDesktopServices>
#include <QDockWidget>
#include <QHBoxLayout>
#include <QLabel>
#include <QMainWindow>
#include <QMenu>
#include <QPushButton>
#include <QUrl>

#include <obs-module.h>

#include "../core/preview_fit.hpp"
#include "../core/room_links.hpp"
#include "../core/vertical.hpp"
#include "canvas_dock.hpp"

namespace overlay {

namespace {

const int HINT_MARGIN = 6; // поля строки «Настроить» в точках Qt

/* ZoneChoice — пункт меню зон: выбор и его слова (ключ перевода или имя площадки). */
struct ZoneChoice {
	zones::Pick pick;
	const char *key; // ключ перевода; пусто — имя площадки, оно не переводится
	const char *name;
};

const ZoneChoice ZONE_CHOICES[] = {
	{zones::Pick::Off, "Preview.ZonesOff", nullptr},  {zones::Pick::All, "Preview.ZonesAll", nullptr},
	{zones::Pick::TikTok, nullptr, "TikTok"},         {zones::Pick::Shorts, nullptr, "YouTube Shorts"},
	{zones::Pick::Reels, nullptr, "Instagram Reels"},
};

QString text_of(const char *key)
{
	return QString::fromUtf8(obs_module_text(key));
}

} // namespace

/* make_hint — строка над картинкой: «Камера и игра не выбраны» и кнопка в «Раскладки» панели; скрыта. */
QWidget *CanvasDock::make_hint(QWidget *parent)
{
	QWidget *bar = new QWidget(parent);
	QHBoxLayout *row = new QHBoxLayout(bar);
	QLabel *words = new QLabel(text_of("Preview.NoFeeds"), bar);
	QPushButton *button = new QPushButton(text_of("Preview.Setup"), bar);

	words->setWordWrap(true);
	row->setContentsMargins(HINT_MARGIN, HINT_MARGIN / 2, HINT_MARGIN, HINT_MARGIN / 2);
	row->addWidget(words, 1);
	row->addWidget(button);
	bar->setVisible(false);
	QObject::connect(button, &QPushButton::clicked, bar, [this] { open_layouts(); });
	hint = bar;

	return bar;
}

/* listen_menu — правый щелчок по виджету дока открывает меню дока. */
void CanvasDock::listen_menu(QWidget *widget)
{
	widget->setContextMenuPolicy(Qt::CustomContextMenu);
	QObject::connect(widget, &QWidget::customContextMenuRequested, widget,
			 [this, widget](const QPoint &at) { menu(widget->mapToGlobal(at)); });
}

/*
 * menu — меню дока 9:16: «Подогнать ширину» и «Зоны площадок» с выбором; `where` — точка экрана.
 *
 * Заметки:
 * - Как у превью OBS, всё лишнее — в меню правого щелчка: на самой картинке нет ни кнопки, ни рамки.
 * - Меню живёт в куче и удаляется само, без своего `exec`: закрытый флаг комнаты убирает док вместе с открытым меню.
 */
void CanvasDock::menu(const QPoint &where)
{
	if (panel == nullptr || store == nullptr) {
		return;
	}

	QMenu *popup = new QMenu(panel);
	QAction *fit_action = popup->addAction(text_of("Preview.Fit"));
	QMenu *zones_menu = popup->addMenu(text_of("Preview.Zones"));
	QActionGroup *group = new QActionGroup(zones_menu);
	zones::Pick current = store->config().preview_zones;

	QObject::connect(fit_action, &QAction::triggered, panel, [this] { fit(); });

	for (const ZoneChoice &choice : ZONE_CHOICES) {
		QString label = choice.key != nullptr ? text_of(choice.key) : QString::fromUtf8(choice.name);
		QAction *action = zones_menu->addAction(label);
		zones::Pick pick = choice.pick;

		action->setCheckable(true);
		action->setChecked(pick == current);
		group->addAction(action);
		QObject::connect(action, &QAction::triggered, panel, [this, pick] { pick_zones(pick); });
	}

	popup->setAttribute(Qt::WA_DeleteOnClose);
	popup->popup(where);
}

/* pick_zones — зоны над картинкой со следующего кадра, и выбор — в `config.json`. */
void CanvasDock::pick_zones(zones::Pick pick)
{
	if (display != nullptr) {
		display->set_zones(pick);
	}

	store->save_docks([pick](Config &changed) { changed.preview_zones = pick; });
}

/*
 * fit — ширина дока, при которой картинка 9:16 заполняет его высоту без полос (`preview::fitted_dock_width`).
 *
 * Заметки:
 * - Зовётся только при первом показе и из меню: ширину, что стример задал сам, док не трогает.
 */
void CanvasDock::fit()
{
	QDockWidget *dock = panel != nullptr ? qobject_cast<QDockWidget *>(panel->parentWidget()) : nullptr;
	QMainWindow *main = qobject_cast<QMainWindow *>(static_cast<QWidget *>(obs_frontend_get_main_window()));
	preview::DockFit sizes;

	if (dock == nullptr || main == nullptr) {
		return;
	}

	sizes.canvas = {vertical::WIDTH, vertical::HEIGHT};
	sizes.dock_width = dock->width();
	sizes.panel_width = panel->width();
	sizes.panel_height = panel->height();
	sizes.above_height = hint != nullptr && hint->isVisible() ? hint->height() : 0;

	int width = preview::fitted_dock_width(sizes);

	if (dock->isFloating()) {
		dock->resize(width, dock->height());
	} else {
		main->resizeDocks({dock}, {width}, Qt::Horizontal);
	}
}

/* open_layouts — «Раскладки» панели на вертикали в браузере; кривой адрес сервера — ничего. */
void CanvasDock::open_layouts()
{
	std::string url = store != nullptr ? dashboard_url(store->config().server, DashboardPage::VerticalLayouts) : "";

	if (!url.empty()) {
		QDesktopServices::openUrl(QUrl(QString::fromStdString(url)));
	}
}

} // namespace overlay
