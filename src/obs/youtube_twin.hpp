/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include <obs.h>

#include "../core/url.hpp"
#include "../core/youtube_canvas.hpp"

namespace overlay {

/* TwinChange — сигнал сцены, что копирует двойник: перестроить его или поправить один элемент. */
struct TwinChange {
	bool rebuild = false;
	std::string scene_uuid; // сцена элемента для правки
	int64_t item_id = 0;
};

/*
 * YoutubeTwin — двойник сцены программы для холста «Overlay · YouTube»: копия OBS
 * (`obs_scene_duplicate`, частные ссылки), где наши страницы заменены близнецами с `out=youtube`.
 *
 * Заметки:
 * - Копия — тем же вызовом, каким OBS делает сцену студийного режима: место, обрезка, видимость,
 *   смешивание, фильтры сцены и переходы элементов приходят сами, а источники стримера — общие.
 * - Сигналы копируемых сцен зовутся из потоков libobs: `changed` получает только uuid сцены и id
 *   элемента, а правка и пересборка идут в потоке интерфейса.
 * - Близнецы-браузеры частные и живут, пока жив двойник: пересборка их не перезагружает.
 */
class YoutubeTwin {
public:
	explicit YoutubeTwin(std::function<AppOrigin()> origin);
	~YoutubeTwin();

	YoutubeTwin(const YoutubeTwin &) = delete;
	YoutubeTwin &operator=(const YoutubeTwin &) = delete;

	/* listen — кому сказать о сигнале сцены; из любого потока. */
	void listen(std::function<void(TwinChange change)> changed);

	/*
	 * build — двойник сцены `program`: новая ссылка; без наших страниц — сама сцена. Поток интерфейса.
	 *
	 * Заметки:
	 * - Прежние копии отпускаются: их держит только канал холста, пока он их показывает.
	 */
	obs_source_t *build(obs_source_t *program);

	/* patch — элемент копии по оригиналу: место, обрезка, видимость; сцена без копии — ничего. Ложь — пересобрать. */
	bool patch(const std::string &scene_uuid, int64_t item_id);

	/* signature — план, свойства копируемых элементов и фильтры их сцен сейчас: другая подпись — пересобрать. */
	std::string signature(obs_source_t *program);

	/* partial — двойник без части наших страниц (группа, глубина, предел близнецов). */
	bool partial() const;

	/* clear — снять сигналы, отпустить копии и близнецов: коллекция меняется или OBS выходит. */
	void clear();

	/* on_signal — сигнал сцены из потока libobs. */
	void on_signal(TwinChange change);

private:
	obs_source_t *copy(obs_source_t *original, const youtube::TwinPlan &plan);
	obs_sceneitem_t *place(obs_scene_t *twin, obs_sceneitem_t *original, obs_sceneitem_t *made,
			       const youtube::TwinPlan &plan);
	obs_source_t *browser_twin(obs_source_t *original);
	void watch(obs_source_t *scene);
	void unwatch();
	void forget_items();

	std::function<AppOrigin()> origin; // чьи страницы наши
	std::function<void(TwinChange change)> changed;
	/* BrowserTwin — близнец браузера со своей ссылкой и меткой фильтров оригинала, с которых он снят. */
	struct BrowserTwin {
		obs_source_t *source = nullptr;
		std::string filters;
	};

	std::map<std::string, BrowserTwin> browsers;                                     // uuid оригинала → близнец
	std::map<std::pair<std::string, int64_t>, std::vector<obs_sceneitem_t *>> items; // оригинал → его копии
	std::vector<obs_source_t *> watched; // сцена программы и копируемые, со ссылками
	std::vector<std::string> copied;     // uuid сцен, у которых есть копия
	bool cut = false;                    // последний план — `partial`
};

} // namespace overlay
