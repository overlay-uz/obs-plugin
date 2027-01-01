/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "cover.hpp"

#include <algorithm>
#include <iterator>
#include <map>

namespace overlay::cover {

namespace {

const double SLACK = 1; // пикселей: игра короче холста на пиксель — щель, которой в эфире не видно

/* BITBLT, CUSTOM, ARGB — значения настроек захвата OBS: `METHOD_BITBLT`, `ResType_Custom`, `VideoFormat::ARGB`. */
const int BITBLT = 1;
const int CUSTOM = 1;
const int ARGB = 100;

/*
 * PICTURE_KINDS — виды источников, чья картинка закрывает собой то, что под ней.
 *
 * Заметки:
 * - `xshm_input_v2` — экран Linux: его ставит проверка плагина в настоящем OBS.
 */
const char *const PICTURE_KINDS[] = {
	"game_capture", "monitor_capture", "window_capture", "dshow_input", "xshm_input_v2",
};

/* KEEPING_FILTERS — фильтры, что не трогают ни прозрачность, ни место картинки; у версии OBS свой id. */
const char *const KEEPING_FILTERS[] = {
	"sharpness_filter", "sharpness_filter_v2", "clut_filter",
	"gpu_delay",        "async_delay_filter",  "hdr_tonemap_filter",
};

/* Place — где на холсте стоит источник и закрывает ли он то, что под ним; порядок в списке — снизу вверх. */
struct Place {
	std::string name;
	bool ours = false;
	bool known = true; // ложно — фильтр или обрезка на пути двигают картинку, и где она, неизвестно
	bool covers = false;
	Shape shape;
};

/* Path — что над элементом: собрать место его картинки и цел ли к ней путь. */
struct Path {
	std::vector<const Item *> holders; // от холста вниз
	Size canvas;
};

/* Seen — места одного холста; `unknown` — часть сцены прочесть не удалось. */
struct Seen {
	std::vector<Place> places;
	bool unknown = false;
};

template<size_t Count> bool listed(const char *const (&list)[Count], const std::string &value)
{
	return std::find(std::begin(list), std::end(list), value) != std::end(list);
}

/* keeps — фильтр оставляет картинку непрозрачной и на месте. */
bool keeps(const Filter &filter)
{
	if (!filter.enabled || !filter.video) {
		return true;
	}

	if (filter.id == "color_filter") {
		return filter.opacity >= 100;
	}

	if (filter.id == "color_filter_v2") {
		return filter.opacity >= 1;
	}

	return listed(KEEPING_FILTERS, filter.id);
}

bool all_keep(const Item &item)
{
	return std::all_of(item.filters.begin(), item.filters.end(), keeps);
}

bool cropped(const Item &item)
{
	return item.crop.left != 0 || item.crop.top != 0 || item.crop.right != 0 || item.crop.bottom != 0;
}

/*
 * opaque_kind — картинка этого захвата непрозрачна.
 *
 * Заметки:
 * - Окно — только через BitBlt: захват Windows Graphics Capture OBS рисует со смешиванием, и прозрачное окно
 *   показало бы «Фон», а способ «Авто» выбирает его сам.
 */
bool opaque_kind(const Item &item)
{
	if (item.kind == "window_capture") {
		return item.traits.method == BITBLT;
	}

	bool alpha_format = item.traits.res_type == CUSTOM && item.traits.video_format == ARGB;

	return listed(PICTURE_KINDS, item.kind) && !item.traits.allow_transparency &&
	       !(item.kind == "dshow_input" && alpha_format);
}

/* whole — элемент рисуется целиком и непрозрачно: без смешивания, перехода и обрезки по рамке. */
bool whole(const Item &item)
{
	return item.plain_blend && !item.fading && !item.bounds_crop && all_keep(item);
}

/* covers — закрывает ли картинка то, что под ней, где бы ни стояла. */
bool covers(const Item &item, const Path &path)
{
	bool path_whole = std::all_of(path.holders.begin(), path.holders.end(),
				      [](const Item *holder) { return whole(*holder) && !cropped(*holder); });

	return opaque_kind(item) && whole(item) && path_whole;
}

/* left_of — что осталось от картинки после обрезки элемента. */
Size left_of(const Item &item)
{
	return {std::max(0.0, item.size.width - item.crop.left - item.crop.right),
		std::max(0.0, item.size.height - item.crop.top - item.crop.bottom)};
}

/*
 * shape_of — картинка элемента на холсте: через каждый набор над ней, с его обрезкой.
 *
 * Заметки:
 * - Вложенную сцену OBS рисует в текстуру её размера, и лишнее срезано; группу — только при её обрезке.
 */
Shape shape_of(const Item &item, const Path &path)
{
	Shape shape = moved(box(left_of(item)), item.place);

	for (auto holder = path.holders.rbegin(); holder != path.holders.rend(); ++holder) {
		const Item &above = **holder;

		shape = moved(shape, {1, 0, 0, 1, -double(above.crop.left), -double(above.crop.top)});

		if (above.holder == Holder::Scene || cropped(above)) {
			shape = clipped(shape, left_of(above));
		}

		shape = moved(shape, above.place);
	}

	return clipped(shape, path.canvas);
}

/* known_place — знаем ли, где стоит страница: ни один набор на пути не двигает её сам. */
bool known_place(const Path &path)
{
	return std::all_of(path.holders.begin(), path.holders.end(),
			   [](const Item *holder) { return !holder->bounds_crop && all_keep(*holder); });
}

void walk(const std::vector<Item> &items, Path &path, Seen &seen)
{
	for (const Item &item : items) {
		if (!item.visible) {
			continue;
		}

		seen.unknown = seen.unknown || item.cut_off || (item.cuts_alpha && !path.holders.empty());

		if (item.holder != Holder::None) {
			path.holders.push_back(&item);
			walk(item.children, path, seen);
			path.holders.pop_back();

			continue;
		}

		Place place;

		place.name = item.name;
		place.ours = item.ours;
		place.covers = covers(item, path);

		if (!place.ours && !place.covers) {
			continue;
		}

		place.known = known_place(path);
		place.shape = shape_of(item, path);
		seen.places.push_back(std::move(place));
	}
}

/* under_picture — эту страницу закрывает одна из картинок выше неё. */
bool under_picture(const std::vector<Place> &places, size_t index)
{
	const Place &page = places[index];

	return page.known && std::any_of(places.begin() + long(index) + 1, places.end(), [&page](const Place &above) {
		       return above.covers && holds(above.shape, page.shape, SLACK);
	       });
}

/* judge — страницы одного холста: имя → закрыта ли она везде, где стоит. Место за краем холста — не место. */
void judge(const Seen &seen, std::map<std::string, bool> &pages)
{
	for (size_t i = 0; i < seen.places.size(); i++) {
		const Place &place = seen.places[i];

		if (!place.ours || (place.known && place.shape.empty())) {
			continue;
		}

		bool covered = under_picture(seen.places, i);
		auto page = pages.emplace(place.name, true).first;

		page->second = page->second && covered;
	}
}

Seen seen_on(const Scene &scene)
{
	Path path;
	Seen seen;

	path.canvas = scene.canvas;
	walk(scene.items, path, seen);

	return seen;
}

} // namespace

Names covered_inputs(const Stage &stage)
{
	Seen air = seen_on(stage.air);
	bool unknown = stage.transition || air.unknown;
	std::map<std::string, bool> on_air;
	std::map<std::string, bool> elsewhere;
	Names names;

	judge(air, on_air);

	for (const Scene &scene : stage.others) {
		Seen other = seen_on(scene);

		unknown = unknown || other.unknown;
		judge(other, elsewhere);
	}

	for (const auto &[name, covered] : on_air) {
		auto other = elsewhere.find(name);

		if (!unknown && covered && (other == elsewhere.end() || other->second)) {
			names.push_back(name);
		}
	}

	return names;
}

} // namespace overlay::cover
