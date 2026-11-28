/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "multistream.hpp"

#include <algorithm>

#include <obs-frontend-api.h>

#include "secret.hpp"

namespace overlay {

/*
 * save — цель из окна: проверка, печать ключа, запись и, в эфире, перезапуск только её.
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
	after.url = form.platform == stream::Platform::Custom ? form.url : "";
	after.canvas = form.canvas;
	after.enabled = form.enabled;
	after.sealed_key = sealed.empty() ? before.sealed_key : sealed;
	after.hint = sealed.empty() ? before.hint : local::hint_of(form.key);

	if (adding) {
		list.push_back(after);
	} else {
		*known = after;
	}

	store.save_targets(list);
	forget_code(after.id);
	apply(adding ? nullptr : &before, &after);

	return "";
}

void Multistream::remove(const std::string &id)
{
	std::vector<local::StoredTarget> list = targets();
	auto known =
		std::find_if(list.begin(), list.end(), [&id](const local::StoredTarget &one) { return one.id == id; });

	if (known == list.end()) {
		return;
	}

	local::StoredTarget before = *known;

	list.erase(known);
	store.save_targets(list);
	forget_code(before.id);
	apply(&before, nullptr);
}

/* apply — правка в эфире: стоп и старт только этой цели (`local::change_of`). */
void Multistream::apply(const local::StoredTarget *before, const local::StoredTarget *after)
{
	bool on_air = air_open && !exiting && obs_frontend_streaming_active() && options.allowed();
	local::Change change = local::change_of(before, after, on_air);

	if (change.stop && before != nullptr) {
		stop_one(before->id);
	}

	if (change.start && after != nullptr) {
		start_stored(*after);
	}

	tell();
}

} // namespace overlay
