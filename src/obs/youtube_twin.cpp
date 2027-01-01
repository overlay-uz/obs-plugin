/* SPDX-License-Identifier: GPL-2.0-or-later */

/*
 * Копия сцены — по образцу студийного режима OBS 32.0.4 (GPL-2.0-or-later): `obs_scene_duplicate` с частными
 * ссылками в `frontend/widgets/OBSBasic_Transitions.cpp` и `duplicate_item_data` в `libobs/obs-scene.c`.
 */

#include "youtube_twin.hpp"

#include <algorithm>
#include <cstring>

#include <plugin-support.h>

namespace overlay {

namespace {

const char *const BROWSER_KIND = "browser_source";
const char *const STRUCTURE_SIGNALS[] = {"item_add", "item_remove", "reorder", "refresh"};
const char *const ITEM_SIGNALS[] = {"item_visible", "item_transform"};

bool listed(const std::vector<std::string> &list, const std::string &value)
{
	return std::find(list.begin(), list.end(), value) != list.end();
}

std::string name_of(obs_source_t *source);
std::string filters_mark(obs_source_t *source);

/* url_of — адрес браузера из его настроек. */
std::string url_of(obs_source_t *source)
{
	obs_data_t *settings = obs_source_get_settings(source);
	std::string url = obs_data_get_string(settings, "url");

	obs_data_release(settings);

	return url;
}

/*
 * settings_copy — копия настроек источника, своя: `obs_source_get_settings` даёт живой объект оригинала.
 *
 * Заметки:
 * - Правка живого объекта переписала бы «Оверлей» стримера: OBS сохранил бы его с `out=youtube`, и
 *   после перезапуска основная картинка замолчала бы и показала YouTube в Twitch.
 */
obs_data_t *settings_copy(obs_source_t *source)
{
	obs_data_t *live = obs_source_get_settings(source);
	obs_data_t *copy = obs_data_create();

	obs_data_apply(copy, live);
	obs_data_release(live);

	return copy;
}

/* Builder — обход сцены программы в дерево для `youtube::plan_twin`. */
struct Builder {
	std::vector<youtube::Node> *items;
	int depth;
};

youtube::Node node_of(obs_source_t *source, int depth);

bool add_node(obs_scene_t *, obs_sceneitem_t *item, void *param)
{
	Builder *builder = static_cast<Builder *>(param);

	builder->items->push_back(node_of(obs_sceneitem_get_source(item), builder->depth + 1));

	return true;
}

/* node_of — источник как узел дерева; глубже предела на одну ступень — без элементов. */
youtube::Node node_of(obs_source_t *source, int depth)
{
	youtube::Node node;
	obs_scene_t *scene = obs_scene_from_source(source);
	obs_scene_t *group = obs_group_from_source(source);

	node.uuid = obs_source_get_uuid(source);

	if (std::strcmp(obs_source_get_id(source), BROWSER_KIND) == 0) {
		node.kind = youtube::Kind::Browser;
		node.url = url_of(source);

		return node;
	}

	if (scene == nullptr && group == nullptr) {
		return node;
	}

	node.kind = scene != nullptr ? youtube::Kind::Scene : youtube::Kind::Group;

	Builder builder = {&node.children, depth};

	if (depth <= youtube::DEPTH_LIMIT + 1) {
		obs_scene_enum_items(scene != nullptr ? scene : group, add_node, &builder);
	}

	return node;
}

/* collect — элементы сцены со ссылками, снизу вверх. */
bool collect(obs_scene_t *, obs_sceneitem_t *item, void *param)
{
	obs_sceneitem_addref(item);
	static_cast<std::vector<obs_sceneitem_t *> *>(param)->push_back(item);

	return true;
}

std::vector<obs_sceneitem_t *> items_of(obs_scene_t *scene)
{
	std::vector<obs_sceneitem_t *> found;

	obs_scene_enum_items(scene, collect, &found);

	return found;
}

void release_items(std::vector<obs_sceneitem_t *> &list)
{
	for (obs_sceneitem_t *item : list) {
		obs_sceneitem_release(item);
	}

	list.clear();
}

/* follow — место, обрезка и видимость элемента копии по оригиналу. */
void follow(obs_sceneitem_t *made, obs_sceneitem_t *original)
{
	obs_transform_info info = {};
	obs_sceneitem_crop crop = {};

	obs_sceneitem_get_info2(original, &info);
	obs_sceneitem_get_crop(original, &crop);
	obs_sceneitem_defer_update_begin(made);
	obs_sceneitem_set_info2(made, &info);
	obs_sceneitem_set_crop(made, &crop);
	obs_sceneitem_defer_update_end(made);
	obs_sceneitem_set_visible(made, obs_sceneitem_visible(original));
}

/* follow_transitions — переходы показа и скрытия элемента и их длительности: частные копии. */
void follow_transitions(obs_sceneitem_t *made, obs_sceneitem_t *original)
{
	for (bool show : {true, false}) {
		obs_source_t *transition = obs_sceneitem_get_transition(original, show);
		obs_source_t *copy = transition != nullptr
					     ? obs_source_duplicate(transition, name_of(transition).c_str(), true)
					     : nullptr;

		obs_sceneitem_set_transition(made, show, copy);
		obs_sceneitem_set_transition_duration(made, show,
						      obs_sceneitem_get_transition_duration(original, show));
		obs_source_release(copy);
	}
}

/* replaced — элемент копии с другим источником на том же месте: старый убран. */
obs_sceneitem_t *replaced(obs_scene_t *twin, obs_sceneitem_t *old_item, obs_source_t *source)
{
	obs_sceneitem_t *fresh = obs_scene_add(twin, source);

	if (fresh == nullptr) {
		return old_item;
	}

	follow(fresh, old_item);
	obs_sceneitem_set_blending_method(fresh, obs_sceneitem_get_blending_method(old_item));
	obs_sceneitem_set_blending_mode(fresh, obs_sceneitem_get_blending_mode(old_item));
	obs_sceneitem_set_scale_filter(fresh, obs_sceneitem_get_scale_filter(old_item));
	follow_transitions(fresh, old_item);
	obs_sceneitem_set_order_position(fresh, obs_sceneitem_get_order_position(old_item));
	obs_sceneitem_remove(old_item);

	return fresh;
}

/*
 * item_signature — то, чего сигналы сцены не говорят: источник, смешивание, масштабирование, у браузера — его
 * настройки и фильтры.
 */
std::string item_signature(obs_sceneitem_t *item)
{
	obs_source_t *source = obs_sceneitem_get_source(item);
	std::string text = obs_source_get_uuid(source);

	text += ":" + std::to_string(static_cast<int>(obs_sceneitem_get_blending_method(item)));
	text += ":" + std::to_string(static_cast<int>(obs_sceneitem_get_blending_mode(item)));
	text += ":" + std::to_string(static_cast<int>(obs_sceneitem_get_scale_filter(item)));

	if (std::strcmp(obs_source_get_id(source), BROWSER_KIND) == 0) {
		obs_data_t *settings = obs_source_get_settings(source);

		text += std::string(":") + obs_data_get_json(settings) + ":" + filters_mark(source);
		obs_data_release(settings);
	}

	return text + ";";
}

/* add_filter — фильтр в подпись: какой, включён ли и его настройки. */
void add_filter(obs_source_t *, obs_source_t *filter, void *param)
{
	std::string *text = static_cast<std::string *>(param);
	obs_data_t *settings = obs_source_get_settings(filter);

	*text += std::string("f:") + obs_source_get_uuid(filter) + (obs_source_enabled(filter) ? "+" : "-") +
		 obs_data_get_json(settings) + ";";
	obs_data_release(settings);
}

/* filters_mark — фильтры источника строкой: другая — близнец снимается заново. */
std::string filters_mark(obs_source_t *source)
{
	std::string text;

	obs_source_enum_filters(source, add_filter, &text);

	return text;
}

/* name_of — имя источника; у частного без имени — пусто. */
std::string name_of(obs_source_t *source)
{
	const char *name = obs_source_get_name(source);

	return name != nullptr ? name : "";
}

/*
 * differs — изменили бы эти настройки близнеца: его настройки с наложенными поверх `fresh` против его же.
 *
 * Заметки:
 * - Наложение, а не сравнение целиком: `obs_source_update` сливает настройки, и ключ, что у оригинала исчез,
 *   у близнеца остаётся — целое сравнение обновляло бы его каждую сверку.
 */
bool differs(obs_source_t *twin, obs_data_t *fresh)
{
	obs_data_t *current = obs_source_get_settings(twin);
	obs_data_t *merged = obs_data_create();
	bool changed = false;

	obs_data_apply(merged, current);
	obs_data_apply(merged, fresh);
	changed = std::string(obs_data_get_json(merged)) != obs_data_get_json(current);
	obs_data_release(merged);
	obs_data_release(current);

	return changed;
}

void on_structure(void *param, calldata_t *)
{
	TwinChange change;

	change.rebuild = true;
	static_cast<YoutubeTwin *>(param)->on_signal(change);
}

void on_item(void *param, calldata_t *data)
{
	obs_sceneitem_t *item = static_cast<obs_sceneitem_t *>(calldata_ptr(data, "item"));
	obs_scene_t *scene = item != nullptr ? obs_sceneitem_get_scene(item) : nullptr;
	TwinChange change;

	change.rebuild = scene == nullptr;

	if (scene != nullptr) {
		change.scene_uuid = obs_source_get_uuid(obs_scene_get_source(scene));
		change.item_id = obs_sceneitem_get_id(item);
	}

	static_cast<YoutubeTwin *>(param)->on_signal(change);
}

} // namespace

YoutubeTwin::YoutubeTwin(std::function<AppOrigin()> given) : origin(std::move(given)) {}

YoutubeTwin::~YoutubeTwin()
{
	clear();
}

void YoutubeTwin::listen(std::function<void(TwinChange change)> given)
{
	changed = std::move(given);
}

obs_source_t *YoutubeTwin::build(obs_source_t *program)
{
	youtube::TwinPlan plan = youtube::plan_twin(node_of(program, 0), origin());

	unwatch();
	forget_items();
	cut = plan.partial;
	watch(program);

	if (plan.scenes.empty() || obs_scene_from_source(program) == nullptr) {
		return obs_source_get_ref(program);
	}

	for (auto entry = browsers.begin(); entry != browsers.end();) {
		bool used = listed(plan.browsers, entry->first);

		if (!used) {
			obs_source_release(entry->second.source);
		}

		entry = used ? std::next(entry) : browsers.erase(entry);
	}

	obs_source_t *made = copy(program, plan);

	return made != nullptr ? made : obs_source_get_ref(program);
}

/*
 * copy — частная копия сцены с её элементами: наши браузеры и сцены на пути к ним заменены.
 *
 * Заметки:
 * - `obs_scene_duplicate` кладёт элементы в том же порядке: пара «оригинал — копия» — по месту в списке.
 */
obs_source_t *YoutubeTwin::copy(obs_source_t *original, const youtube::TwinPlan &plan)
{
	obs_scene_t *scene = obs_scene_from_source(original);
	std::string name = std::string(youtube::TWIN_PREFIX) + name_of(original);
	obs_scene_t *twin = obs_scene_duplicate(scene, name.c_str(), OBS_SCENE_DUP_PRIVATE_REFS);

	if (twin == nullptr) {
		return nullptr;
	}

	std::vector<obs_sceneitem_t *> from = items_of(scene);
	std::vector<obs_sceneitem_t *> made = items_of(twin);

	watch(original);
	copied.push_back(obs_source_get_uuid(original));

	for (size_t i = 0; i < from.size() && from.size() == made.size(); i++) {
		obs_sceneitem_t *kept = place(twin, from[i], made[i], plan);
		std::pair<std::string, int64_t> key = {obs_source_get_uuid(original), obs_sceneitem_get_id(from[i])};

		obs_sceneitem_addref(kept);
		items[key].push_back(kept);
	}

	cut = cut || from.size() != made.size();
	release_items(from);
	release_items(made);

	return obs_scene_get_source(twin);
}

/* place — элемент копии: близнец нашего браузера, копия сцены на пути к нему или сам элемент. */
obs_sceneitem_t *YoutubeTwin::place(obs_scene_t *twin, obs_sceneitem_t *original, obs_sceneitem_t *made,
				    const youtube::TwinPlan &plan)
{
	obs_source_t *source = obs_sceneitem_get_source(original);
	std::string uuid = obs_source_get_uuid(source);
	obs_source_t *swap = nullptr;

	if (listed(plan.browsers, uuid)) {
		swap = browser_twin(source);
	} else if (listed(plan.scenes, uuid) && obs_scene_from_source(source) != nullptr) {
		swap = copy(source, plan);
	}

	if (swap == nullptr) {
		return made;
	}

	obs_sceneitem_t *kept = replaced(twin, made, swap);

	obs_source_release(swap);

	return kept;
}

/*
 * browser_twin — частный близнец нашего браузера: те же настройки, `out=youtube`; новая ссылка.
 *
 * Заметки:
 * - Звук близнеца идёт через OBS (`reroute_audio`) и без дорожек микшера: иначе CEF играл бы его мимо
 *   OBS прямо в колонки стримера. Страница `out=youtube` и так молчит.
 */
obs_source_t *YoutubeTwin::browser_twin(obs_source_t *original)
{
	std::string uuid = obs_source_get_uuid(original);
	obs_data_t *settings = settings_copy(original);
	std::string url = youtube::twin_url(obs_data_get_string(settings, "url"));
	std::string filters = filters_mark(original);
	auto known = browsers.find(uuid);

	// фильтры оригинала сменились: копия фильтров у близнеца — разовая, его проще снять заново
	if (known != browsers.end() && known->second.filters != filters) {
		obs_source_release(known->second.source);
		browsers.erase(known);
		known = browsers.end();
	}

	obs_source_t *twin = known != browsers.end() ? known->second.source : nullptr;

	obs_data_set_string(settings, "url", url.c_str());
	obs_data_set_bool(settings, "reroute_audio", true);

	if (twin != nullptr && differs(twin, settings)) {
		obs_source_update(twin, settings);
	}

	if (twin == nullptr) {
		std::string name = std::string(youtube::TWIN_PREFIX) + name_of(original);

		twin = obs_source_create_private(BROWSER_KIND, name.c_str(), settings);

		if (twin != nullptr) {
			obs_source_copy_filters(twin, original);
		}
	}

	obs_data_release(settings);

	if (twin == nullptr) {
		return nullptr;
	}

	obs_source_set_audio_mixers(twin, 0);
	browsers[uuid] = {twin, filters};

	return obs_source_get_ref(twin);
}

bool YoutubeTwin::patch(const std::string &scene_uuid, int64_t item_id)
{
	if (!listed(copied, scene_uuid)) {
		return true;
	}

	auto known = items.find({scene_uuid, item_id});
	obs_source_t *source = obs_get_source_by_uuid(scene_uuid.c_str());
	obs_scene_t *scene = source != nullptr ? obs_scene_from_source(source) : nullptr;
	obs_sceneitem_t *original = scene != nullptr ? obs_scene_find_sceneitem_by_id(scene, item_id) : nullptr;
	bool done = known != items.end() && original != nullptr;

	for (obs_sceneitem_t *made : done ? known->second : std::vector<obs_sceneitem_t *>()) {
		follow(made, original);
	}

	obs_source_release(source);

	return done;
}

std::string YoutubeTwin::signature(obs_source_t *program)
{
	youtube::TwinPlan plan = youtube::plan_twin(node_of(program, 0), origin());
	std::string text = youtube::plan_signature(plan);

	for (const std::string &uuid : plan.scenes) {
		obs_source_t *source = obs_get_source_by_uuid(uuid.c_str());
		obs_scene_t *scene = source != nullptr ? obs_scene_from_source(source) : nullptr;
		std::vector<obs_sceneitem_t *> list = scene != nullptr ? items_of(scene)
								       : std::vector<obs_sceneitem_t *>();

		for (obs_sceneitem_t *item : list) {
			text += item_signature(item);
		}

		if (source != nullptr) {
			obs_source_enum_filters(source, add_filter, &text);
		}

		release_items(list);
		obs_source_release(source);
	}

	return text;
}

bool YoutubeTwin::partial() const
{
	return cut;
}

void YoutubeTwin::clear()
{
	unwatch();
	forget_items();

	for (auto &entry : browsers) {
		obs_source_release(entry.second.source);
	}

	browsers.clear();
	cut = false;
}

void YoutubeTwin::on_signal(TwinChange change)
{
	if (changed) {
		changed(std::move(change));
	}
}

/* watch — сигналы копируемой сцены; ссылка держится, пока подписка жива. */
void YoutubeTwin::watch(obs_source_t *scene)
{
	bool known = std::find(watched.begin(), watched.end(), scene) != watched.end();

	if (known) {
		return;
	}

	signal_handler_t *handler = obs_source_get_signal_handler(scene);

	for (const char *name : STRUCTURE_SIGNALS) {
		signal_handler_connect(handler, name, on_structure, this);
	}

	for (const char *name : ITEM_SIGNALS) {
		signal_handler_connect(handler, name, on_item, this);
	}

	watched.push_back(obs_source_get_ref(scene));
}

void YoutubeTwin::unwatch()
{
	for (obs_source_t *scene : watched) {
		signal_handler_t *handler = obs_source_get_signal_handler(scene);

		for (const char *name : STRUCTURE_SIGNALS) {
			signal_handler_disconnect(handler, name, on_structure, this);
		}

		for (const char *name : ITEM_SIGNALS) {
			signal_handler_disconnect(handler, name, on_item, this);
		}

		obs_source_release(scene);
	}

	watched.clear();
}

void YoutubeTwin::forget_items()
{
	for (auto &entry : items) {
		release_items(entry.second);
	}

	items.clear();
	copied.clear();
}

} // namespace overlay
