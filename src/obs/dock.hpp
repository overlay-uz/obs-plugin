/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <functional>
#include <string>

#include <QPointer>
#include <QWidget>

#include "../core/overlay.hpp"
#include "link.hpp"
#include "streams_section.hpp"

class QCefWidget;
class QLabel;
class QPushButton;
class QStackedLayout;
class QTimer;
struct QCef;

namespace overlay {

/* DockActions — что панель просит у плагина по нажатиям. */
struct DockActions {
	std::function<void()> pair;
	std::function<void()> cancel;
	std::function<void()> targets; // окно «overlay.uz · Площадки»
};

/*
 * DockPanel — док overlay.uz в OBS: до привязки — «Привязать», после — родной док, а у сервера без
 * него — страница веб-дока в браузерной панели (или кнопка «Открыть док», если панели нет).
 *
 * Заметки:
 * - Без Q_OBJECT и moc: кнопки — лямбдами, и заголовок obs-browser плагин только вызывает.
 * - Все методы — из потока интерфейса; другие потоки идут через `post`.
 * - Пока виден родной док, строки о связи здесь нет: его тревога своя и встаёт через 10 с.
 */
class DockPanel : public QWidget {
public:
	DockPanel(QWidget *parent, DockActions actions);

	/* post — выполнить в потоке интерфейса; панель уже закрыта — не выполнится. */
	void post(std::function<void()> work);

	/* show_unpaired — кнопка «Привязать» и строка о том, что было. */
	void show_unpaired(const char *note_key);

	/* show_pending — ждём подтверждения в браузере: браузер открывается, код остаётся скрытым. */
	void show_pending(const std::string &code, const std::string &page_url);

	/* reveal_code — сервер просит показать код: страницу открыли с другого адреса. */
	void reveal_code();

	/* show_waiting — идёт работа без кнопок: звонок серверу или ожидание адреса дока. */
	void show_waiting(const char *note_key);

	/* adopt_native — панель родного дока `live` становится одной из страниц. */
	void adopt_native(QWidget *panel);

	/* show_native — показать родной док; веб-страница закрывается. */
	void show_native();

	/* show_dock — страница дока по адресу `url`; тот же адрес страницу не трогает. */
	void show_dock(const std::string &url);

	/* show_link — строка о связи с сервером над страницей. */
	void show_link(LinkState state);

	/* show_update — строка об обновлении; `nullptr` — убрать. */
	void show_update(const Update *update);

	/* show_targets — секция «Мультистрим и вертикаль»: только в комнате с открытым `multistream`. */
	void show_targets(bool shown);

	/* show_streams — строки секции из выходов плагина; пусто — вне эфира. */
	void show_streams(const std::vector<SectionLine> &lines);

	/* shut — закрыть браузер, пока CEF жив: зовётся при выходе из OBS. */
	void shut();

private:
	void build_pair_page();
	void build_fallback_page();
	void start_browser();
	void poll_browser();
	void make_browser();
	void use_fallback();

	DockActions actions;
	QCef *cef = nullptr;
	QCefWidget *browser = nullptr;
	QTimer *browser_timer = nullptr;
	int browser_waits = 0;
	DockPage dock_page;
	std::string update_url;
	std::string pair_url;
	QLabel *link_line = nullptr;
	QLabel *update_line = nullptr;
	StreamsSection *streams = nullptr;
	QPushButton *update_button = nullptr;
	QStackedLayout *pages = nullptr;
	QWidget *pair_page = nullptr;
	QWidget *browser_page = nullptr;
	QWidget *fallback_page = nullptr;
	QWidget *native_page = nullptr;
	QLabel *pair_note = nullptr;
	QLabel *pair_code = nullptr;
	QPushButton *pair_button = nullptr;
	QPushButton *reopen_button = nullptr;
	QPushButton *copy_link_button = nullptr;
	QPushButton *cancel_button = nullptr;
};

/* panel_version — версия интерфейса панели obs-browser; 0 — панели нет. */
int panel_version();

} // namespace overlay
