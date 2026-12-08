/* SPDX-License-Identifier: GPL-2.0-only */

/* Док холста — по образцу дока Aitum Vertical (`vertical-canvas.cpp`, GPLv2 без «или позже»): лицензия файла — его. */

#include "canvas_dock.hpp"

#include <algorithm>

#include <QCoreApplication>
#include <QDockWidget>
#include <QLabel>
#include <QMainWindow>
#include <QTimer>
#include <QVBoxLayout>

#include <obs-module.h>
#include <plugin-support.h>

#include "../core/dock_ids.hpp"

namespace overlay {

namespace {

const char *const TITLE_PREFIX = "overlay.uz \xC2\xB7 ";
const int MIN_WIDTH = 90;   // 9:16 ещё различим
const int MIN_HEIGHT = 160; // и строка «холста нет» влезает

QMainWindow *main_window()
{
	return qobject_cast<QMainWindow *>(static_cast<QWidget *>(obs_frontend_get_main_window()));
}

} // namespace

CanvasDock::CanvasDock(CanvasDockSpec given) : spec(given) {}

void CanvasDock::start(Store &given, bool open)
{
	store = &given;

	if (open) {
		add();
	}
}

void CanvasDock::allow(bool open)
{
	QMetaObject::invokeMethod(
		qApp,
		[this, open] {
			if (open) {
				add();
			} else {
				remove();
			}
		},
		Qt::QueuedConnection);
}

/*
 * show — новый холст экрану; прежняя ссылка — после кадра, что её ещё держит.
 *
 * Заметки:
 * - Зовущий отдаёт холст раньше, чем сбросит его видео (`obs_canvas_reset_video`), и когда коллекция
 *   меняется или снимается.
 */
void CanvasDock::show(obs_canvas_t *next)
{
	{
		std::lock_guard<std::mutex> lock(mutex);

		if (canvas == next) {
			return;
		}
	}

	obs_canvas_t *fresh = next != nullptr ? obs_canvas_get_ref(next) : nullptr;
	obs_canvas_t *old = nullptr;

	{
		std::lock_guard<std::mutex> lock(mutex);

		old = canvas;
		canvas = fresh;
	}

	if (display != nullptr) {
		display->settle();
	}

	obs_canvas_release(old);
	refresh();
}

void CanvasDock::feedless(bool none)
{
	bare = none;
	refresh();
}

void CanvasDock::on_frontend_event(enum obs_frontend_event event)
{
	if (event == OBS_FRONTEND_EVENT_FINISHED_LOADING) {
		loaded = true;
		place();
	}

	if (event == OBS_FRONTEND_EVENT_EXIT) {
		shut();
	}
}

/* supply — холст для кадра новой ссылкой; в потоке графики. */
obs_canvas_t *CanvasDock::supply()
{
	std::lock_guard<std::mutex> lock(mutex);

	return canvas != nullptr ? obs_canvas_get_ref(canvas) : nullptr;
}

/* add — док в OBS: строка «холста нет» и экран, из которых виден один. */
void CanvasDock::add()
{
	if (ended || panel != nullptr || store == nullptr) {
		return;
	}

	QWidget *made = new QWidget(static_cast<QWidget *>(obs_frontend_get_main_window()));
	QVBoxLayout *layout = new QVBoxLayout(made);
	QLabel *words = new QLabel(QString::fromUtf8(obs_module_text(spec.off_key)), made);
	PreviewDisplay *screen = new PreviewDisplay(made, [this] { return supply(); });
	std::string title = std::string(TITLE_PREFIX) + obs_module_text(spec.title_key);

	words->setWordWrap(true);
	words->setAlignment(Qt::AlignCenter);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(0);

	if (spec.vertical) {
		layout->addWidget(make_hint(made));
		screen->set_zones(store->config().preview_zones);
		listen_menu(made);
		listen_menu(screen);
	}

	layout->addWidget(words);
	layout->addWidget(screen, 1);
	made->setMinimumSize(MIN_WIDTH, MIN_HEIGHT);

	if (!obs_frontend_add_dock_by_id(spec.obs_id, title.c_str(), made)) {
		obs_log(LOG_ERROR, "OBS refused a canvas dock: another one has its id");
		delete made;

		return;
	}

	panel = made;
	display = screen;
	line = words;
	refresh();

	if (loaded) {
		place();
	}
}

/*
 * remove — флаг закрыт: OBS удаляет док вместе с экраном, а `placed` его забывает.
 *
 * Заметки:
 * - Вернувшийся док OBS заводит плавающим и скрытым: забытый первый показ ставит его справа снова.
 */
void CanvasDock::remove()
{
	if (panel == nullptr) {
		return;
	}

	if (display != nullptr) {
		display->end();
	}

	obs_frontend_remove_dock(spec.obs_id);

	std::string id = spec.placed_id;

	store->save_docks([id](Config &changed) { changed.placed = dock::forget_placement(changed.placed, id); });
}

/*
 * place — первый показ: справа, один раз (`placed`); док, который OBS вернул из своей раскладки, стоит.
 *
 * Заметки:
 * - Новый док OBS кладёт плавающим и скрытым: без этого стример не нашёл бы его, пока не откроет меню.
 * - Док 9:16 встаёт своим столбцом правой области, не под чужим доком, и берёт ширину картинки (`fit`):
 *   правая область без «Доков во всю высоту» OBS кончается над нижними доками, на высоте превью.
 */
void CanvasDock::place()
{
	QDockWidget *dock = panel != nullptr ? qobject_cast<QDockWidget *>(panel->parentWidget()) : nullptr;
	QMainWindow *main = main_window();
	dock::PlacementInput input;

	if (dock == nullptr || main == nullptr) {
		return;
	}

	input.docks = {{spec.placed_id, "", true}};
	input.placed = store->config().placed;
	input.restored = [dock](const std::string &) {
		return !dock->isHidden() || !dock->isFloating();
	};

	dock::Placement placement = dock::plan_placement(input);

	if (placement.placed.size() == input.placed.size()) {
		return;
	}

	if (!placement.show.empty()) {
		dock->setFloating(false);
		main->addDockWidget(Qt::RightDockWidgetArea, dock, spec.vertical ? Qt::Horizontal : Qt::Vertical);
		dock->show();
	}

	if (!placement.show.empty() && spec.vertical) {
		QTimer::singleShot(0, panel, [this] { fit(); });
	}

	std::string id = spec.placed_id;

	store->save_docks([id](Config &changed) {
		if (std::find(changed.placed.begin(), changed.placed.end(), id) == changed.placed.end()) {
			changed.placed.push_back(id);
		}
	});
}

/* shut — OBS выходит (`EXIT`): экран уходит, пока графика жива; холст зовущий отдал раньше, на `…_CLEANUP`. */
void CanvasDock::shut()
{
	ended = true;

	if (display != nullptr) {
		display->end();
	}

	show(nullptr);
}

/* refresh — есть холст — экран, нет — строка, как его включить. */
void CanvasDock::refresh()
{
	bool picture = false;

	{
		std::lock_guard<std::mutex> lock(mutex);

		picture = canvas != nullptr;
	}

	if (display != nullptr) {
		display->setVisible(picture);
	}

	if (line != nullptr) {
		line->setVisible(!picture);
	}

	if (hint != nullptr) {
		hint->setVisible(picture && bare);
	}
}

} // namespace overlay
