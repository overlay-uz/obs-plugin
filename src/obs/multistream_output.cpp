/* SPDX-License-Identifier: GPL-2.0-only */

/* Сборка выхода — по образцу obs-multi-rtmp и Aitum Vertical (GPLv2 без «или позже»): лицензия файла — их. */

#include "multistream_output.hpp"

#include <vector>

#include <obs-frontend-api.h>
#include <util/config-file.h>

namespace overlay {

namespace {

const char *const SERVICE_KIND = "rtmp_custom";
const char *const COMMON_KIND = "rtmp_common";
const char *const OUTPUT_KIND = "rtmp_output";

/* track_videos — видео каждой дорожки выхода: так ищется дорожка нужного холста. */
std::vector<const void *> track_videos(obs_output_t *streaming)
{
	std::vector<const void *> videos;

	for (size_t i = 0; i < MAX_OUTPUT_VIDEO_ENCODERS; i++) {
		obs_encoder_t *encoder = obs_output_get_video_encoder2(streaming, i);

		videos.push_back(encoder != nullptr ? obs_encoder_video(encoder) : nullptr);
	}

	return videos;
}

/* own_encoder — свой кодировщик вертикали: тип и настройки основного, битрейт по `own_bitrate`. */
obs_encoder_t *own_encoder(obs_encoder_t *main_video, video_t *canvas_video)
{
	obs_data_t *main_settings = obs_encoder_get_settings(main_video);
	obs_data_t *settings = obs_data_create_from_json(obs_data_get_json(main_settings));
	int bitrate = multistream::own_bitrate(static_cast<int>(obs_data_get_int(main_settings, "bitrate")));

	obs_data_set_int(settings, "bitrate", bitrate);

	obs_encoder_t *own =
		obs_video_encoder_create(obs_encoder_get_id(main_video), "overlay-uz vertical", settings, nullptr);

	obs_data_release(settings);
	obs_data_release(main_settings);

	if (own != nullptr) {
		obs_encoder_set_video(own, canvas_video);
	}

	return own;
}

/* profile_settings — `bind_ip` профиля, как у основного выхода. */
obs_data_t *profile_settings(config_t *profile)
{
	obs_data_t *settings = obs_data_create();
	const char *bind_ip = profile != nullptr ? config_get_string(profile, "Output", "BindIP") : nullptr;

	obs_data_set_string(settings, "bind_ip", bind_ip != nullptr ? bind_ip : "default");

	return settings;
}

/* follow_profile — задержка и переподключение профиля OBS: YouTube не покажет спрятанное задержкой. */
void follow_profile(obs_output_t *output, config_t *profile)
{
	if (profile == nullptr) {
		return;
	}

	bool delay = config_get_bool(profile, "Output", "DelayEnable");
	int delay_sec = static_cast<int>(config_get_int(profile, "Output", "DelaySec"));
	bool preserve = config_get_bool(profile, "Output", "DelayPreserve");
	bool reconnect = config_get_bool(profile, "Output", "Reconnect");
	int retry_sec = static_cast<int>(config_get_int(profile, "Output", "RetryDelay"));
	int retries = static_cast<int>(config_get_int(profile, "Output", "MaxRetries"));

	obs_output_set_delay(output, delay && delay_sec > 0 ? static_cast<uint32_t>(delay_sec) : 0,
			     preserve ? OBS_OUTPUT_DELAY_PRESERVE : 0);
	obs_output_set_reconnect_settings(output, reconnect ? retries : 0, retry_sec);
}

/*
 * service_of — частный сервис цели: своя площадка и YouTube — `rtmp_custom` с адресом, Twitch — `rtmp_common`
 * «Twitch» с выбранным сервером, чтобы «Авто» OBS разрешил так же, как у основного эфира.
 */
obs_service_t *service_of(const stream::Target &target)
{
	obs_data_t *settings = obs_data_create();
	bool twitch = target.platform == stream::Platform::Twitch;

	if (twitch) {
		obs_data_set_string(settings, "service", "Twitch");
	}

	obs_data_set_string(settings, "server", target.url.c_str());
	obs_data_set_string(settings, "key", target.key.c_str());
	obs_data_set_bool(settings, "use_auth", false);

	obs_service_t *service =
		obs_service_create_private(twitch ? COMMON_KIND : SERVICE_KIND, "overlay-uz target", settings);

	obs_data_release(settings);

	return service;
}

} // namespace

Encoders pick_encoders(stream::Canvas canvas, video_t *canvas_video)
{
	Encoders encoders;
	obs_output_t *streaming = obs_frontend_get_streaming_output();

	if (streaming == nullptr) {
		return encoders;
	}

	multistream::PickFacts facts;

	facts.tracks = track_videos(streaming);
	facts.vertical = canvas == stream::Canvas::Vertical;
	facts.canvas_video = facts.vertical ? canvas_video : obs_get_video();

	multistream::Pick pick = multistream::pick_encoder(facts);
	obs_encoder_t *first = obs_output_get_video_encoder2(streaming, 0);

	encoders.audio = obs_encoder_get_ref(obs_output_get_audio_encoder(streaming, 0));

	if (pick.kind == multistream::PickKind::Track) {
		encoders.video = obs_encoder_get_ref(obs_output_get_video_encoder2(streaming, pick.index));
	} else if (pick.kind == multistream::PickKind::Own && first != nullptr) {
		encoders.own = own_encoder(first, canvas_video);
		encoders.video = encoders.own;
	}

	const char *codec = encoders.video != nullptr ? obs_encoder_get_codec(encoders.video) : nullptr;

	encoders.codec = codec != nullptr ? codec : "";
	obs_output_release(streaming);

	return encoders;
}

Output make_output(const stream::Target &target, const Encoders &encoders)
{
	Output built;
	config_t *profile = obs_frontend_get_profile_config();
	obs_data_t *settings = profile_settings(profile);
	std::string name = "overlay-uz " + target.id;

	built.own = encoders.own;
	built.output = obs_output_create(OUTPUT_KIND, name.c_str(), settings, nullptr);
	obs_data_release(settings);

	if (built.output == nullptr) {
		return built;
	}

	built.service = service_of(target);

	if (built.service == nullptr) {
		return built;
	}

	follow_profile(built.output, profile);
	obs_output_set_service(built.output, built.service);
	obs_output_set_video_encoder(built.output, encoders.video);
	obs_output_set_audio_encoder(built.output, encoders.audio, 0);

	return built;
}

void release_borrowed(Encoders &encoders)
{
	if (encoders.video != encoders.own) {
		obs_encoder_release(encoders.video);
	}

	obs_encoder_release(encoders.audio);
	encoders.video = nullptr;
	encoders.audio = nullptr;
}

std::vector<stream::ServerItem> twitch_server_list()
{
	std::vector<stream::ServerItem> listed;
	obs_properties_t *properties = obs_get_service_properties(COMMON_KIND);
	obs_property_t *service = properties != nullptr ? obs_properties_get(properties, "service") : nullptr;
	obs_property_t *server = properties != nullptr ? obs_properties_get(properties, "server") : nullptr;
	obs_data_t *settings = obs_data_create();

	obs_data_set_string(settings, "service", "Twitch");

	if (service != nullptr && server != nullptr) {
		obs_property_modified(service, settings);

		for (size_t i = 0; i < obs_property_list_item_count(server); i++) {
			const char *name = obs_property_list_item_name(server, i);
			const char *value = obs_property_list_item_string(server, i);

			listed.push_back({name != nullptr ? name : "", value != nullptr ? value : ""});
		}
	}

	obs_data_release(settings);
	obs_properties_destroy(properties);

	return stream::twitch_servers(listed);
}

void release_output(Output &output)
{
	obs_output_release(output.output);
	obs_service_release(output.service);
	obs_encoder_release(output.own);

	output = Output();
}

} // namespace overlay
