/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "run_mark.hpp"

#include <algorithm>

#include <nlohmann/json.hpp>

#include "frame.hpp"

namespace overlay::run {

namespace {

using json = nlohmann::json;

const Stage STAGES[] = {Stage::Load, Stage::PostLoad, Stage::Ready, Stage::Exiting, Stage::Clean};

/* stage_of — этап по имени из файла; незнакомое имя — нет этапа. */
std::optional<Stage> stage_of(const std::string &name)
{
	for (Stage stage : STAGES) {
		if (name == stage_name(stage)) {
			return stage;
		}
	}

	return std::nullopt;
}

/* failed_starts_of — счётчик из файла: целое от 0 до предела, иначе нет. */
std::optional<int> failed_starts_of(const json &file)
{
	if (!file.contains("failedStarts") || !file["failedStarts"].is_number_integer()) {
		return std::nullopt;
	}

	long long count = file["failedStarts"].get<long long>();

	if (count < 0 || count > FAILED_STARTS_CAP) {
		return std::nullopt;
	}

	return static_cast<int>(count);
}

bool has_text(const json &file, const char *name)
{
	return file.contains(name) && file[name].is_string();
}

/* same_setup — тот же плагин в том же OBS: только тогда обрывы копятся. */
bool same_setup(const Facts &before, const Facts &now)
{
	return before.plugin == now.plugin && before.obs == now.obs;
}

} // namespace

const char *stage_name(Stage stage)
{
	switch (stage) {
	case Stage::Load:
		return "load";
	case Stage::PostLoad:
		return "post_load";
	case Stage::Ready:
		return "ready";
	case Stage::Exiting:
		return "exiting";
	case Stage::Clean:
		break;
	}

	return "clean";
}

std::optional<Mark> parse_mark(const std::string &text)
{
	json file = json::parse(text, nullptr, false);

	if (file.is_discarded() || !file.is_object() || !has_text(file, "plugin") || !has_text(file, "obs") ||
	    !has_text(file, "stage")) {
		return std::nullopt;
	}

	std::optional<Stage> stage = stage_of(file["stage"].get<std::string>());
	std::optional<int> failed_starts = failed_starts_of(file);

	if (!stage.has_value() || !failed_starts.has_value()) {
		return std::nullopt;
	}

	Mark mark;

	mark.facts.plugin = json_text(file, "plugin");
	mark.facts.obs = json_text(file, "obs");
	mark.facts.os = json_text(file, "os");
	mark.stage = *stage;
	mark.failed_starts = *failed_starts;
	mark.safe = file.contains("safeStart") && file["safeStart"].is_boolean() && file["safeStart"].get<bool>();

	return mark;
}

std::string mark_text(const Mark &mark)
{
	json file = {
		{"plugin", mark.facts.plugin},
		{"obs", mark.facts.obs},
		{"os", mark.facts.os},
		{"stage", stage_name(mark.stage)},
		{"failedStarts", mark.failed_starts},
		{"safeStart", mark.safe},
	};

	return file.dump();
}

Mark begin(const std::optional<Mark> &previous, const Facts &facts)
{
	Mark mark;

	mark.facts = facts;
	mark.stage = Stage::Load;

	if (!previous.has_value() || !same_setup(previous->facts, facts)) {
		return mark;
	}

	bool died_loading = previous->stage == Stage::Load || previous->stage == Stage::PostLoad;

	mark.failed_starts = std::min(previous->failed_starts + (died_loading ? 1 : 0), FAILED_STARTS_CAP);
	mark.safe = mark.failed_starts >= SAFE_START_AFTER;

	return mark;
}

Mark reach(const Mark &mark, Stage stage)
{
	Mark next = mark;

	next.stage = stage;

	if (stage == Stage::Ready && !mark.safe) {
		next.failed_starts = 0;
	}

	return next;
}

Mark try_again(const Mark &mark)
{
	Mark next = mark;

	next.failed_starts = 0;

	return next;
}

} // namespace overlay::run
