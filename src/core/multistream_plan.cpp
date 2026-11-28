/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "multistream_plan.hpp"

#include <algorithm>
#include <iterator>

namespace overlay::multistream {

namespace {

const int KBPS_LIMIT = 1000000; // кбит/с, выше — не число выхода

} // namespace

const char *result_word(Result result)
{
	switch (result) {
	case Result::Started:
		return "started";
	case Result::Already:
		return "already";
	case Result::Codec:
		return "codec";
	case Result::Canvas:
		return "canvas";
	case Result::Failed:
		break;
	}

	return "failed";
}

Result start_step(const StepFacts &facts)
{
	if (facts.running) {
		return Result::Already;
	}

	if (!facts.canvas_ready) {
		return Result::Canvas;
	}

	if (!facts.codec_fits) {
		return Result::Codec;
	}

	return Result::Started;
}

Pick pick_encoder(const PickFacts &facts)
{
	Pick pick;

	for (size_t i = 0; i < facts.tracks.size(); i++) {
		if (facts.tracks[i] != nullptr && facts.tracks[i] == facts.canvas_video) {
			pick.kind = PickKind::Track;
			pick.index = i;

			return pick;
		}
	}

	if (facts.vertical) {
		pick.kind = facts.canvas_video != nullptr ? PickKind::Own : PickKind::None;

		return pick;
	}

	bool has_first = !facts.tracks.empty() && facts.tracks[0] != nullptr;

	pick.kind = has_first ? PickKind::Track : PickKind::None;

	return pick;
}

int own_bitrate(int main_kbps)
{
	return main_kbps > 0 ? std::min(main_kbps, OWN_BITRATE_CAP) : OWN_BITRATE_CAP;
}

State next_state(Signal signal, int code)
{
	switch (signal) {
	case Signal::Start:
	case Signal::ReconnectSuccess:
		return State::Live;
	case Signal::Reconnect:
		return State::Reconnecting;
	case Signal::Stop:
		break;
	}

	return code == 0 ? State::Stopped : State::Failed;
}

bool air_open_after(AirEvent event)
{
	return event == AirEvent::Started;
}

bool stops_targets(AirEvent event)
{
	return event == AirEvent::Stopping || event == AirEvent::Stopped;
}

bool is_going(State state)
{
	return state != State::Stopped && state != State::Failed;
}

int KbpsMeter::sample(uint64_t bytes, Clock::time_point now)
{
	if (!started) {
		started = true;
		last_bytes = bytes;
		last_at = now;

		return -1;
	}

	Clock::duration passed = now - last_at;

	if (passed < KBPS_PERIOD) {
		return -1;
	}

	uint64_t sent = bytes >= last_bytes ? bytes - last_bytes : 0;
	uint64_t milliseconds =
		static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(passed).count());
	uint64_t kbps = std::min(sent * 8 / milliseconds, static_cast<uint64_t>(KBPS_LIMIT));

	last_bytes = bytes;
	last_at = now;

	return static_cast<int>(kbps);
}

std::string also_line(const std::vector<Output> &outputs)
{
	std::vector<std::string> shown;
	std::string line;

	for (const Output &output : outputs) {
		std::string name = output.name.empty() ? "" : output.name + (output.vertical ? " 9:16" : " 16:9");
		bool sending = output.state == State::Live;

		if (!sending || name.empty() || std::find(shown.begin(), shown.end(), name) != shown.end()) {
			continue;
		}

		line += shown.empty() ? name : ", " + name;
		shown.push_back(name);
	}

	return line;
}

} // namespace overlay::multistream
