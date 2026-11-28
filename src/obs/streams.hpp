/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <functional>
#include <string>

#include <QPointer>

#include <obs-frontend-api.h>

#include "../core/overlay.hpp"
#include "dock.hpp"
#include "multistream.hpp"
#include "store.hpp"
#include "vertical_canvas.hpp"

namespace overlay {

/* StreamsOptions — куда идут события плагина (через фильтр к серверу) и где строка «Идёт также на». */
struct StreamsOptions {
	std::function<void(const char *type, const char *data)> event;
	QPointer<DockPanel> dock;
	AppOrigin origin;
};

/*
 * Streams — эфир плагина сверх основного: цели мультистрима, холст вертикали и их связь с событиями OBS.
 *
 * Заметки:
 * - Цели гаснут сами, без сервера: конец эфира (и `STOPPING`, и упавший сам `STOPPED`), смена профиля
 *   или коллекции, выход из OBS и отвязка.
 * - Кбит/с меряет таймер потока интерфейса раз в 10 с: чаще их на сервер не шлют.
 * - Холст ищется при загрузке, смене коллекции и `CANVAS_*`, а отпускается до `ClearCanvases`; не стало
 *   холста — гаснут цели вертикали.
 */
class Streams {
public:
	explicit Streams(Store &store);

	/* start — из потока интерфейса после загрузки модулей. */
	void start(StreamsOptions options);

	/* put_handlers — свои запросы мультистрима и вертикали в обработчики плагина. */
	void put_handlers(OwnHandlers &handlers);

	/* on_frontend_event — событие интерфейса OBS. */
	void on_frontend_event(enum obs_frontend_event event);

	/* after_hello — состояние целей и холста серверу вслед за hello. */
	void after_hello();

	/* revoked — устройство отвязано (4002): цели гаснут, разрешения забыты. */
	void revoked();

private:
	void multistream_event(enum obs_frontend_event event);
	void vertical_event(enum obs_frontend_event event);

	Multistream multistream;
	VerticalCanvas vertical;
};

} // namespace overlay
