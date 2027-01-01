/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "clip_state.hpp"

#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "events.hpp"
#include "testing.hpp"

/* Событие `OverlayClipsState`: пример контракта слово в слово, фильтр полей и темп. */

namespace {

using nlohmann::json;
using overlay::Clock;
using std::chrono::milliseconds;

const char *const CONTRACT = R"({
  "buffer": "off",
  "reason": null,
  "raws":  [{"id": "r-1", "state": "ready", "ago": 4200, "ms": 119000, "bytes": 88000000}],
  "clips": [{"id": "17-mjk2", "state": "ready", "reason": null, "ms": 28000, "bytes": 21000000}]
})";

overlay::clip::State contract_state()
{
	overlay::clip::State state;

	state.raws = {{"r-1", "ready", 4200, 119000, 88000000}};
	state.clips = {{"17-mjk2", "ready", "", 28000, 21000000}};

	return state;
}

/* bent — событие контракта, где одно поле первого сырого другое. */
std::string bent(const char *list, const char *field, const json &value)
{
	json state = json::parse(CONTRACT);

	state[list][0][field] = value;

	return state.dump();
}

bool dropped(const std::string &data)
{
	return overlay::clip::clean_state(data).empty();
}

} // namespace

OVERLAY_TEST(TheStateIsTheContractsJson)
{
	CHECK(json::parse(overlay::clip::state_data(contract_state())) == json::parse(CONTRACT));
}

OVERLAY_TEST(AFailedBufferAndClipNameTheirReason)
{
	overlay::clip::State state;

	state.buffer = "failed";
	state.reason = "encoder";
	state.clips = {{"c-1", "failed", "space", 0, 0}};

	json said = json::parse(overlay::clip::state_data(state));

	CHECK(said["buffer"] == "failed");
	CHECK(said["reason"] == "encoder");
	CHECK(said["raws"] == json::array());
	CHECK(said["clips"] == json::parse(R"([{"id":"c-1","state":"failed","reason":"space","ms":0,"bytes":0}])"));
}

OVERLAY_TEST(TheFilterPassesTheContractsEventWhole)
{
	CHECK(json::parse("[" + overlay::clip::clean_state(CONTRACT) + "]") == json::array({json::parse(CONTRACT)}));
}

OVERLAY_TEST(TheFilterLetsNoPathNameOrErrorOut)
{
	json state = json::parse(CONTRACT);

	state["error"] = "C:/Users/Anvar/SECRET";
	state["raws"][0]["path"] = "C:/Users/Anvar/SECRET";
	state["clips"][0]["path"] = "D:/SECRET.mp4";
	state["clips"][0]["name"] = "SECRET";

	std::string cleaned = overlay::clip::clean_state(state.dump());

	CHECK(!cleaned.empty());
	CHECK(cleaned.find("SECRET") == std::string::npos);
	CHECK(cleaned.find("path") == std::string::npos);
	CHECK(cleaned.find("error") == std::string::npos);
}

/* Плагин привязан к другой комнате, а клипы прежней ещё в списке: наружу идут только их id. */
OVERLAY_TEST(AForeignClipShowsNothingButTheContractsFields)
{
	json state = json::parse(CONTRACT);
	json wanted = {{"id", "old-1"}, {"state", "ready"}, {"reason", nullptr}, {"ms", 5000}, {"bytes", 9}};
	json dirty = wanted;

	dirty["path"] = "D:/SECRET.mp4";
	dirty["room"] = "SECRET";
	state["clips"] = json::array({dirty});

	json cleaned = json::parse("[" + overlay::clip::clean_state(state.dump()) + "]");

	CHECK(cleaned.size() == 1);
	CHECK(cleaned.size() == 1 && cleaned[0]["clips"] == json::array({wanted}));
}

OVERLAY_TEST(TheFilterDropsACrookedEventWhole)
{
	CHECK(!dropped(CONTRACT));
	CHECK(dropped("[]"));
	CHECK(dropped("{}"));
	CHECK(dropped(bent("raws", "id", "C:/x")));
	CHECK(dropped(bent("raws", "state", "SECRET")));
	CHECK(dropped(bent("raws", "ago", -1)));
	CHECK(dropped(bent("raws", "ms", "119000")));
	CHECK(dropped(bent("raws", "bytes", 1.5)));
	CHECK(dropped(bent("clips", "id", "")));
	CHECK(dropped(bent("clips", "state", "writing")));
	CHECK(dropped(bent("clips", "reason", "No space left on C:/Users/Anvar")));
	CHECK(dropped(R"({"buffer":"on","reason":null,"raws":[],"clips":[]})"));
	CHECK(dropped(R"({"buffer":"failed","reason":"C:/x","raws":[],"clips":[]})"));
}

OVERLAY_TEST(TheEventFilterOfThePluginForwardsTheClipState)
{
	overlay::EventFilter filter(overlay::app_origin("wss://app.overlay.uz/ws"));
	std::string dirty = bent("clips", "path", "SECRET");

	std::vector<std::string> frames = filter.take("OverlayClipsState", dirty, Clock::now());
	std::vector<std::string> crooked = filter.take("OverlayClipsState", "{}", Clock::now());

	CHECK(overlay::is_forwarded("OverlayClipsState"));
	CHECK(crooked.empty());
	CHECK(frames.size() == 1);
	CHECK(!frames.empty() && json::parse(frames[0])["type"] == "OverlayClipsState");
	CHECK(!frames.empty() && json::parse(frames[0])["data"] == json::parse(CONTRACT));
}

OVERLAY_TEST(TheFirstStateGoesAtOnce)
{
	overlay::clip::Pace pace;

	CHECK(pace.ask(Clock::now()) == Clock::duration::zero());
}

OVERLAY_TEST(AStateNeverGoesMoreThanFiveTimesASecond)
{
	overlay::clip::Pace pace;
	Clock::time_point start = Clock::now();
	Clock::time_point promised = start;
	bool planned = false;
	int sent = 0;

	for (int i = 0; i < 1000; i++) {
		Clock::time_point now = start + milliseconds(i);

		if (planned && now >= promised) {
			pace.due(now);
			planned = false;
			sent++;
		}

		std::optional<Clock::duration> wait = pace.ask(now);

		if (wait.has_value() && *wait == Clock::duration::zero()) {
			sent++;
		} else if (wait.has_value()) {
			planned = true;
			promised = now + *wait;
		}
	}

	CHECK(sent == 5);
	CHECK(planned);
}

/* Последняя перемена приходит в окно: её отправка назначена на конец окна, а не забыта. */
OVERLAY_TEST(TheLastStateIsNeverLost)
{
	overlay::clip::Pace pace;
	Clock::time_point start = Clock::now();

	pace.ask(start);

	std::optional<Clock::duration> second = pace.ask(start + milliseconds(50));
	std::optional<Clock::duration> third = pace.ask(start + milliseconds(60));

	pace.due(start + milliseconds(200));

	std::optional<Clock::duration> fourth = pace.ask(start + milliseconds(210));

	CHECK(second == Clock::duration(milliseconds(150)));
	CHECK(!third.has_value());
	CHECK(fourth == Clock::duration(milliseconds(190)));
}
