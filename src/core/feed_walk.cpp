/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "feed_walk.hpp"

#include <algorithm>

namespace overlay::vertical {

namespace {

/* Walk — что обход нашёл и сцены на пути к текущему уровню. */
struct Walk {
	const std::string &uuid;
	std::vector<std::string> path;
	Exposure found;
	size_t cutting = 0; // режущих родителей на пути
};

void take_crop(Walk &walk, const Crop &crop)
{
	walk.found.crop = walk.found.shown ? shown_crop(walk.found.crop, crop) : crop;
	walk.found.shown = true;
}

/* visit — элементы одного уровня; спрятанный элемент закрывает всё под ним. */
void visit(const std::vector<FactItem> &items, Walk &walk)
{
	for (const FactItem &item : items) {
		if (!item.visible) {
			continue;
		}

		if (item.source_uuid == walk.uuid && walk.cutting > 0) {
			walk.found.parent_cut = true;
		} else if (item.source_uuid == walk.uuid) {
			take_crop(walk, item.crop);
		}

		bool on_path = std::find(walk.path.begin(), walk.path.end(), item.source_uuid) != walk.path.end();

		if (item.children.empty() || on_path || walk.path.size() >= WALK_DEPTH) {
			continue;
		}

		walk.path.push_back(item.source_uuid);
		walk.cutting += item.cuts ? 1 : 0;
		visit(item.children, walk);
		walk.cutting -= item.cuts ? 1 : 0;
		walk.path.pop_back();
	}
}

} // namespace

Exposure exposure_of(const ProgramTree &program, const std::string &uuid)
{
	Walk walk = {uuid, {program.scene_uuid}, {}};

	if (uuid.empty()) {
		return walk.found;
	}

	visit(program.items, walk);

	return walk.found;
}

Crop shown_crop(const Crop &on_air, const Crop &requested)
{
	Crop crop;

	crop.left = std::max(on_air.left, requested.left);
	crop.top = std::max(on_air.top, requested.top);
	crop.right = std::max(on_air.right, requested.right);
	crop.bottom = std::max(on_air.bottom, requested.bottom);

	return crop;
}

} // namespace overlay::vertical
