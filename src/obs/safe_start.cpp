/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "safe_start.hpp"

#include <utility>

#include <QDockWidget>
#include <QElapsedTimer>
#include <QLabel>
#include <QMainWindow>
#include <QMetaObject>
#include <QPointer>
#include <QPushButton>
#include <QRect>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>

#include <obs-frontend-api.h>
#include <obs-module.h>
#include <plugin-support.h>

#include "../core/safe_dock.hpp"
#include "dock.hpp"
#include "target_form.hpp"

namespace overlay {

namespace {

static_assert(safe::RIGHT_AREA == Qt::RightDockWidgetArea);

const int WATCH_MS = 1000; // взгляд на док, пока OBS возвращает раскладку профиля

QMainWindow *main_window()
{
	return qobject_cast<QMainWindow *>(static_cast<QWidget *>(obs_frontend_get_main_window()));
}

/*
 * SafeDock — док безопасного запуска: показ после загрузки OBS и возврат на место перед записью раскладки.
 *
 * Заметки:
 * - На выходе OBS пишет раскладку (`saveAll`) раньше событий `SCRIPTING_SHUTDOWN` и `EXIT`; прямо перед ней он
 *   сохраняет коллекцию сцен и зовёт `on_save`. Там док и возвращается.
 * - Коллекция сохраняется и посреди сеанса: тогда док снова показывает очередной вызов Qt, до отрисовки.
 * - Первую минуту `watch` раз в секунду смотрит, не спрятала ли док раскладка профиля (`safe::shows_again`). Всё — в
 *   потоке интерфейса OBS.
 */
class SafeDock {
public:
	/* add — завести док в `post_load`, до того как OBS вернёт раскладку; показывает его `show`. */
	void add(std::function<void()> try_again);

private:
	QDockWidget *dock() const;
	safe::DockPlace place_of(QDockWidget *widget) const;
	void show();
	void watch();
	void put_back();

	static void on_frontend_event(enum obs_frontend_event event, void *param);
	static void on_save(obs_data_t *data, bool saving, void *param);

	QPointer<QWidget> panel;
	safe::ShownDock shown;
	QRect window;           // место плавающего окна, пока док стоит справа
	QPointer<QTimer> timer; // взгляды первой минуты
	QElapsedTimer loaded;   // идёт с `FINISHED_LOADING`
	bool leaving = false;
};

SafeDock safe_dock;

void SafeDock::add(std::function<void()> try_again)
{
	QWidget *body = new QWidget(main_window());
	QVBoxLayout *layout = new QVBoxLayout(body);
	QLabel *note = new QLabel(word("Safe.Note"), body);
	QPushButton *button = new QPushButton(word("Safe.TryAgain"), body);

	note->setTextFormat(Qt::PlainText);
	note->setWordWrap(true);
	layout->addWidget(note);
	layout->addWidget(button);
	layout->addStretch(1);

	QObject::connect(button, &QPushButton::clicked, body, [note, button, try_again] {
		try_again();
		note->setText(word("Safe.Restart"));
		button->hide();
	});

	if (!obs_frontend_add_dock_by_id(PAIR_DOCK_ID, PAIR_DOCK_TITLE, body)) {
		obs_log(LOG_ERROR, "OBS refused the safe start dock: another one has its id");
		delete body;

		return;
	}

	panel = body;
	obs_frontend_add_event_callback(on_frontend_event, this);
}

QDockWidget *SafeDock::dock() const
{
	return panel == nullptr ? nullptr : qobject_cast<QDockWidget *>(panel->parentWidget());
}

safe::DockPlace SafeDock::place_of(QDockWidget *widget) const
{
	QMainWindow *main = main_window();

	return {widget->isHidden(), widget->isFloating(), main == nullptr ? 0 : main->dockWidgetArea(widget)};
}

/* show — показать и поднять док; тот, что OBS уже показывает, остаётся на своём месте. */
void SafeDock::show()
{
	QMainWindow *main = main_window();
	QDockWidget *widget = dock();

	if (main == nullptr || widget == nullptr) {
		return;
	}

	shown.found = place_of(widget);
	shown.how = safe::plan_show(shown.found);
	shown.away = false;

	if (shown.how == safe::DockShow::OnTheRight) {
		window = widget->geometry();
		widget->setFloating(false);
		main->addDockWidget(Qt::RightDockWidgetArea, widget);
	}

	widget->show();
	widget->raise();
}

/* watch — взгляд первой минуты: скрытый док показывается снова; минута вышла — взглядов больше нет. */
void SafeDock::watch()
{
	QDockWidget *widget = dock();

	if (widget == nullptr || leaving || loaded.hasExpired(safe::SETTLE_MS)) {
		timer->stop();

		return;
	}

	if (safe::shows_again(shown, place_of(widget), loaded.elapsed())) {
		show();
		obs_log(LOG_INFO, "safe start: the dock was hidden, shown again");
	}
}

/* put_back — вернуть док туда, где его нашёл `show`; док, который стример передвинул сам, остаётся. */
void SafeDock::put_back()
{
	QDockWidget *widget = dock();

	if (widget == nullptr) {
		return;
	}

	safe::DockPlace now = place_of(widget);

	if (!safe::is_ours(shown, now)) {
		return;
	}

	widget->hide();

	if (shown.how == safe::DockShow::OnTheRight) {
		widget->setFloating(true);
		widget->setGeometry(window);
	}

	if (now.hidden && !safe::shows_again(shown, now, loaded.elapsed())) {
		shown.how = safe::DockShow::Raise; // стример закрыл его сам: больше не показывать и не двигать

		return;
	}

	shown.away = true;
	QMetaObject::invokeMethod(
		widget,
		[this] {
			if (!leaving) {
				show();
			}
		},
		Qt::QueuedConnection);
}

void SafeDock::on_frontend_event(enum obs_frontend_event event, void *param)
{
	SafeDock *self = static_cast<SafeDock *>(param);

	if (event == OBS_FRONTEND_EVENT_FINISHED_LOADING) {
		self->show();
		self->loaded.start();
		self->timer = new QTimer(main_window());
		QObject::connect(self->timer, &QTimer::timeout, self->timer, [self] { self->watch(); });
		self->timer->start(WATCH_MS);
		obs_frontend_add_save_callback(on_save, self);

		QDockWidget *widget = self->dock();
		bool on_screen = widget != nullptr && widget->isVisible();

		obs_log(on_screen ? LOG_INFO : LOG_WARNING, "safe start: the dock is %s",
			on_screen ? "on screen" : "not on screen");
	}

	// раскладка уже записана: дальше OBS разбирает окно, и док больше не двигается
	if (event == OBS_FRONTEND_EVENT_SCRIPTING_SHUTDOWN) {
		self->leaving = true;
		obs_frontend_remove_save_callback(on_save, self);
		obs_frontend_remove_event_callback(on_frontend_event, self);
	}
}

void SafeDock::on_save(obs_data_t *, bool saving, void *param)
{
	if (saving) {
		static_cast<SafeDock *>(param)->put_back();
	}
}

} // namespace

void add_safe_dock(std::function<void()> try_again)
{
	safe_dock.add(std::move(try_again));
}

} // namespace overlay
