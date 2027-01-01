/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "look_converge.hpp"

namespace overlay::look {

namespace {

const char *const FADE_KIND = "fade_transition";
const char *const CUT_KIND = "cut_transition";

/* entry_of — переход списка по uuid; нет — пусто. */
std::optional<TransitionEntry> entry_of(const std::vector<TransitionEntry> &list, const std::string &uuid)
{
	for (const TransitionEntry &entry : list) {
		if (!uuid.empty() && entry.uuid == uuid) {
			return entry;
		}
	}

	return std::nullopt;
}

/* is_ours — переход нашего имени и вида стингера. */
bool is_ours(const TransitionEntry &entry)
{
	if (entry.kind != STINGER_KIND) {
		return false;
	}

	for (const char *name : TRANSITION_NAMES) {
		if (entry.name == name) {
			return true;
		}
	}

	return false;
}

/* remembered — запись перед первой правкой: сам стингер, текущий переход (не стингер) и настройки стингера до нас. */
OwnTransition remembered(const std::vector<TransitionEntry> &list, const std::string &current,
			 const TransitionEntry &stinger_entry, const StingerSettings &before)
{
	OwnTransition held;
	std::optional<TransitionEntry> previous = entry_of(list, current);

	held.uuid = stinger_entry.uuid;
	held.before = before;

	if (previous.has_value() && previous->uuid != stinger_entry.uuid) {
		held.previous_uuid = previous->uuid;
		held.previous_name = previous->name;
	}

	return held;
}

} // namespace

std::optional<TransitionEntry> find_stinger(const std::vector<TransitionEntry> &list, const std::string &adopted)
{
	std::optional<TransitionEntry> held = entry_of(list, adopted);

	if (held.has_value() && is_ours(*held)) {
		return held;
	}

	for (const char *name : TRANSITION_NAMES) {
		for (const TransitionEntry &entry : list) {
			if (entry.name == name && entry.kind == STINGER_KIND) {
				return entry;
			}
		}
	}

	return std::nullopt;
}

std::optional<TransitionEntry> pick_previous(const std::vector<TransitionEntry> &list, const OwnTransition &own)
{
	std::optional<TransitionEntry> stinger = find_stinger(list, own.uuid);
	std::optional<TransitionEntry> by_uuid = entry_of(list, own.previous_uuid);
	auto not_ours = [&stinger](const TransitionEntry &entry) {
		return !stinger.has_value() || entry.uuid != stinger->uuid;
	};

	if (by_uuid.has_value() && not_ours(*by_uuid)) {
		return by_uuid;
	}

	for (const TransitionEntry &entry : list) {
		if (!own.previous_name.empty() && entry.name == own.previous_name && not_ours(entry)) {
			return entry;
		}
	}

	for (const char *kind : {FADE_KIND, CUT_KIND}) {
		for (const TransitionEntry &entry : list) {
			if (entry.kind == kind) {
				return entry;
			}
		}
	}

	return std::nullopt;
}

/*
 * converge_transition — факты из двери, шаги `plan_transition`, затем шаги через дверь по порядку.
 *
 * Заметки:
 * - Те же настройки заново не пишутся: стингер открыл бы файл снова, а копия YouTube снялась бы зря.
 * - Запись о другом стингере (усыновлённый ушёл из списка, нашёлся стингер второго имени) — не его запись: новый
 *   запоминается заново, и снятие вернёт ему его собственные настройки.
 */
TransitionResult converge_transition(const std::optional<StingerSettings> &wanted,
				     const std::optional<OwnTransition> &own, const TransitionDoor &door)
{
	std::vector<TransitionEntry> list = door.list();
	std::optional<TransitionEntry> stinger = find_stinger(list, own.has_value() ? own->uuid : "");
	std::string current = door.current();
	TransitionFacts facts;
	bool another = own.has_value() && stinger.has_value() && !own->uuid.empty() && own->uuid != stinger->uuid;

	facts.found = stinger.has_value();
	facts.running = door.running();
	facts.current_is_ours = facts.found && current == stinger->uuid;
	facts.recorded = own.has_value() && !another;

	TransitionSteps steps = plan_transition(wanted.has_value(), facts);
	TransitionResult result;

	result.word = steps.word;
	result.own = steps.forget ? std::optional<OwnTransition>() : own;

	if (steps.remember) {
		result.own = remembered(list, current, *stinger, door.read(stinger->uuid));
	}

	if (steps.refresh_previous) {
		result.own = remembered(list, current, *stinger, own->before);
	}

	if (steps.write && !(door.read(stinger->uuid) == *wanted)) {
		door.write(stinger->uuid, *wanted);
		result.edited = true;
	}

	if (steps.make_current) {
		door.make_current(stinger->uuid);
	}

	if (steps.restore_settings) {
		door.write(stinger->uuid, own->before);
		result.edited = true;
	}

	std::optional<TransitionEntry> previous = steps.restore_previous ? pick_previous(list, *own) : std::nullopt;

	if (previous.has_value()) {
		door.make_current(previous->uuid);
	}

	return result;
}

CameraResult converge_camera(const std::optional<Camera> &wanted, const std::string &recorded, const CameraDoor &door)
{
	CameraFacts facts;

	facts.recorded = recorded;

	if (wanted.has_value()) {
		facts.camera = door.camera(wanted->source_uuid);
		facts.name_taken = facts.camera && door.filter(wanted->source_uuid) == FilterHere::Foreign;
	}

	CameraSteps steps = plan_camera(wanted, facts);
	FilterHere there = steps.remove_from.empty() ? FilterHere::None : door.filter(steps.remove_from);
	CameraResult result;

	result.word = steps.word;
	result.own = steps.remove_from.empty() || there == FilterHere::NoSource ? recorded : "";

	if (there == FilterHere::Ours) {
		door.remove(steps.remove_from);
	}

	if (steps.put) {
		result.own = wanted->source_uuid;
		result.word = door.put(*wanted) ? CameraWord::Set : CameraWord::Failed;
	}

	return result;
}

} // namespace overlay::look
