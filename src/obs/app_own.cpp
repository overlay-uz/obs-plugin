/* SPDX-License-Identifier: GPL-2.0-or-later */

/* Свои запросы плагина в `App`: обработчики `OwnHandlers` для потока запросов. */

#include "app.hpp"

#include "../core/overlay.hpp"
#include "setup_scene.hpp"
#include "shot.hpp"

namespace overlay {

Answer App::run_own(const std::string &type, const std::string &data)
{
	OwnHandlers handlers;

	handlers.dock = [this](const std::string &url) {
		if (dock == nullptr) {
			return;
		}

		dock->post([this, url] {
			if (device_paired) {
				native.web_dock();
				dock->show_dock(url);
			}
		});
	};
	handlers.mic = [this](const MicTarget &target) {
		if (!target.off) {
			store.save_mic(target);
		}

		meter.retarget(target);
	};
	handlers.notice = [this](const Update *update) {
		if (dock == nullptr) {
			return;
		}

		bool clear = update == nullptr;
		Update copy = clear ? Update() : *update;

		dock->post([this, clear, copy] { dock->show_update(clear ? nullptr : &copy); });
	};
	handlers.camera_shot = camera_shot;
	handlers.setup_scene = [this](const setup::Ask &ask) {
		return setup_scene(ask, origin);
	};
	handlers.native = native_handlers();
	handlers.looks = looks.handlers();
	handlers.clips = clips.handlers();
	handlers.roads = roads.handlers(worker.answering());
	streams.put_handlers(handlers);

	std::function<void(const RoomFlags &flags)> streams_flags = handlers.room_flags;

	handlers.room_flags = [this, streams_flags](const RoomFlags &flags) {
		streams_flags(flags);
		looks.take_flag(flags.look_obs);
		cover.take_flag(flags.background_rest);
		clips.take_flag(flags.obs_clips);
	};

	OwnRequest request;

	request.type = type;
	request.data = data;

	return handle_own(request, origin, handlers);
}

/*
 * native_handlers — запросы родного дока: из потока запросов в поток интерфейса.
 *
 * Заметки:
 * - Вид для устройства, которое уже отвязано, не рисуется: запрос мог идти к 4002.
 * - Интерфейс рисует только самый новый вид (`next_view`): виды, пришедшие, пока он занят, не копятся.
 */
dock::DockHandlers App::native_handlers()
{
	dock::DockHandlers handlers;

	handlers.view = [this](const dock::View &view) {
		if (!next_view.put(view)) {
			return;
		}

		native.post([this] {
			std::optional<dock::View> newest = next_view.take();

			if (newest.has_value() && device_paired) {
				native.take_view(*newest);
			}
		});
	};
	handlers.ack = [this](const dock::Ack &ack) {
		native.post([this, ack] { native.take_ack(ack); });
	};
	handlers.cue = [this](const dock::Cue &cue) {
		native.post([this, cue] { native.take_cue(cue); });
	};

	return handlers;
}

} // namespace overlay
