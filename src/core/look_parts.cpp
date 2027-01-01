/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "look_parts.hpp"

#include <algorithm>

#include "frame.hpp"
#include "sha256.hpp"

namespace overlay::look {

namespace {

using nlohmann::json;

const size_t UUID_LIMIT = 64;
const size_t URL_LIMIT = 2048;
const size_t HASH_LENGTH = 64;
const char *const STINGER_EXTENSION = ".webm";

Answer refused(const std::string &comment)
{
	Answer answer;

	answer.ready = true;
	answer.code = LIMIT_CODE;
	answer.comment = comment;

	return answer;
}

bool is_hash(const std::string &text)
{
	return text.size() == HASH_LENGTH && std::all_of(text.begin(), text.end(), [](char symbol) {
		       return (symbol >= '0' && symbol <= '9') || (symbol >= 'a' && symbol <= 'f');
	       });
}

/* path_after_host — всё после хоста и порта: путь с запросом и якорем; не адрес — пусто. */
std::string path_after_host(const std::string &url)
{
	size_t start = url.find("://");
	size_t slash = start == std::string::npos ? std::string::npos : url.find('/', start + 3);

	return slash == std::string::npos ? "" : url.substr(slash);
}

/* whole_number — целое поле объекта; нет или не целое — пусто. */
std::optional<long long> whole_number(const json &object, const char *name)
{
	auto field = object.find(name);

	if (field == object.end() || !field->is_number_integer()) {
		return std::nullopt;
	}

	return field->get<long long>();
}

/* read_stinger — `transition` в стингер; слова отказа или пусто. */
std::string read_stinger(const json &given, const AppOrigin &origin, Stinger &stinger)
{
	if (!given.is_object()) {
		return "transition is not an object or null";
	}

	stinger.url = json_text(given, "url");
	stinger.sha256 = json_text(given, "sha256");

	if (!is_hash(stinger.sha256)) {
		return "sha256 is not 64 lowercase hex digits";
	}

	std::string path = std::string(STINGERS_PATH) + stinger.sha256 + STINGER_EXTENSION;

	if (stinger.url.size() > URL_LIMIT || !is_ours(stinger.url, origin) || path_after_host(stinger.url) != path) {
		return "the stinger url is not our host's file of this sha256";
	}

	std::optional<long long> ms = whole_number(given, "ms");
	std::optional<long long> cut_ms = whole_number(given, "cutMs");

	if (!ms.has_value() || *ms <= 0 || *ms > STINGER_LIMIT_MS) {
		return "ms is not within 1..2000";
	}

	if (!cut_ms.has_value() || *cut_ms < CUT_FLOOR_MS || *cut_ms > *ms) {
		return "cutMs is not within 100..ms";
	}

	stinger.ms = *ms;
	stinger.cut_ms = *cut_ms;

	return "";
}

/* read_strength — `params` версии 1: ровно `strength` в [0, 1]; слова отказа или пусто. */
std::string read_strength(const json &params, Camera &camera)
{
	if (!params.is_object()) {
		return "params is not an object";
	}

	for (auto field = params.begin(); field != params.end(); ++field) {
		if (field.key() != "strength") {
			return "params has an unknown name";
		}
	}

	auto strength = params.find("strength");
	bool number = strength != params.end() && strength->is_number();
	double value = number ? strength->get<double>() : -1.0;

	if (!number || !(value >= 0.0 && value <= STRENGTH_LIMIT)) {
		return "strength is not within 0..1";
	}

	camera.strength = value;

	return "";
}

/* read_camera — `camera` в фильтр; слова отказа или пусто. */
std::string read_camera(const json &given, Camera &camera)
{
	if (!given.is_object()) {
		return "camera is not an object or null";
	}

	camera.source_uuid = json_text(given, "sourceUuid");
	camera.effect = json_text(given, "effect");

	if (camera.source_uuid.empty() || camera.source_uuid.size() > UUID_LIMIT) {
		return "sourceUuid is not a short string";
	}

	if (effect_index(camera.effect) < 0) {
		return "effect is not one of the plugin's";
	}

	auto params = given.find("params");

	return params == given.end() ? "camera has no params" : read_strength(*params, camera);
}

/* read_collection — запись одной коллекции из `lookOwn`. */
CollectionOwn read_collection(const json &given)
{
	CollectionOwn own;
	auto transition = given.find("transition");

	own.camera_source = json_text(given, "cameraSource");

	if (transition == given.end() || !transition->is_object()) {
		return own;
	}

	OwnTransition held;
	auto before = transition->find("before");

	held.uuid = json_text(*transition, "uuid");
	held.previous_uuid = json_text(*transition, "previousUuid");
	held.previous_name = json_text(*transition, "previousName");

	if (before != transition->end() && before->is_object()) {
		held.before.path = json_text(*before, "path");
		held.before.point_type = whole_number(*before, "pointType").value_or(0);
		held.before.point = whole_number(*before, "point").value_or(0);
	}

	own.transition = held;

	return own;
}

json collection_json(const CollectionOwn &own)
{
	json transition;

	if (own.transition.has_value()) {
		const OwnTransition &held = *own.transition;

		transition = {
			{"uuid", held.uuid},
			{"previousUuid", held.previous_uuid},
			{"previousName", held.previous_name},
			{"before",
			 {
				 {"path", held.before.path},
				 {"pointType", held.before.point_type},
				 {"point", held.before.point},
			 }},
		};
	}

	return {
		{"transition", transition},
		{"cameraSource", own.camera_source},
	};
}

const char *transition_word(TransitionWord word)
{
	switch (word) {
	case TransitionWord::Set:
		return "set";
	case TransitionWord::Manual:
		return "manual";
	case TransitionWord::Busy:
		return "busy";
	case TransitionWord::Cleared:
		break;
	}

	return "cleared";
}

const char *camera_word(CameraWord word)
{
	switch (word) {
	case CameraWord::Set:
		return "set";
	case CameraWord::Missing:
		return "missing";
	case CameraWord::Failed:
		return "failed";
	case CameraWord::Cleared:
		break;
	}

	return "cleared";
}

} // namespace

const std::vector<std::string> &effect_names()
{
	static const std::vector<std::string> names = {"grade", "vhs", "night", "scan"};

	return names;
}

int effect_index(const std::string &name)
{
	const std::vector<std::string> &names = effect_names();
	auto found = std::find(names.begin(), names.end(), name);

	return found == names.end() ? -1 : static_cast<int>(found - names.begin());
}

Parsed parse(const std::string &data, const AppOrigin &origin)
{
	Parsed parsed;
	json given = json::parse(data, nullptr, false, false);

	if (!given.is_object() || !given.contains("transition") || !given.contains("camera")) {
		parsed.refusal = "data is not {transition, camera}";

		return parsed;
	}

	if (!given["transition"].is_null()) {
		Stinger stinger;

		parsed.refusal = read_stinger(given["transition"], origin, stinger);
		parsed.ask.transition = stinger;
	}

	if (parsed.refusal.empty() && !given["camera"].is_null()) {
		Camera camera;

		parsed.refusal = read_camera(given["camera"], camera);
		parsed.ask.camera = camera;
	}

	return parsed;
}

std::string file_refusal(const std::string &bytes, const std::string &sha256)
{
	if (bytes.size() > FILE_LIMIT) {
		return "the stinger file is over 8 MiB";
	}

	return sha256_hex(bytes) == sha256 ? "" : "the stinger file has another sha256";
}

CollectionOwn own_in(const Own &own, const std::string &collection)
{
	auto found = own.collections.find(collection);

	return found == own.collections.end() ? CollectionOwn() : found->second;
}

Own with_own(const Own &own, const std::string &collection, const CollectionOwn &part)
{
	Own changed = own;

	if (!part.transition.has_value() && part.camera_source.empty()) {
		changed.collections.erase(collection);
	} else {
		changed.collections[collection] = part;
	}

	return changed;
}

Own read_own(const json &given)
{
	Own own;
	auto collections = given.is_object() ? given.find("collections") : given.end();

	if (!given.is_object() || collections == given.end() || !collections->is_object()) {
		return own;
	}

	for (auto entry = collections->begin(); entry != collections->end(); ++entry) {
		if (entry->is_object()) {
			own.collections[entry.key()] = read_collection(*entry);
		}
	}

	return own;
}

json own_json(const Own &own)
{
	json collections = json::object();

	for (const auto &[name, part] : own.collections) {
		collections[name] = collection_json(part);
	}

	return {{"collections", collections}};
}

TransitionSteps plan_transition(bool wanted, const TransitionFacts &facts)
{
	TransitionSteps steps;

	if (!wanted && !facts.recorded) {
		return steps;
	}

	if (!facts.found) {
		steps.word = wanted ? TransitionWord::Manual : TransitionWord::Cleared;

		return steps;
	}

	if (facts.running) {
		steps.word = TransitionWord::Busy;

		return steps;
	}

	if (wanted) {
		steps.word = TransitionWord::Set;
		steps.remember = !facts.recorded;
		steps.refresh_previous = facts.recorded && !facts.current_is_ours;
		steps.write = true;
		steps.make_current = !facts.current_is_ours;

		return steps;
	}

	steps.restore_settings = true;
	steps.restore_previous = facts.current_is_ours;
	steps.forget = true;

	return steps;
}

CameraSteps plan_camera(const std::optional<Camera> &wanted, const CameraFacts &facts)
{
	CameraSteps steps;

	if (!wanted.has_value()) {
		steps.remove_from = facts.recorded;

		return steps;
	}

	if (!facts.camera || facts.name_taken) {
		steps.word = CameraWord::Missing;
		steps.remove_from = facts.recorded;

		return steps;
	}

	steps.word = CameraWord::Set;
	steps.remove_from = facts.recorded != wanted->source_uuid ? facts.recorded : "";
	steps.put = true;

	return steps;
}

std::string answer_data(TransitionWord transition, CameraWord camera)
{
	json data = {
		{"transition", transition_word(transition)},
		{"camera", camera_word(camera)},
	};

	return data.dump();
}

FlagClear flag_clear(bool open, bool streaming, const CollectionOwn &own)
{
	bool owns = own.transition.has_value() || !own.camera_source.empty();

	if (open || !owns) {
		return FlagClear::Nothing;
	}

	return streaming ? FlagClear::AfterStream : FlagClear::Now;
}

Answer handle_request(const LookRequest &request, const LookHandlers &handlers)
{
	if (!handlers.open || !handlers.open()) {
		return refused(FLAG_OFF);
	}

	Parsed parsed = parse(request.data, request.origin);

	return parsed.refusal.empty() ? handlers.apply(parsed.ask) : refused(parsed.refusal);
}

json hello_part()
{
	return {
		{"version", LOOK_VERSION},
		{"effects", effect_names()},
	};
}

} // namespace overlay::look
