/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "look_parts.hpp"

#include <chrono>

#include <QCoreApplication>
#include <QTimer>

#include <obs-module.h>
#include <plugin-support.h>

#include "../core/frame.hpp"
#include "../core/look_converge.hpp"
#include "../core/luma.hpp"
#include "look_files.hpp"
#include "look_filter.hpp"
#include "on_air.hpp"
#include "ui_call.hpp"

namespace overlay {

namespace {

const int PROCESSING_FAILED = 702; // obs-websocket: RequestProcessingFailed
const std::chrono::milliseconds UI_WAIT = std::chrono::seconds(5);
const int CLEAR_RETRY_MS = 500; // снятие ждёт конца идущего перехода

Answer failure(int code, const std::string &comment)
{
	Answer answer;

	answer.ready = true;
	answer.code = code;
	answer.comment = comment;

	return answer;
}

/* with_transition — переход списка интерфейса OBS по uuid в работу; нет такого — ничего. */
void with_transition(const std::string &uuid, const std::function<void(obs_source_t *transition)> &work)
{
	obs_frontend_source_list list = {};

	obs_frontend_get_transitions(&list);

	for (size_t i = 0; i < list.sources.num; i++) {
		obs_source_t *source = list.sources.array[i];

		if (uuid == obs_source_get_uuid(source)) {
			work(source);
		}
	}

	obs_frontend_source_list_free(&list);
}

std::vector<look::TransitionEntry> transitions_now()
{
	std::vector<look::TransitionEntry> entries;
	obs_frontend_source_list list = {};

	obs_frontend_get_transitions(&list);

	for (size_t i = 0; i < list.sources.num; i++) {
		obs_source_t *source = list.sources.array[i];
		const char *name = obs_source_get_name(source);

		entries.push_back(
			{obs_source_get_uuid(source), name != nullptr ? name : "", obs_source_get_id(source)});
	}

	obs_frontend_source_list_free(&list);

	return entries;
}

std::string current_uuid()
{
	obs_source_t *current = obs_frontend_get_current_transition();
	std::string uuid = current != nullptr ? obs_source_get_uuid(current) : "";

	obs_source_release(current);

	return uuid;
}

/* channel_running — идёт ли переход в канале 0 основного холста. */
bool channel_running()
{
	obs_source_t *output = obs_get_output_source(0);
	bool running = transitioning(output);

	obs_source_release(output);

	return running;
}

look::TransitionDoor transition_door()
{
	look::TransitionDoor door;

	door.list = transitions_now;
	door.current = current_uuid;
	door.running = channel_running;
	door.read = [](const std::string &uuid) {
		look::StingerSettings settings;

		with_transition(uuid, [&settings](obs_source_t *transition) {
			obs_data_t *data = obs_source_get_settings(transition);

			settings.path = obs_data_get_string(data, "path");
			settings.point_type = obs_data_get_int(data, "tp_type");
			settings.point = obs_data_get_int(data, "transition_point");
			obs_data_release(data);
		});

		return settings;
	};
	door.write = [](const std::string &uuid, const look::StingerSettings &settings) {
		with_transition(uuid, [&settings](obs_source_t *transition) {
			obs_data_t *patch = obs_data_create();

			obs_data_set_string(patch, "path", settings.path.c_str());
			obs_data_set_int(patch, "tp_type", settings.point_type);
			obs_data_set_int(patch, "transition_point", settings.point);
			obs_source_update(transition, patch);
			obs_data_release(patch);
		});
	};
	door.make_current = [](const std::string &uuid) {
		with_transition(uuid,
				[](obs_source_t *transition) { obs_frontend_set_current_transition(transition); });
	};

	return door;
}

/* filter_of — что стоит на источнике под нашим именем фильтра; новая ссылка на него или пусто. */
obs_source_t *filter_of(obs_source_t *source, look::FilterHere &here)
{
	obs_source_t *filter = source != nullptr ? obs_source_get_filter_by_name(source, look::FILTER_NAME) : nullptr;
	const char *kind = filter != nullptr ? obs_source_get_id(filter) : nullptr;

	here = source != nullptr ? look::FilterHere::None : look::FilterHere::NoSource;

	if (filter != nullptr) {
		bool ours = kind != nullptr && std::string(kind) == look::FILTER_KIND;

		here = ours ? look::FilterHere::Ours : look::FilterHere::Foreign;
	}

	return filter;
}

look::FilterHere filter_here(const std::string &source_uuid)
{
	obs_source_t *source = obs_get_source_by_uuid(source_uuid.c_str());
	look::FilterHere here = look::FilterHere::None;
	obs_source_t *filter = filter_of(source, here);

	obs_source_release(filter);
	obs_source_release(source);

	return here;
}

bool is_camera(const std::string &source_uuid)
{
	obs_source_t *source = obs_get_source_by_uuid(source_uuid.c_str());
	const char *kind = source != nullptr ? obs_source_get_unversioned_id(source) : nullptr;
	bool camera = kind != nullptr && is_camera_kind(kind);

	obs_source_release(source);

	return camera;
}

/* put_filter — наш фильтр на камере: обновить, а нет его — поставить; ложь — эффект в этом OBS не собрался. */
bool put_filter(const look::Camera &camera)
{
	obs_source_t *source = obs_get_source_by_uuid(camera.source_uuid.c_str());
	look::FilterHere here = look::FilterHere::None;
	obs_source_t *filter = filter_of(source, here);
	obs_data_t *settings = obs_data_create();

	obs_data_set_string(settings, "effect", camera.effect.c_str());
	obs_data_set_double(settings, "strength", camera.strength);

	if (here == look::FilterHere::Ours) {
		obs_source_update(filter, settings);
	} else if (here == look::FilterHere::None && source != nullptr) {
		obs_source_t *made = obs_source_create(look::FILTER_KIND, look::FILTER_NAME, settings, nullptr);

		obs_source_filter_add(source, made);
		obs_source_release(made);
	}

	obs_data_release(settings);
	obs_source_release(filter);
	obs_source_release(source);

	return look::effect_works();
}

/* remove_filter — убрать фильтр нашего имени, только если он и нашего вида. */
void remove_filter(const std::string &source_uuid)
{
	obs_source_t *source = obs_get_source_by_uuid(source_uuid.c_str());
	look::FilterHere here = look::FilterHere::None;
	obs_source_t *filter = filter_of(source, here);

	if (here == look::FilterHere::Ours) {
		obs_source_filter_remove(source, filter);
	}

	obs_source_release(filter);
	obs_source_release(source);
}

look::CameraDoor camera_door()
{
	look::CameraDoor door;

	door.camera = is_camera;
	door.filter = filter_here;
	door.put = put_filter;
	door.remove = remove_filter;

	return door;
}

} // namespace

/* collection_now — имя загруженной коллекции сцен: по нему лежит своё в `lookOwn`. */
std::string collection_now()
{
	char *name = obs_frontend_get_current_scene_collection();
	std::string copy = name != nullptr ? name : "";

	bfree(name);

	return copy;
}

LookParts::LookParts(Store &given)
	: store(given),
	  downloads(std::make_unique<look::StingerDownloads>(look::download_options()))
{
}

LookParts::~LookParts()
{
	downloads->stop();
}

look::LookHandlers LookParts::handlers()
{
	look::LookHandlers given;

	given.open = [this] {
		return open.load();
	};
	given.apply = [this](const look::Ask &ask) {
		return apply(ask);
	};

	return given;
}

void LookParts::take_flag(bool now_open)
{
	std::shared_ptr<std::atomic<bool>> living = alive;

	open = now_open;
	QMetaObject::invokeMethod(
		qApp,
		[this, living] {
			if (*living) {
				clear_if_due();
			}
		},
		Qt::QueuedConnection);
}

void LookParts::on_edited(std::function<void()> given)
{
	edited = std::move(given);
}

/*
 * on_frontend_event — загрузка, конец эфира, смена коллекции и выход.
 *
 * Заметки:
 * - Пришла другая коллекция — сходимся к последнему желаемому снова: у неё свои переходы и источники.
 * - На выходе загрузка обрывается флагом и не держит закрытие OBS.
 */
void LookParts::on_frontend_event(enum obs_frontend_event event)
{
	if (event == OBS_FRONTEND_EVENT_FINISHED_LOADING) {
		open = store.config().room_flags.look_obs;
		loaded = true;
	}

	if (event == OBS_FRONTEND_EVENT_EXIT) {
		loaded = false;
		*alive = false;
		downloads->stop();
	}

	if (event == OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGED) {
		follow_collection();
	}

	bool clearing_moment = event == OBS_FRONTEND_EVENT_FINISHED_LOADING ||
			       event == OBS_FRONTEND_EVENT_STREAMING_STOPPED ||
			       event == OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGED;

	if (clearing_moment) {
		clear_if_due();
	}
}

/*
 * apply — из потока запросов: файл стингера из фоновой загрузки, затем схождение в потоке интерфейса.
 *
 * Заметки:
 * - Файл ещё грузится — переход `busy`, камера сходится как обычно; сервер пришлёт снова.
 * - Отказ файла (размер, хэш) — 903, как у разбора; сбой сети или диска — 702 один раз, и загрузка уже идёт заново.
 */
Answer LookParts::apply(const look::Ask &ask)
{
	if (!loaded) {
		return failure(PROCESSING_FAILED, "OBS is still loading or exiting");
	}

	look::FileAnswer file;

	file.state = look::FileState::Ready;

	if (ask.transition.has_value()) {
		file = downloads->ask(*ask.transition);
	}

	if (file.state == look::FileState::Refused) {
		return failure(LIMIT_CODE, file.words);
	}

	if (file.state == look::FileState::Failed) {
		return failure(PROCESSING_FAILED, file.words);
	}

	std::shared_ptr<Converged> words = std::make_shared<Converged>();
	std::string path = file.path;
	Answer answer = ui_call(
		[this, ask, path, words] {
			*words = converge(ask, path);

			Answer done;

			done.ready = true;
			done.code = SUCCESS_CODE;
			done.data = look::answer_data(words->transition, words->camera);

			return done;
		},
		UI_WAIT);

	if (answer.code == SUCCESS_CODE && words->transition == look::TransitionWord::Set) {
		look::CacheNow cache;

		cache.current_sha256 = ask.transition->sha256;
		cache.downloading = downloads->running();
		look::prune_cache(cache);
	}

	return answer;
}

/*
 * converge — шаги ядра над переходами и фильтрами загруженной коллекции; своё — в `config.json` по коллекции.
 * Поток интерфейса.
 *
 * Заметки:
 * - Стингер просьбы без файла (он ещё грузится) — переход `busy`, переходы не трогаются.
 */
LookParts::Converged LookParts::converge(const look::Ask &ask, const std::string &file)
{
	std::string collection = collection_now();
	look::Own own = store.config().look_own;
	look::CollectionOwn part = look::own_in(own, collection);
	std::optional<look::StingerSettings> wanted;
	bool downloading = ask.transition.has_value() && file.empty();
	Converged words;

	if (ask.transition.has_value()) {
		look::StingerSettings settings;

		settings.path = file;
		settings.point = ask.transition->cut_ms;
		wanted = settings;
	}

	if (downloading) {
		words.transition = look::TransitionWord::Busy;
	} else {
		look::TransitionResult transition =
			look::converge_transition(wanted, part.transition, transition_door());

		words.transition = transition.word;
		part.transition = transition.own;
	}

	look::CameraResult camera = look::converge_camera(ask.camera, part.camera_source, camera_door());

	words.camera = camera.word;
	part.camera_source = camera.own;
	store.save_look_own(look::with_own(own, collection, part));
	last = Desired{ask, file};

	if (words.transition != look::TransitionWord::Busy && edited) {
		edited();
	}

	return words;
}

/* follow_collection — пришла другая коллекция: открытый флаг сходится к последнему желаемому и в ней. */
void LookParts::follow_collection()
{
	if (!loaded) {
		return;
	}

	if (open && last.has_value()) {
		converge(last->ask, last->file);
	}
}

/* clear_if_due — флаг закрыт и своё в этой коллекции стоит: снять вне эфира; переход идёт — ещё раз через полсекунды. */
void LookParts::clear_if_due()
{
	if (!loaded) {
		return;
	}

	look::CollectionOwn part = look::own_in(store.config().look_own, collection_now());
	look::FlagClear due = look::flag_clear(open, obs_frontend_streaming_active(), part);

	if (due != look::FlagClear::Now) {
		return;
	}

	std::shared_ptr<std::atomic<bool>> living = alive;

	if (converge(look::Ask(), "").transition != look::TransitionWord::Busy) {
		obs_log(LOG_INFO, "the room flag lookObs is off: the look's parts are cleared");

		return;
	}

	QTimer::singleShot(CLEAR_RETRY_MS, qApp, [this, living] {
		if (*living) {
			clear_if_due();
		}
	});
}

} // namespace overlay
