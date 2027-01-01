/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <atomic>
#include <functional>
#include <memory>
#include <optional>
#include <string>

#include <obs-frontend-api.h>

#include "../core/look_download.hpp"
#include "../core/look_parts.hpp"
#include "store.hpp"

namespace overlay {

/*
 * LookParts — части оформления в OBS по `OverlayLook`: стингер «Overlay · Переход», взятый по имени, и фильтр
 * «Overlay · Камера» на камере; их снятие, когда флаг `lookObs` закрыт.
 *
 * Заметки:
 * - До `FINISHED_LOADING` интерфейса OBS не спрашивает ни один шаг: запрос до него — 702, снятие ждёт загрузки.
 * - Файл грузится в своём потоке (`StingerDownloads`), переходы и фильтры правятся в потоке интерфейса (`ui_call`), а
 *   поток запросов не ждёт ни того, ни другого дольше `ui_call`.
 * - Закрытый флаг снимает своё только вне эфира: в эфире снятие ждёт `STREAMING_STOPPED`.
 */
class LookParts {
public:
	explicit LookParts(Store &store);
	~LookParts();

	LookParts(const LookParts &) = delete;
	LookParts &operator=(const LookParts &) = delete;

	/* handlers — `OverlayLook` для потока запросов: открыт ли флаг и как сойтись. */
	look::LookHandlers handlers();

	/* take_flag — флаг `lookObs` от сервера, из `config.json` или закрытый отвязкой; из любого потока. */
	void take_flag(bool open);

	/* on_frontend_event — загрузка OBS, конец эфира и выход. */
	void on_frontend_event(enum obs_frontend_event event);

	/* on_edited — стингер правился или текущий переход сменился: своя картинка YouTube снимает копию заново. */
	void on_edited(std::function<void()> work);

private:
	/* Converged — слова ответа после схождения. */
	struct Converged {
		look::TransitionWord transition = look::TransitionWord::Cleared;
		look::CameraWord camera = look::CameraWord::Cleared;
	};

	/* Desired — последнее желаемое и файл его стингера (пусто — ещё грузится): к нему сходится новая коллекция. */
	struct Desired {
		look::Ask ask;
		std::string file;
	};

	Answer apply(const look::Ask &ask);
	Converged converge(const look::Ask &ask, const std::string &file);
	void follow_collection();
	void clear_if_due();

	Store &store;
	std::unique_ptr<look::StingerDownloads> downloads;
	std::optional<Desired> last;     // только поток интерфейса
	std::function<void()> edited;    // только поток интерфейса
	std::atomic<bool> open{false};   // флаг комнаты `lookObs`
	std::atomic<bool> loaded{false}; // OBS загрузился и ещё не выходит
	std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>>(true);
};

} // namespace overlay
