/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <obs.h>

#include "../core/multistream_plan.hpp"
#include "../core/stream_target.hpp"
#include "../core/youtube_canvas.hpp"

namespace overlay {

/* Encoders — кодировщики цели со своими ссылками: дорожки основного выхода или свой (`own`). */
struct Encoders {
	obs_encoder_t *video = nullptr;
	obs_encoder_t *audio = nullptr;
	obs_encoder_t *own = nullptr;
	std::string codec;
};

/*
 * pick_encoders — кодировщики цели по холсту: дорожка основного выхода с тем же видео, для вертикали
 * без такой — свой кодировщик того же типа с битрейтом не выше основного и 6000.
 *
 * Заметки:
 * - Основной выход берётся у фронтенда за воротами загрузки (`streaming_output`): при улучшенном вещании
 *   это выход multitrack, и его дорожки — `obs_output_get_video_encoder2`.
 * - Только из потока интерфейса, и каждая дорожка берётся со ссылкой сразу: улучшенное вещание
 *   уничтожает свои кодировщики при остановке эфира, а `canvas_video` меняет сброс видео OBS.
 */
Encoders pick_encoders(stream::Canvas canvas, video_t *canvas_video);

/*
 * picture_encoders — кодировщики своей картинки YouTube: свой видеокодировщик того же типа и с
 * настройками и битрейтом основного на видео холста «Overlay · YouTube», звук — основного выхода.
 *
 * Заметки:
 * - Битрейт — как у основного: YouTube и так получал поток этого битрейта, отдача не растёт.
 */
Encoders picture_encoders(video_t *picture_video);

/* main_encoder_scaled — масштабирует ли видеокодировщик основного выхода (дорожка 0) вывод сам. */
bool main_encoder_scaled();

/* main_encoder_id — id видеокодировщика основного выхода (дорожки 0); выхода нет — пусто. */
std::string main_encoder_id();

/* profile_encoder — кодировщик эфира из профиля OBS (id расширенного режима или слово простого); нет — пусто. */
std::string profile_encoder();

/* nvenc_active — сколько кодировщиков NVENC идёт сейчас: их сессий 12 на систему. */
int nvenc_active();

/* Output — выход цели и его сервис; ключ живёт только в настройках сервиса OBS. */
struct Output {
	obs_output_t *output = nullptr;
	obs_service_t *service = nullptr;
	obs_encoder_t *own = nullptr;
};

/*
 * make_output — частный `rtmp_custom` и `rtmp_output` цели по профилю OBS: задержка, переподключение,
 * `bind_ip`; кодировщики уже выбраны. Выход ещё не запущен.
 *
 * Заметки:
 * - Сервис частный (`obs_service_create_private`): его нет ни в списках OBS, ни в ответах obs-websocket.
 * - Сборка по образцу obs-multi-rtmp (`push-widget.cpp`, GPL-2.0): сервис ставится до кодировщиков, а
 *   отпускается после выхода — выход держит на него указатель без ссылки.
 */
Output make_output(const stream::Target &target, const Encoders &encoders);

/* release_borrowed — отпустить ссылки на дорожки основного выхода; `own` остаётся у `Output`. */
void release_borrowed(Encoders &encoders);

/*
 * twitch_server_list — серверы Twitch из свойств сервиса `rtmp_common` самого OBS (его services.json и
 * подборка приёма); «Авто» первым, а не прочёлся список — только «Авто».
 */
std::vector<stream::ServerItem> twitch_server_list();

/* release_output — выход раньше сервиса, свой кодировщик последним. */
void release_output(Output &output);

} // namespace overlay
