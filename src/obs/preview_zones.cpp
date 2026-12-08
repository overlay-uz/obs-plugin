/* SPDX-License-Identifier: GPL-2.0-only */

/* Зоны над картинкой — по образцу рамок безопасной зоны Aitum Vertical (GPLv2 без «или позже»): лицензия файла — его. */

#include "preview_zones.hpp"

#include <obs.h>

namespace overlay {

void draw_zones(const zones::ShapesInput &input)
{
	std::vector<zones::Shape> shapes = zones::shapes(input);
	gs_effect_t *solid = obs_get_base_effect(OBS_EFFECT_SOLID);
	gs_eparam_t *color = solid != nullptr ? gs_effect_get_param_by_name(solid, "color") : nullptr;

	if (shapes.empty() || color == nullptr) {
		return;
	}

	gs_blend_state_push();
	gs_enable_blending(true);
	gs_blend_function(GS_BLEND_SRCALPHA, GS_BLEND_INVSRCALPHA);

	for (const zones::Shape &shape : shapes) {
		gs_effect_set_color(color, shape.color);
		gs_matrix_push();
		gs_matrix_translate3f(static_cast<float>(shape.rect.x), static_cast<float>(shape.rect.y), 0.0f);

		while (gs_effect_loop(solid, "Solid")) {
			gs_draw_sprite(nullptr, 0, static_cast<uint32_t>(shape.rect.width),
				       static_cast<uint32_t>(shape.rect.height));
		}

		gs_matrix_pop();
	}

	gs_blend_state_pop();
}

} // namespace overlay
