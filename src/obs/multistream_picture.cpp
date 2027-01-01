/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "multistream.hpp"

#include <algorithm>

#include <plugin-support.h>

namespace overlay {

namespace {

const int ENCODE_ERROR = -8; // OBS_OUTPUT_ENCODE_ERROR: свой кодировщик упал в эфире

} // namespace

/*
 * encoders_for — кодировщики цели: своя картинка YouTube на своём кодировщике, если она заказана,
 * флаг открыт и проверки прошли, иначе — общие (`pick_encoders`). Только поток интерфейса.
 *
 * Заметки:
 * - Уступившая в этом эфире картинка (`Fallback`) до его конца больше не пробуется: YouTube не
 *   прыгает между картинками.
 */
Encoders Multistream::encoders_for(const stream::Target &target, video_t *canvas_video)
{
	bool wanted = target.own_picture && options.own_picture_open && options.own_picture_open();
	bool given_up = false;

	{
		std::lock_guard<std::mutex> lock(mutex);
		auto known = picture_notes.find(target.id);

		given_up = known != picture_notes.end() && known->second.picture == youtube::Picture::Fallback;
	}

	if (!wanted || given_up) {
		return pick_encoders(target.canvas, canvas_video);
	}

	std::string encoder = main_encoder_id();
	youtube::PictureFacts facts;
	video_t *picture = options.youtube_video ? options.youtube_video() : nullptr;

	facts.hardware = youtube::is_hardware(encoder);
	facts.scaled = main_encoder_scaled();
	facts.nvenc = youtube::is_nvenc(encoder);
	facts.nvenc_active = facts.nvenc ? nvenc_active() : 0;
	facts.video_ready = picture != nullptr;

	youtube::Refusal refusal = youtube::picture_refusal(facts);
	Encoders encoders = refusal == youtube::Refusal::None ? picture_encoders(picture) : Encoders();

	if (refusal == youtube::Refusal::None && encoders.video == nullptr) {
		release_borrowed(encoders);
		refusal = youtube::Refusal::Encoder;
	}

	if (refusal != youtube::Refusal::None) {
		note_picture(target.id, {youtube::Picture::Fallback, refusal});
		obs_log(LOG_INFO, "multistream target %s: own picture gave way (%s)", target.id.c_str(),
			youtube::refusal_word(refusal));

		return pick_encoders(target.canvas, canvas_video);
	}

	note_picture(target.id, {youtube::Picture::Own, youtube::Refusal::None});

	return encoders;
}

/* start_shared — своя картинка не стартовала: та же цель на общей картинке. */
multistream::Result Multistream::start_shared(const stream::Target &target)
{
	note_picture(target.id, {youtube::Picture::Fallback, youtube::Refusal::Encoder});
	obs_log(LOG_INFO, "multistream target %s: own picture did not start, the shared one goes", target.id.c_str());

	return start_one(target);
}

/*
 * restart_shared — цель своей картинки остановилась сама с ошибкой кодирования, а эфир идёт: она стартует
 * снова на общей.
 *
 * Заметки:
 * - Ошибка кодирования — код `OBS_OUTPUT_ENCODE_ERROR` или 0: OBS гасит выход раньше, чем RTMP прочтёт свой
 *   `encode_error`. Своя картинка в этом эфире больше не пробуется.
 * - Обрыв связи или отказ ключа (другой код) кодировщик не чинит: цель остаётся оборванной, как любая, а
 *   своя картинка ждёт следующего старта.
 * - Старт заново (`StartWay::Restart`): цель шла в этом эфире, и тариф, суженный посреди эфира, её не держит.
 */
void Multistream::restart_shared(const std::string &id)
{
	int code = 0;

	{
		std::lock_guard<std::mutex> lock(mutex);
		auto known = codes.find(id);

		code = known != codes.end() ? known->second : 0;
	}

	if (id.empty() || !air_open || exiting || (code != 0 && code != ENCODE_ERROR)) {
		return;
	}

	std::vector<local::StoredTarget> list = targets();
	auto stored =
		std::find_if(list.begin(), list.end(), [&id](const local::StoredTarget &one) { return one.id == id; });

	if (stored != list.end() && stored->enabled) {
		note_picture(id, {youtube::Picture::Fallback, youtube::Refusal::Encoder});
		obs_log(LOG_INFO, "multistream target %s: own picture failed on air, the shared one goes", id.c_str());
		start_stored(*stored, StartWay::Restart);
	}
}

void Multistream::note_picture(const std::string &id, PictureNote note)
{
	std::lock_guard<std::mutex> lock(mutex);

	picture_notes[id] = note;
}

/*
 * picture_live — своя картинка цели для строки: идёт ли выход на своей, что вышло в этом эфире, а до
 * старта — план: уступит сразу программному кодировщику, иначе своя. Замок `mutex` уже взят.
 */
void Multistream::picture_live(const local::StoredTarget &target, local::Live &live)
{
	bool wanted = local::wants_picture(target) && options.own_picture_open && options.own_picture_open();
	auto known = picture_notes.find(target.id);
	auto going = running.find(target.id);
	bool hardware = !options.main_hardware || options.main_hardware();
	bool shared = going != running.end() && !going->second->own;
	bool noted = known != picture_notes.end() && known->second.picture == youtube::Picture::Fallback;

	if (!wanted) {
		return;
	}

	// цель идёт на общей картинке, хотя своя заказана: флаг открылся после старта, отказал кодек
	if (shared && !noted) {
		live.picture = youtube::Picture::Fallback;

		return;
	}

	if (known != picture_notes.end()) {
		live.picture = known->second.picture;
		live.refusal = known->second.refusal;

		return;
	}

	live.picture = hardware ? youtube::Picture::Own : youtube::Picture::Fallback;
	live.refusal = hardware ? youtube::Refusal::None : youtube::Refusal::Software;
}

bool Multistream::going_own()
{
	std::lock_guard<std::mutex> lock(mutex);

	return std::any_of(running.begin(), running.end(), [](const auto &entry) { return entry.second->own; });
}

} // namespace overlay
