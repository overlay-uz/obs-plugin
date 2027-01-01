/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <QPointer>
#include <QTimer>

#include <obs-frontend-api.h>
#include <obs.h>

#include "../core/cover_state.hpp"
#include "../core/url.hpp"
#include "cover_facts.hpp"

namespace overlay {

/*
 * CoverWatch — слежка «какие наши страницы закрыты картинкой игры»: взгляд на сцены по сигналам libobs и раз в
 * секунду, ответ — своё событие `OverlayCovered`.
 *
 * Заметки:
 * - Взгляд — только в потоке интерфейса: сигнал приходит из любого потока, порой под замком сцены, и лишь просит
 *   один взгляд на пачку сигналов.
 * - Без связи, без флага комнаты `backgroundRest` и вне ворот (`cover::Gate`) слежка OBS не трогает: говорить
 *   некому, а сцены очищаемой коллекции держать нельзя.
 * - Раз в секунду ловится то, о чём OBS молчит: фильтр, смешивание, настройка захвата.
 */
class CoverWatch {
public:
	explicit CoverWatch(std::function<void(const std::string &data)> sink);
	~CoverWatch();

	CoverWatch(const CoverWatch &) = delete;
	CoverWatch &operator=(const CoverWatch &) = delete;

	/* start — кого спросить, чьи страницы наши; в потоке интерфейса, OBS ещё не спрашивается. */
	void start(std::function<AppOrigin()> origin);

	/* on_frontend_event — ворота; закрылись — сцены отпущены, прочее событие просит взгляд. */
	void on_frontend_event(enum obs_frontend_event event);

	/* after_hello — сервер готов слушать, а флаг комнаты этой связи ещё не пришёл; из потока связи. */
	void after_hello();

	/* link_ended — связи нет: слежка закрыта до флагов следующей; из потока связи. */
	void link_ended();

	/*
	 * take_flag — флаг комнаты `backgroundRest`: открылся — сказать «ничего не закрыто» и смотреть с начала,
	 * закрылся — отпустить всё; из любого потока.
	 */
	void take_flag(bool given);

	/* ask — один взгляд в потоке интерфейса, сколько бы раз ни просили; из любого потока. */
	void ask();

	/* stir — начался переход: ближайший взгляд ничего не считает закрытым; из любого потока. */
	void stir();

private:
	/* Ear — подписка: источник (пусто — сам OBS) и его сигнал. */
	struct Ear {
		obs_source_t *source;
		const char *signal;
		signal_callback_t heard;

		bool operator==(const Ear &other) const;
	};

	void open();
	void close();
	void look();
	bool listen(const CoverFacts &facts);
	void drop();
	void forget();
	void later(std::function<void()> work);

	const std::function<void(const std::string &data)> sink;
	std::function<AppOrigin()> origin;
	cover::Gate gate;     // только поток интерфейса, как и всё до флагов
	cover::Steady steady; // что уже сказано серверу
	std::vector<Ear> ears;
	QPointer<QTimer> timer; // родитель — окно OBS: оно может исчезнуть раньше слежки
	bool linked = false;
	bool allowed = false;             // флаг комнаты этой связи открыт
	std::atomic<bool> asked{false};   // взгляд уже ждёт в очереди
	std::atomic<bool> stirred{false}; // переход начался, а его время ещё 0
	std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>>(true);
};

} // namespace overlay
