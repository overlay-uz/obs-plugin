/* SPDX-License-Identifier: GPL-2.0-only */

/*
 * Экран OBS в виджете — по образцу `OBSQTDisplay`, `SurfaceEventFilter` и `OBSBasic::RenderMain` фронтенда
 * OBS 32.0.4 (GPL-2.0-or-later) и `qt-display` Aitum Vertical (GPLv2 без «или позже»): лицензия файла — его.
 */

#include "preview_display.hpp"

#include <QColor>
#include <QEvent>
#include <QPlatformSurfaceEvent>
#include <QWindow>

#if !defined(_WIN32) && !defined(__APPLE__)
#include <obs-nix-platform.h>
#endif

#include "../core/preview_fit.hpp"
#include "preview_zones.hpp"

namespace overlay {

namespace {

/* native_window — окно виджета для графики OBS; нет такого (Wayland, macOS) — false. */
bool native_window(QWindow *window, gs_window &target)
{
#if defined(_WIN32)
	target.hwnd = reinterpret_cast<void *>(window->winId());

	return true;
#elif defined(__APPLE__)
	(void)window;
	(void)target;

	return false;
#else
	if (obs_get_nix_platform() != OBS_NIX_PLATFORM_X11_EGL) {
		return false;
	}

	target.id = static_cast<uint32_t>(window->winId());
	target.display = obs_get_nix_platform_display();

	return true;
#endif
}

/* background_of — цвет фона экрана из палитры виджета: полосы вокруг картинки в цвет дока. */
uint32_t background_of(const QWidget *widget)
{
	QColor color = widget->palette().color(QPalette::Window);

	return static_cast<uint32_t>(color.red()) | static_cast<uint32_t>(color.green()) << 8 |
	       static_cast<uint32_t>(color.blue()) << 16 | 0xFFu << 24;
}

/* pixels — размер виджета в пикселях экрана. */
preview::Size pixels(const QWidget *widget)
{
	preview::LogicalSize logical;

	logical.width = widget->width();
	logical.height = widget->height();
	logical.ratio = widget->devicePixelRatioF();

	return preview::pixel_size(logical);
}

/*
 * render_fitted — готовый кадр холста вписан в экран `area`, а над ним зоны площадок; в потоке графики OBS.
 *
 * Заметки:
 * - Цвет без альфы (`…_src_color_only`), как у превью OBS: прозрачное — чёрное, каким его видят зрители.
 * - Зоны рисуются в пикселях картинки после текстуры холста: её линейный sRGB их не касается.
 */
void render_fitted(obs_canvas_t *canvas, preview::Size area, zones::ShapesInput marks)
{
	obs_video_info video = {};
	bool ready = !obs_canvas_removed(canvas) && obs_canvas_get_video_info(canvas, &video);
	preview::Rect place = ready ? preview::fit({video.base_width, video.base_height}, area) : preview::Rect();

	if (place.width <= 0 || place.height <= 0) {
		return;
	}

	gs_viewport_push();
	gs_projection_push();
	gs_ortho(0.0f, static_cast<float>(video.base_width), 0.0f, static_cast<float>(video.base_height), -100.0f,
		 100.0f);
	gs_set_viewport(place.x, place.y, place.width, place.height);
	obs_render_canvas_texture_src_color_only(canvas);

	marks.picture = {static_cast<uint32_t>(place.width), static_cast<uint32_t>(place.height)};
	gs_ortho(0.0f, static_cast<float>(place.width), 0.0f, static_cast<float>(place.height), -100.0f, 100.0f);
	draw_zones(marks);

	gs_projection_pop();
	gs_viewport_pop();
}

} // namespace

PreviewDisplay::PreviewDisplay(QWidget *parent, CanvasSupply given) : QWidget(parent), supply(std::move(given))
{
	setAttribute(Qt::WA_PaintOnScreen);
	setAttribute(Qt::WA_StaticContents);
	setAttribute(Qt::WA_NoSystemBackground);
	setAttribute(Qt::WA_OpaquePaintEvent);
	setAttribute(Qt::WA_DontCreateNativeAncestors);
	setAttribute(Qt::WA_NativeWindow);
}

PreviewDisplay::~PreviewDisplay()
{
	destroy();
}

void PreviewDisplay::end()
{
	ended = true;
	destroy();
}

void PreviewDisplay::settle()
{
	std::lock_guard<std::mutex> lock(drawing);
}

void PreviewDisplay::set_zones(zones::Pick pick)
{
	zones_pick = static_cast<int>(pick);
}

QPaintEngine *PreviewDisplay::paintEngine() const
{
	return nullptr;
}

/*
 * draw — кадр экрана: холст от поставщика, отрисовка, ссылка отпущена; в потоке графики OBS.
 *
 * Заметки:
 * - Экран уходит (`obs_display_destroy`) только после кадра, что идёт: виджет жив, пока его рисуют.
 */
void PreviewDisplay::draw(void *param, uint32_t cx, uint32_t cy)
{
	PreviewDisplay *self = static_cast<PreviewDisplay *>(param);
	std::lock_guard<std::mutex> lock(self->drawing);
	obs_canvas_t *canvas = self->supply ? self->supply() : nullptr;

	if (canvas == nullptr) {
		return;
	}

	zones::ShapesInput marks;

	marks.pick = static_cast<zones::Pick>(self->zones_pick.load());
	marks.line = self->zones_line.load();
	render_fitted(canvas, {cx, cy}, marks);
	obs_canvas_release(canvas);
}

void PreviewDisplay::paintEvent(QPaintEvent *event)
{
	create();
	QWidget::paintEvent(event);
}

void PreviewDisplay::resizeEvent(QResizeEvent *event)
{
	QWidget::resizeEvent(event);
	create();
	follow(isVisible());
}

void PreviewDisplay::moveEvent(QMoveEvent *event)
{
	QWidget::moveEvent(event);

	if (display != nullptr) {
		obs_display_update_color_space(display);
	}
}

void PreviewDisplay::showEvent(QShowEvent *event)
{
	QWidget::showEvent(event);
	create();
	follow(true);
}

void PreviewDisplay::hideEvent(QHideEvent *event)
{
	QWidget::hideEvent(event);
	follow(false);
}

/* event — экран сменил масштаб: новый размер в пикселях и цветовое пространство. */
bool PreviewDisplay::event(QEvent *event)
{
	bool handled = QWidget::event(event);

	if (event->type() == QEvent::DevicePixelRatioChange) {
		rescreen();
	}

	return handled;
}

/*
 * rescreen — окно перешло на другой монитор: его цветовое пространство (HDR или нет) и размер в пикселях.
 *
 * Заметки:
 * - `moveEvent` виджета в доке не приходит, когда движется окно OBS: OBS зовёт `OnMove` только у своих
 *   `OBSQTDisplay`, поэтому экран слушает `screenChanged` окна верхнего уровня.
 */
void PreviewDisplay::rescreen()
{
	if (display == nullptr) {
		return;
	}

	obs_display_update_color_space(display);
	follow(isVisible());
}

/*
 * eventFilter — окно виджета теряет поверхность (док отцепили или прицепили): экран уходит с ней.
 *
 * Заметки:
 * - Новую поверхность экран берёт на следующей отрисовке (`paintEvent`), как у `OBSQTDisplay`.
 */
bool PreviewDisplay::eventFilter(QObject *watched, QEvent *event)
{
	bool surface = event->type() == QEvent::PlatformSurface;

	if (surface && static_cast<QPlatformSurfaceEvent *>(event)->surfaceEventType() ==
			       QPlatformSurfaceEvent::SurfaceAboutToBeDestroyed) {
		destroy();
	}

	return QWidget::eventFilter(watched, event);
}

/* create — экран на окне виджета, когда окно уже на экране; кончен или есть — ничего. */
void PreviewDisplay::create()
{
	QWindow *window = windowHandle();

	if (display != nullptr || ended || window == nullptr || !window->isExposed()) {
		return;
	}

	preview::Size size = pixels(this);
	gs_init_data info = {};

	info.cx = size.width;
	info.cy = size.height;
	info.format = GS_BGRA;
	info.zsformat = GS_ZS_NONE;

	if (!native_window(window, info.window)) {
		return;
	}

	window->installEventFilter(this);
	display = obs_display_create(&info, background_of(this));

	if (display == nullptr) {
		return;
	}

	obs_display_add_draw_callback(display, draw, this);

	QWindow *top = this->window()->windowHandle();

	QObject::disconnect(screen_link);

	if (top != nullptr) {
		screen_link = connect(top, &QWindow::screenChanged, this, [this](QScreen *) { rescreen(); });
	}

	follow(isVisible());
}

void PreviewDisplay::destroy()
{
	if (display == nullptr) {
		return;
	}

	obs_display_destroy(display);
	display = nullptr;
}

/* follow — экран рисует, только пока виджет виден, и размером в пиксели экрана. */
void PreviewDisplay::follow(bool shown)
{
	if (display == nullptr) {
		return;
	}

	obs_display_set_enabled(display, shown);
	zones_line = zones::line_of(devicePixelRatioF());

	if (shown) {
		preview::Size size = pixels(this);

		obs_display_resize(display, size.width, size.height);
	}
}

} // namespace overlay
