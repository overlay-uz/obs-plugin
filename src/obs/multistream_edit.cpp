/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "multistream.hpp"

#include <algorithm>

#include <obs-frontend-api.h>

#include "secret.hpp"

namespace overlay {

/*
 * save — цель из окна: проверка, печать ключа и запись; в эфире окно только смотрит (`Targets.Locked`).
 *
 * Заметки:
 * - Открытый ключ живёт до печати DPAPI; в файл идёт печать и последние 4 знака.
 */
std::string Multistream::save(const std::string &id, const local::TargetForm &form)
{
	std::vector<local::StoredTarget> list = targets();
	auto known =
		std::find_if(list.begin(), list.end(), [&id](const local::StoredTarget &one) { return one.id == id; });
	bool adding = known == list.end();
	std::string refusal = local::check_form(form, adding ? nullptr : &*known);

	if (refusal.empty() && form.enabled && missing_link(form.platform, form.url, options.links()).has_value()) {
		refusal = "Targets.NeedsLink";
	}

	if (!local::edits_allowed(on_air())) {
		refusal = "Targets.Locked";
	}

	if (refusal.empty() && adding && list.size() >= stream::TARGETS_LIMIT) {
		refusal = "Targets.TooMany";
	}

	std::string sealed = refusal.empty() && !form.key.empty() ? seal(form.key) : "";

	if (refusal.empty() && !form.key.empty() && sealed.empty()) {
		refusal = "Targets.NoSeal";
	}

	if (!refusal.empty()) {
		return refusal;
	}

	local::StoredTarget before = adding ? local::StoredTarget() : *known;
	local::StoredTarget after = before;

	after.id = adding ? local::new_id(list) : id;
	after.platform = form.platform;
	after.name = form.name;
	after.url = local::stored_url(form);
	after.canvas = form.canvas;
	after.enabled = form.enabled;
	after.own_picture = form.own_picture && local::fits_picture(form.platform, form.canvas);
	after.sealed_key = sealed.empty() ? before.sealed_key : sealed;
	after.hint = sealed.empty() ? before.hint : local::hint_of(form.key);

	if (adding) {
		list.push_back(after);
	} else {
		*known = after;
	}

	store.save_targets(list);
	forget_code(after.id);

	return "";
}

void Multistream::remove(const std::string &id)
{
	std::vector<local::StoredTarget> list = targets();
	auto known =
		std::find_if(list.begin(), list.end(), [&id](const local::StoredTarget &one) { return one.id == id; });

	if (known == list.end() || !local::edits_allowed(on_air())) {
		return;
	}

	local::StoredTarget before = *known;

	list.erase(known);
	store.save_targets(list);
	forget_code(before.id);
}

} // namespace overlay

namespace overlay {

bool Multistream::on_air()
{
	return air_open || obs_frontend_streaming_active();
}

} // namespace overlay
