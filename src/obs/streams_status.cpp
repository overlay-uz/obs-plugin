/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "streams.hpp"

#include <QCoreApplication>

#include "../core/dock_view.hpp"
#include "../core/ready_gate.hpp"
#include "frontend_gate.hpp"
#include "multistream_output.hpp"
#include "streams_words.hpp"
#include "targets_window.hpp"

namespace overlay {

/*
 * detect_main — сервис основного эфира OBS и видеокарта ли его кодировщик; только поток интерфейса.
 *
 * Заметки:
 * - До конца загрузки OBS выход и сервис не спрашиваются (`frontend_gate`): сервис остаётся прежним, кодировщик
 *   берётся из профиля, а пустой профиль — неизвестно.
 */
void Streams::detect_main()
{
	obs_service_t *service = streaming_service();
	local::ServiceFacts facts;

	if (service != nullptr) {
		obs_data_t *settings = obs_service_get_settings(service);

		facts.id = obs_service_get_id(service);
		facts.name = obs_data_get_string(settings, "service");
		facts.server = obs_data_get_string(settings, "server");
		obs_data_release(settings);
	}

	if (frontend_gate().open()) {
		main_kind = static_cast<int>(local::main_kind_of(facts));
	}

	frontend::EncoderAsk ask;

	ask.output = [] {
		return main_encoder_id();
	};
	ask.profile = [] {
		return profile_encoder();
	};

	frontend::MainEncoder encoder = frontend::main_encoder(frontend_gate(), ask);

	main_encoder = static_cast<int>(encoder);
	main_hardware = encoder != frontend::MainEncoder::Software;
}

/* main_codec — кодек дорожки 0 основного выхода; выхода нет — пусто. */
std::string Streams::main_codec()
{
	obs_output_t *output = streaming_output();
	obs_encoder_t *encoder = output != nullptr ? obs_output_get_video_encoder2(output, 0) : nullptr;
	const char *codec = encoder != nullptr ? obs_encoder_get_codec(encoder) : nullptr;
	std::string text = codec != nullptr ? codec : "";

	obs_output_release(output);

	return text;
}

/* sample_main — кбит/с и потерянные кадры основного эфира для секции, раз в 10 с. */
void Streams::sample_main()
{
	obs_output_t *output = streaming_output();
	bool live = output != nullptr && obs_output_active(output);

	if (live) {
		int kbps = main_meter.sample(obs_output_get_total_bytes(output), Clock::now());
		int total = obs_output_get_total_frames(output);
		int dropped = obs_output_get_frames_dropped(output);

		main_kbps = kbps >= 0 ? kbps : main_kbps.load();
		main_dropped = total > 0 ? dropped * 1000 / total : 0;
	} else {
		main_meter = multistream::KbpsMeter();
		main_kbps = -1;
	}

	obs_output_release(output);
	tell_state();
}

/* show_section — строки своей секции дока словами плагина. */
void Streams::show_section(const local::StateInput &input)
{
	local::MainLine main;

	main.name = main_name(input.main);
	main.live = obs_frontend_streaming_active();
	main.kbps = main_kbps;

	std::vector<dock::OwnLine> lines =
		section_lines(local::section_rows(main, input.rows, input.dual_format), main_dropped);
	std::optional<stream::Platform> unlinked = live_unlinked(input.rows);

	if (unlinked.has_value()) {
		lines.push_back(unlinked_line(*unlinked));
	}

	{
		std::lock_guard<std::mutex> lock(lines_mutex);

		last_lines = std::move(lines);
	}

	post_lines();
	QMetaObject::invokeMethod(qApp, [] { refresh_targets_window(); }, Qt::QueuedConnection);
}

/* post_lines — последние строки в док, пока открыт `multistream`; закрыт — секции нет. */
void Streams::post_lines()
{
	std::vector<dock::OwnLine> lines;

	if (multistream_open) {
		std::lock_guard<std::mutex> lock(lines_mutex);

		lines = last_lines;
	}

	if (own_lines) {
		own_lines(std::move(lines));
	}
}

} // namespace overlay
