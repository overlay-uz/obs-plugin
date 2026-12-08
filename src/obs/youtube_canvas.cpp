/* SPDX-License-Identifier: GPL-2.0-or-later */

/* Холст и переход — по образцу фронтенда OBS 32.0.4 (GPL-2.0-or-later): `OBSBasic_Transitions.cpp`, `OBSCanvas.cpp`. */

#include "youtube_canvas.hpp"

#include <QCoreApplication>
#include <QTimer>
#include <QWidget>

#include <plugin-support.h>

namespace overlay {

namespace {

const int CHECK_MS = 5000; // сверка двойника со сценой программы
const int RETRY_MS = 100;  // пересборка ждёт конца своего перехода
const char *const CUT_KIND = "cut_transition";

void on_transition_start(void *param, calldata_t *)
{
	static_cast<YoutubeCanvas *>(param)->on_transition();
}

/* facts_of — видео OBS как факты ядра. */
youtube::VideoFacts facts_of(const obs_video_info &video)
{
	youtube::VideoFacts facts;

	facts.base_width = video.base_width;
	facts.base_height = video.base_height;
	facts.output_width = video.output_width;
	facts.output_height = video.output_height;
	facts.fps_num = video.fps_num;
	facts.fps_den = video.fps_den;
	facts.format = static_cast<int>(video.output_format);
	facts.colorspace = static_cast<int>(video.colorspace);
	facts.range = static_cast<int>(video.range);

	return facts;
}

/* transitioning — идёт ли переход сейчас; перехода нет — нет. */
bool transitioning(obs_source_t *transition)
{
	float time = transition != nullptr ? obs_transition_get_time(transition) : 0.0f;

	return time > 0.0f && time < 1.0f;
}

/*
 * program_now — что показывает канал 0 основного холста: сцена назначения его перехода (в студийном режиме —
 * её частная копия); затемнение («Fade to Black») — пусто. Новая ссылка.
 */
obs_source_t *program_now()
{
	obs_source_t *output = obs_get_output_source(0);

	if (output == nullptr || obs_source_get_type(output) != OBS_SOURCE_TYPE_TRANSITION) {
		return output;
	}

	obs_source_t *active = obs_transition_get_active_source(output);

	obs_source_release(output);

	return active;
}

/* signature_of — сцена программы и подпись её двойника; затемнение — своё слово. */
std::string signature_of(obs_source_t *program, YoutubeTwin &twin)
{
	return program != nullptr ? std::string(obs_source_get_uuid(program)) + "|" + twin.signature(program)
				  : std::string("black");
}

/* transition_mark — какой переход OBS и с какими настройками: другая метка — своя копия заново. */
std::string transition_mark(obs_source_t *transition)
{
	if (transition == nullptr) {
		return "";
	}

	obs_data_t *settings = obs_source_get_settings(transition);
	std::string mark = std::string(obs_source_get_uuid(transition)) + "|" + obs_data_get_json(settings);

	obs_data_release(settings);

	return mark;
}

} // namespace

YoutubeCanvas::YoutubeCanvas() = default;

YoutubeCanvas::~YoutubeCanvas()
{
	*alive = false;
}

void YoutubeCanvas::start(YoutubeOptions given)
{
	options = std::move(given);
	twin = std::make_unique<YoutubeTwin>(options.origin);
	twin->listen([this](TwinChange change) { on_change(std::move(change)); });
	timer = new QTimer(static_cast<QWidget *>(obs_frontend_get_main_window()));
	QObject::connect(timer, &QTimer::timeout, timer, [this] { check(); });
	timer->start(CHECK_MS);
}

void YoutubeCanvas::refresh()
{
	bool wanted = !clearing && options.wanted && options.wanted();
	bool busy = options.busy && options.busy();

	if (canvas != nullptr && !busy && (!wanted || !matches_main())) {
		remove();
	}

	if (wanted && canvas == nullptr) {
		create();
	}
}

video_t *YoutubeCanvas::video()
{
	refresh();

	return canvas != nullptr && matches_main() ? obs_canvas_get_video(canvas) : nullptr;
}

youtube::CanvasFacts YoutubeCanvas::facts()
{
	youtube::CanvasFacts facts;

	facts.ready = ready;
	facts.partial = partial;

	return facts;
}

/*
 * create — холст с видео основного, свой переход в канале 0 и двойник сцены программы.
 *
 * Заметки:
 * - Холст создаётся сразу с видео: `obs_canvas_reset_video` отказывает, пока идёт хоть один выход
 *   OBS (запись, буфер повтора), а создание с видео этой проверки не делает.
 */
void YoutubeCanvas::create()
{
	obs_video_info video = {};

	if (!obs_get_video_info(&video)) {
		return;
	}

	canvas = obs_canvas_create_private(youtube::CANVAS_NAME, &video, ACTIVATE);

	if (canvas == nullptr || !obs_canvas_has_video(canvas)) {
		obs_log(LOG_WARNING, "the YouTube canvas was not made");
		obs_canvas_release(canvas);
		canvas = nullptr;

		return;
	}

	transition = make_transition();
	obs_canvas_set_channel(canvas, 0, transition);
	hook();
	rebuild(false);
	ready = true;
	obs_log(LOG_INFO, "the YouTube canvas is up");

	if (options.picture) {
		options.picture(canvas);
	}

	if (options.changed) {
		options.changed();
	}
}

/* remove — док отпускает холст первым, затем канал, переход, двойник и сам холст. */
void YoutubeCanvas::remove()
{
	if (options.picture) {
		options.picture(nullptr);
	}

	unhook();
	obs_canvas_set_channel(canvas, 0, nullptr);
	obs_source_release(transition);
	transition = nullptr;
	twin->clear();
	obs_canvas_remove(canvas);
	obs_canvas_release(canvas);
	canvas = nullptr;
	ready = false;
	partial = false;
	last_signature.clear();
	obs_log(LOG_INFO, "the YouTube canvas is down");

	if (options.changed) {
		options.changed();
	}
}

/*
 * make_transition — частная копия текущего перехода OBS по размеру холста; перехода нет — срез.
 *
 * Заметки:
 * - Копия, а не сам переход: переход OBS уже стоит в канале основного холста и ведёт его сцены.
 */
obs_source_t *YoutubeCanvas::make_transition()
{
	obs_source_t *current = obs_frontend_get_current_transition();
	obs_source_t *made = current != nullptr ? obs_source_duplicate(current, youtube::TRANSITION_NAME, true)
						: nullptr;
	obs_video_info video = {};

	// вид `DO_NOT_DUPLICATE` отдаёт сам переход OBS, а он уже ведёт основной холст: тогда срез
	if (made == nullptr || made == current) {
		obs_source_release(made);
		made = obs_source_create_private(CUT_KIND, youtube::TRANSITION_NAME, nullptr);
	}

	copied_mark = transition_mark(current);

	if (made != nullptr && obs_canvas_get_video_info(canvas, &video)) {
		obs_transition_set_size(made, video.base_width, video.base_height);
	}

	if (made != nullptr && current != nullptr && obs_source_get_type(current) == OBS_SOURCE_TYPE_TRANSITION) {
		obs_transition_set_alignment(made, obs_transition_get_alignment(current));
		obs_transition_set_scale_type(made, obs_transition_get_scale_type(current));
	}

	obs_source_release(current);

	return made;
}

/*
 * rebuild — двойник сцены программы в свой переход: переходом (`animated`) или сразу.
 *
 * Заметки:
 * - Пока свой переход идёт, сборка ждёт его конца: иначе `obs_transition_set` оборвал бы его.
 * - Сцена — то, что показывает канал 0 (`program_now`): программа фронтенда меняется только в конце
 *   перехода, а в студийном режиме она — оригинал, не её частная копия в эфире. Затемнение — пустой канал.
 */
void YoutubeCanvas::rebuild(bool animated)
{
	if (canvas == nullptr || transition == nullptr || clearing) {
		return;
	}

	if (!animated && transitioning(transition)) {
		later([this] { rebuild(false); }, RETRY_MS);

		return;
	}

	obs_source_t *program = program_now();
	obs_source_t *made = program != nullptr ? twin->build(program) : nullptr;
	bool started = animated &&
		       obs_transition_start(transition, OBS_TRANSITION_MODE_AUTO,
					    static_cast<uint32_t>(obs_frontend_get_transition_duration()), made);

	obs_source_t *shown = obs_transition_get_active_source(transition);

	// тот же источник заново не ставится: `obs_transition_set` перезапустил бы его показ
	if (!started && shown != made) {
		obs_transition_set(transition, made);
	}

	obs_source_release(shown);

	last_signature = signature_of(program, *twin);
	obs_source_release(made);
	obs_source_release(program);

	bool was = partial.exchange(twin->partial());

	if (was != partial && options.changed) {
		options.changed();
	}
}

/*
 * check — раз в 5 с: нужен ли холст, тот ли переход слушается, не правился ли переход OBS и сходится ли
 * двойник со сценой программы.
 */
void YoutubeCanvas::check()
{
	if (clearing) {
		return;
	}

	refresh();

	if (canvas == nullptr) {
		return;
	}

	obs_source_t *output = obs_get_output_source(0);
	obs_source_t *current = obs_frontend_get_current_transition();
	bool moved = output != hooked;
	bool edited = transition_mark(current) != copied_mark;

	obs_source_release(current);
	obs_source_release(output);

	if (moved) {
		hook();
	}

	if (edited && !transitioning(transition)) {
		swap_transition();
	}

	obs_source_t *program = program_now();
	std::string now = signature_of(program, *twin);

	obs_source_release(program);

	if (!transitioning(transition) && now != last_signature) {
		rebuild(false);
	}
}

/* swap_transition — переход OBS сменился: своя копия нового, с тем же двойником на экране. */
void YoutubeCanvas::swap_transition()
{
	obs_source_t *fresh = make_transition();
	obs_source_t *shown = obs_transition_get_active_source(transition);

	if (fresh == nullptr) {
		obs_source_release(shown);

		return;
	}

	obs_transition_set(fresh, shown);
	obs_canvas_set_channel(canvas, 0, fresh);
	obs_source_release(shown);
	obs_source_release(transition);
	transition = fresh;
}

/* hook — слушать старт перехода в канале 0 основного холста; прежний отпускается. */
void YoutubeCanvas::hook()
{
	unhook();
	hooked = obs_get_output_source(0);

	if (hooked != nullptr && obs_source_get_type(hooked) == OBS_SOURCE_TYPE_TRANSITION) {
		signal_handler_connect(obs_source_get_signal_handler(hooked), "transition_start", on_transition_start,
				       this);
	}
}

void YoutubeCanvas::unhook()
{
	if (hooked != nullptr) {
		signal_handler_disconnect(obs_source_get_signal_handler(hooked), "transition_start",
					  on_transition_start, this);
	}

	obs_source_release(hooked);
	hooked = nullptr;
}

bool YoutubeCanvas::matches_main()
{
	obs_video_info main = {};
	obs_video_info mine = {};
	bool known = obs_get_video_info(&main) && canvas != nullptr && obs_canvas_get_video_info(canvas, &mine);

	return known && youtube::same_video(facts_of(mine), facts_of(main));
}

void YoutubeCanvas::on_transition()
{
	later([this] { rebuild(true); }, 0);
}

/* on_change — правка элемента сразу, пересборка — одна на пачку сигналов. */
void YoutubeCanvas::on_change(TwinChange change)
{
	if (change.rebuild && rebuild_queued.exchange(true)) {
		return;
	}

	later(
		[this, change] {
			bool patched = !change.rebuild && twin->patch(change.scene_uuid, change.item_id);

			if (change.rebuild) {
				rebuild_queued = false;
			}

			if (!patched) {
				rebuild(false);
			}
		},
		0);
}

/*
 * later — работа в потоке интерфейса: сразу в очередь или через `delay_ms`; плагина уже нет — ничего.
 *
 * Заметки:
 * - Сигналы libobs зовутся из его потоков: очередь — `invokeMethod`, а таймер ставится только из потока
 *   интерфейса (повтор сборки).
 */
void YoutubeCanvas::later(std::function<void()> work, int delay_ms)
{
	std::shared_ptr<std::atomic<bool>> living = alive;
	auto guarded = [living, work] {
		if (*living) {
			work();
		}
	};

	if (delay_ms > 0) {
		QTimer::singleShot(delay_ms, qApp, guarded);

		return;
	}

	QMetaObject::invokeMethod(qApp, guarded, Qt::QueuedConnection);
}

/*
 * on_frontend_event — коллекция уходит: двойник и переход отпускают её сцены до `ClearSceneData`;
 * пришла — холст и двойник снова. Выход OBS убирает всё, пока графика жива.
 */
void YoutubeCanvas::on_frontend_event(enum obs_frontend_event event)
{
	bool leaving = event == OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGING ||
		       event == OBS_FRONTEND_EVENT_SCENE_COLLECTION_CLEANUP;
	bool loaded = event == OBS_FRONTEND_EVENT_FINISHED_LOADING ||
		      event == OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGED;

	if (leaving) {
		clearing = true;
	}

	if (leaving && canvas != nullptr) {
		obs_transition_set(transition, nullptr);
		twin->clear();
		unhook();
	}

	if (event == OBS_FRONTEND_EVENT_EXIT) {
		clearing = true;

		if (canvas != nullptr) {
			remove();
		}
	}

	if (loaded) {
		clearing = false;
		refresh();
	}

	if (loaded && canvas != nullptr) {
		hook();
		swap_transition();
		rebuild(false);
	}

	if (event == OBS_FRONTEND_EVENT_PROFILE_CHANGED) {
		refresh();
	}

	// студийный режим ставит в канал 0 копию программы и шлёт только своё событие, без смены сцены
	bool studio = event == OBS_FRONTEND_EVENT_STUDIO_MODE_ENABLED ||
		      event == OBS_FRONTEND_EVENT_STUDIO_MODE_DISABLED;

	if (studio || event == OBS_FRONTEND_EVENT_TRANSITION_CHANGED || event == OBS_FRONTEND_EVENT_SCENE_CHANGED) {
		check();
	}
}

} // namespace overlay
