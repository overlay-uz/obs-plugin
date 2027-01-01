/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "streams.hpp"

#include <functional>

#include "frontend_gate.hpp"

namespace overlay {

/*
 * start_own_picture — холст своей картинки YouTube и его док: когда холст нужен, кто его держит и кому
 * сказать о перемене. Поток интерфейса, после загрузки модулей.
 *
 * Заметки:
 * - Холст нужен, только пока флаг открыт, кодировщик основного — видеокарта и включена цель со своей
 *   картинкой: иначе стример не платит ни вторым рендером, ни второй страницей оверлея.
 * - Холст встаёт только после загрузки OBS и на известном кодировщике (`frontend::picture_allowed`): до неё
 *   выход эфира спросить нельзя, а неизвестный кодировщик холста не даёт.
 */
void Streams::start_own_picture(const std::function<AppOrigin()> &origin)
{
	YoutubeOptions options;

	options.origin = origin;
	options.wanted = [this] {
		detect_main();

		return own_picture_wanted();
	};
	options.busy = [this] {
		return multistream.going_own();
	};
	options.picture = std::bind(&CanvasDock::show, &youtube_preview, std::placeholders::_1);
	options.changed = [this] {
		tell_state();
	};

	youtube.start(std::move(options));
	youtube_preview.start(store, own_picture_open(store.config().room_flags));
}

bool Streams::own_picture_wanted()
{
	frontend::MainEncoder encoder = static_cast<frontend::MainEncoder>(main_encoder.load());

	return own_picture_open(flags_now()) && frontend::picture_allowed(frontend_gate(), encoder) &&
	       local::own_picture_wanted(multistream.targets());
}

PictureLine Streams::picture_line()
{
	PictureLine line;

	line.shown = own_picture_open(flags_now());
	line.hardware = main_hardware;

	return line;
}

} // namespace overlay
