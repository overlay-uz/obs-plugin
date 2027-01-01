/* SPDX-License-Identifier: GPL-2.0-only */

/* Поиск и создание холста — по образцу Aitum Vertical (GPLv2 без «или позже»): лицензия файла — его. */

#include "vertical_canvas.hpp"

#include <cstring>

#include <QCoreApplication>
#include <QThread>

#include <obs-frontend-api.h>
#include <plugin-support.h>

#include "../core/frame.hpp"
#include "dual_format.hpp"
#include "frontend_gate.hpp"
#include "ui_call.hpp"
#include "vertical_scene.hpp"

namespace overlay {

namespace {

const std::chrono::milliseconds UI_WAIT = std::chrono::seconds(5);
const int PROCESSING_FAILED = 702; // obs-websocket: RequestProcessingFailed
const char *const CLEARING_WORDS = "the scene collection is changing or OBS is exiting";

Answer done(const std::string &data)
{
	Answer answer;

	answer.ready = true;
	answer.code = SUCCESS_CODE;
	answer.data = data;

	return answer;
}

Answer failure(int code, const char *comment)
{
	Answer answer;

	answer.ready = true;
	answer.code = code;
	answer.comment = comment;

	return answer;
}

/* refusal_words — слова отказа проверки сцены. */
const char *refusal_words(int code)
{
	if (code == vertical::NAME_TAKEN) {
		return "a source of our name is not our page";
	}

	return code == vertical::NOT_ON_PROGRAM ? "a feed is not on the program scene"
						: "a feed is not an input of the main canvas";
}

/* found_canvas — наш холст фронтенда со ссылкой; удалённый не считается. */
obs_canvas_t *found_canvas()
{
	obs_frontend_canvas_list list = {};
	obs_canvas_t *found = nullptr;

	obs_frontend_get_canvases(&list);

	for (size_t i = 0; i < list.canvases.num && found == nullptr; i++) {
		obs_canvas_t *each = list.canvases.array[i];
		bool ours = std::strcmp(obs_canvas_get_name(each), vertical::CANVAS_NAME) == 0;

		if (ours && !obs_canvas_removed(each)) {
			found = obs_canvas_get_ref(each);
		}
	}

	obs_frontend_canvas_list_free(&list);

	return found;
}

/* reset_video — видео холста: копия основного с базой и выходом 1080×1920. */
bool reset_video(obs_canvas_t *canvas)
{
	obs_video_info video = {};

	if (!obs_get_video_info(&video)) {
		return false;
	}

	video.base_width = vertical::WIDTH;
	video.base_height = vertical::HEIGHT;
	video.output_width = vertical::WIDTH;
	video.output_height = vertical::HEIGHT;

	return obs_canvas_reset_video(canvas, &video);
}

/* channel_is_ours — в канале 0 стоит наша сцена: вертикаль включена. */
bool channel_is_ours(obs_canvas_t *canvas)
{
	obs_scene_t *scene = our_scene(canvas);
	obs_source_t *channel = obs_canvas_get_channel(canvas, 0);
	bool ours = scene != nullptr && channel != nullptr && channel == obs_scene_get_source(scene);

	obs_source_release(channel);
	obs_scene_release(scene);

	return ours;
}

} // namespace

VerticalCanvas::~VerticalCanvas()
{
	*alive = false;
}

void VerticalCanvas::start(VerticalOptions given)
{
	options = std::move(given);
}

void VerticalCanvas::find()
{
	obs_canvas_t *fresh = found_canvas();
	obs_canvas_t *old = nullptr;
	bool lost = false;

	{
		std::lock_guard<std::mutex> lock(mutex);

		old = canvas;
		lost = old != nullptr && old != fresh;
		canvas = fresh;
	}

	if (lost && options.lost) {
		options.lost();
	}

	if (lost && options.picture) {
		options.picture(nullptr);
	}

	obs_canvas_release(old);

	if (options.origin) {
		quiet_ours(options.origin());
	}

	refresh_wanted();
}

/* shown — показывает ли канал нашу сцену сейчас (`vertical::shows_scene`). */
bool VerticalCanvas::shown(obs_scene_t *scene)
{
	vertical::ShowFacts facts;

	facts.scene = scene != nullptr;
	facts.wanted = options.wanted && options.wanted();
	facts.flag_open = options.flag_open && options.flag_open();

	return vertical::shows_scene(facts);
}

void VerticalCanvas::refresh_wanted()
{
	obs_scene_t *scene = gate() != vertical::Gate::Missing ? our_scene(canvas) : nullptr;

	heal();

	if (scene != nullptr) {
		obs_canvas_set_channel(canvas, 0, shown(scene) ? obs_scene_get_source(scene) : nullptr);
	}

	obs_scene_release(scene);
	follow_dual();
	tell_state();
}

void VerticalCanvas::follow_dual()
{
	if (clearing || !frontend_gate().open()) {
		return;
	}

	std::string uuid = gate() == vertical::Gate::Ready ? obs_canvas_get_uuid(canvas) : "";
	vertical::DualFacts facts = dual_facts(uuid);
	vertical::DualPlan plan = vertical::follow_plan(facts);

	if (!vertical::plan_writes(facts, plan)) {
		return;
	}

	apply_dual(facts, plan);
	obs_log(LOG_INFO, "the profile's extra canvas follows ours: %s",
		uuid.empty() ? "our canvas is gone" : "our canvas stands");

	if (options.dual_followed) {
		options.dual_followed();
	}
}

void VerticalCanvas::outputs_built(bool rebuilt)
{
	vertical::DualFacts facts = dual_facts("");

	facts.built_enabled = built_enabled;
	built_enabled = vertical::outputs_see(facts, rebuilt);
}

/*
 * heal — холст нашёлся без видео: вернуть его той же копией основного видео 1080×1920, что ставит
 * настройка; только поток интерфейса.
 *
 * Заметки:
 * - Находка при `FINISHED_LOADING` лечит холст до любого старта эфира: и цели 9:16, и двойной формат
 *   застают видео на месте. Перед стартом цели 9:16 лечение повторяется (`video`).
 * - Настройка не передаёт своих параметров видео, кроме размера: хранить их незачем.
 */
void VerticalCanvas::heal()
{
	bool busy = options.busy && options.busy();
	bool wanted = options.wanted && options.wanted();

	if (!wanted || !vertical::heals_video(gate(), busy)) {
		return;
	}

	bool healed = reset(canvas);

	obs_log(healed ? LOG_INFO : LOG_WARNING, "the vertical canvas had no video: %s",
		healed ? "reset it to 1080x1920" : "the reset failed");
}

void VerticalCanvas::program_changed()
{
	obs_scene_t *scene = gate() == vertical::Gate::Ready ? our_scene(canvas) : nullptr;

	if (scene == nullptr) {
		program.unwatch();
		feeds.clear();

		return;
	}

	std::vector<vertical::Feed> shown = feeds.empty() ? feeds_in(scene) : feeds;
	ProgramFacts facts = program_facts();

	show_feeds(scene, shown, facts.tree);
	program.watch(facts.scenes, [this] { queue_refresh(); });
	release_facts(facts);
	obs_scene_release(scene);
}

void VerticalCanvas::set_clearing(bool on)
{
	clearing = on;

	if (on) {
		program.unwatch();
	}
}

/* queue_refresh — сигнал сцены из любого потока: одна проверка в потоке интерфейса на пачку сигналов. */
void VerticalCanvas::queue_refresh()
{
	if (queued.exchange(true)) {
		return;
	}

	std::shared_ptr<std::atomic<bool>> living = alive;

	QMetaObject::invokeMethod(
		qApp,
		[this, living] {
			if (*living) {
				queued = false;
				program_changed();
			}
		},
		Qt::QueuedConnection);
}

void VerticalCanvas::drop()
{
	obs_canvas_t *old = nullptr;

	{
		std::lock_guard<std::mutex> lock(mutex);

		old = canvas;
		canvas = nullptr;
	}

	program.unwatch();

	if (old != nullptr && options.lost) {
		options.lost();
	}

	if (options.picture) {
		options.picture(nullptr);
	}

	obs_canvas_release(old);
}

video_t *VerticalCanvas::video()
{
	heal();

	return gate() == vertical::Gate::Ready ? obs_canvas_get_video(canvas) : nullptr;
}

Answer VerticalCanvas::setup(const vertical::Setup &setup)
{
	return ui_call([this,
			setup] { return clearing ? failure(PROCESSING_FAILED, CLEARING_WORDS) : setup_here(setup); },
		       UI_WAIT);
}

void VerticalCanvas::tell_state()
{
	std::string data;

	if (QThread::currentThread() == qApp->thread()) {
		data = state_here();
		tell_picture();
	}

	{
		std::lock_guard<std::mutex> lock(mutex);

		if (!data.empty()) {
			last_state = data;
		}

		data = last_state.empty() ? vertical::state_data(vertical::StateFacts()) : last_state;
	}

	options.event(vertical::STATE_EVENT, data);
}

/*
 * setup_here — холст, сцена и канал по просьбе; в потоке интерфейса.
 *
 * Заметки:
 * - Всё проверяется до первой правки: эфир (502), чужой источник под нашим именем (601), вход, которого
 *   нет (600) или который эфир не показывает (604), — и тогда в OBS не меняется ничего.
 * - Входы становятся видимы только проверкой эфира (`program_changed`), не самой настройкой.
 */
Answer VerticalCanvas::setup_here(const vertical::Setup &setup)
{
	vertical::Gate now = gate();

	if (!setup.on) {
		if (now == vertical::Gate::Missing) {
			return failure(vertical::NOT_FOUND, "no vertical canvas");
		}

		obs_canvas_set_channel(canvas, 0, nullptr);
		tell_state();

		return done(vertical::setup_answer(vertical::CanvasStep::Use, {}));
	}

	vertical::CanvasStep step = vertical::canvas_step(now, obs_frontend_streaming_active());

	if (step == vertical::CanvasStep::Refuse) {
		return failure(vertical::STREAM_RUNNING, "the canvas cannot be created or reset on air");
	}

	ScenePlan plan;
	int refusal = plan_scene(setup, options.origin(), plan);

	if (refusal != 0) {
		release_plan(plan);

		return failure(refusal, plan.parent_cut ? "a parent crops the feed" : refusal_words(refusal));
	}

	if (step == vertical::CanvasStep::Create) {
		obs_canvas_release(obs_frontend_add_canvas(vertical::CANVAS_NAME, nullptr, ACTIVATE | SCENE_REF));
		find();
	}

	bool wanted = options.wanted && options.wanted();
	bool ready = canvas != nullptr && (step == vertical::CanvasStep::Use || !wanted || reset(canvas));
	obs_scene_t *scene = ready ? build_scene(canvas, setup, plan) : nullptr;

	release_plan(plan);

	if (scene == nullptr) {
		find();

		return failure(PROCESSING_FAILED, "OBS did not make the vertical canvas");
	}

	feeds = setup.feeds;
	obs_scene_release(scene);
	refresh_wanted();

	if (options.ready) {
		options.ready();
	}
	find();
	program_changed();

	return done(vertical::setup_answer(step, plan.steps));
}

/*
 * dual_format — двойной формат в профиле; в потоке интерфейса.
 *
 * Заметки:
 * - «Выкл» не требует холста: улучшенное вещание, включённое плагином, выключается и тогда, когда
 *   стример удалил холст сам.
 */
Answer VerticalCanvas::dual_format(bool on)
{
	bool ready = gate() == vertical::Gate::Ready;

	if (clearing) {
		return failure(PROCESSING_FAILED, CLEARING_WORDS);
	}

	if (on && !ready) {
		return failure(vertical::NOT_FOUND, "no vertical canvas");
	}

	std::string uuid = ready ? obs_canvas_get_uuid(canvas) : "";
	vertical::DualFacts facts = dual_facts(uuid);

	facts.on = on;

	vertical::DualPlan plan = vertical::dual_plan(facts);
	Answer answer = apply_dual(facts, plan);

	tell_state();

	return answer;
}

VerticalCanvas::DualView VerticalCanvas::dual_view()
{
	DualView view;
	vertical::Gate now = gate();
	std::string uuid = now != vertical::Gate::Missing ? obs_canvas_get_uuid(canvas) : "";
	vertical::DualFacts facts = dual_facts(uuid);

	view.on = std::string(vertical::dual_word(facts)) == "on";
	view.waits = facts.waits;
	view.available = facts.has_multitrack_url && now == vertical::Gate::Ready;
	view.on_air = facts.streaming;
	view.own_enabled = facts.own && facts.enabled;
	view.service_ok = facts.has_multitrack_url;
	facts.built_enabled = built_enabled;
	view.restart = vertical::dual_waits_for_restart(facts);

	return view;
}

vertical::Gate VerticalCanvas::gate()
{
	vertical::CanvasFacts facts;

	facts.found = canvas != nullptr;
	facts.removed = canvas != nullptr && obs_canvas_removed(canvas);
	facts.has_video = canvas != nullptr && obs_canvas_has_video(canvas);

	return vertical::gate_of(facts);
}

/*
 * reset — видео холста 1080×1920; док «Вертикаль» отпускает холст раньше, чем OBS освободит старую смесь.
 *
 * Заметки:
 * - `obs_canvas_reset_video` освобождает старую смесь раньше, чем обнуляет её у холста: кадр дока в этот
 *   миг прочёл бы освобождённую память. Холст вернётся в док с ближайшим `tell_state`.
 */
bool VerticalCanvas::reset(obs_canvas_t *target)
{
	if (options.picture) {
		options.picture(nullptr);
	}

	return reset_video(target);
}

/*
 * tell_picture — доку «Вертикаль» холст, пока его канал показывает нашу сцену, и есть ли в ней входы
 * стримера; в потоке интерфейса.
 *
 * Заметки:
 * - Входы читаются из самой сцены (`feeds_in`): после перезапуска OBS настройки сервера ещё нет, а сцена есть.
 */
void VerticalCanvas::tell_picture()
{
	bool showing = gate() == vertical::Gate::Ready && channel_is_ours(canvas);
	obs_scene_t *scene = showing ? our_scene(canvas) : nullptr;
	bool none = scene != nullptr && feeds_in(scene).empty();

	obs_scene_release(scene);

	if (options.feedless) {
		options.feedless(none);
	}

	if (options.picture) {
		options.picture(showing ? canvas : nullptr);
	}
}

/* state_here — `OverlayVerticalState` сейчас; в потоке интерфейса. */
std::string VerticalCanvas::state_here()
{
	vertical::StateFacts facts;
	bool ready = gate() == vertical::Gate::Ready;
	std::string uuid = canvas != nullptr ? obs_canvas_get_uuid(canvas) : "";
	obs_scene_t *scene = our_scene(canvas);

	facts.ready = ready || gate() == vertical::Gate::NoVideo;
	facts.on = facts.ready && shown(scene);
	facts.scene = scene != nullptr;
	facts.dual_format = vertical::dual_word(dual_facts(uuid));
	obs_scene_release(scene);

	return vertical::state_data(facts);
}

} // namespace overlay
