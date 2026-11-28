/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "multistream_plan.hpp"

#include <nlohmann/json.hpp>

#include "testing.hpp"

namespace {

using nlohmann::json;
namespace multistream = overlay::multistream;

multistream::StepFacts ready()
{
	multistream::StepFacts facts;

	facts.confirmed = true;

	return facts;
}

const int MAIN_VIDEO = 1;
const int VERTICAL_VIDEO = 2;

} // namespace

OVERLAY_TEST(StartStepStartsAConfirmedTargetThatFits)
{
	CHECK(multistream::start_step(ready()) == multistream::Result::Started);
}

OVERLAY_TEST(StartStepAnswersAlreadyForAGoingTarget)
{
	multistream::StepFacts facts = ready();

	facts.running = true;
	facts.codec_fits = false;

	CHECK(multistream::start_step(facts) == multistream::Result::Already);
}

OVERLAY_TEST(StartStepRefusesAnUnconfirmedTargetBeforeAnythingElse)
{
	multistream::StepFacts facts;

	facts.canvas_ready = false;
	facts.codec_fits = false;

	CHECK(multistream::start_step(facts) == multistream::Result::Unconfirmed);
}

OVERLAY_TEST(StartStepRefusesAMissingCanvasAndAForeignCodec)
{
	multistream::StepFacts no_canvas = ready();
	multistream::StepFacts no_codec = ready();

	no_canvas.canvas_ready = false;
	no_codec.codec_fits = false;

	CHECK(multistream::start_step(no_canvas) == multistream::Result::Canvas);
	CHECK(multistream::start_step(no_codec) == multistream::Result::Codec);
}

OVERLAY_TEST(ResultWordsAreTheWireWords)
{
	CHECK(std::string(multistream::result_word(multistream::Result::Started)) == "started");
	CHECK(std::string(multistream::result_word(multistream::Result::Already)) == "already");
	CHECK(std::string(multistream::result_word(multistream::Result::Unconfirmed)) == "unconfirmed");
	CHECK(std::string(multistream::result_word(multistream::Result::Codec)) == "codec");
	CHECK(std::string(multistream::result_word(multistream::Result::Canvas)) == "canvas");
	CHECK(std::string(multistream::result_word(multistream::Result::Failed)) == "failed");
}

OVERLAY_TEST(MainTargetTakesTheTrackOfTheMainVideo)
{
	multistream::PickFacts facts;

	facts.tracks = {&VERTICAL_VIDEO, &MAIN_VIDEO};
	facts.canvas_video = &MAIN_VIDEO;

	multistream::Pick pick = multistream::pick_encoder(facts);

	CHECK(pick.kind == multistream::PickKind::Track);
	CHECK(pick.index == 1);
}

OVERLAY_TEST(MainTargetFallsBackToTrackZero)
{
	multistream::PickFacts facts;

	facts.tracks = {&VERTICAL_VIDEO};
	facts.canvas_video = &MAIN_VIDEO;

	multistream::Pick pick = multistream::pick_encoder(facts);

	CHECK(pick.kind == multistream::PickKind::Track);
	CHECK(pick.index == 0);
}

OVERLAY_TEST(VerticalTargetTakesTheDualFormatTrack)
{
	multistream::PickFacts facts;

	facts.tracks = {&MAIN_VIDEO, nullptr, &VERTICAL_VIDEO};
	facts.canvas_video = &VERTICAL_VIDEO;
	facts.vertical = true;

	multistream::Pick pick = multistream::pick_encoder(facts);

	CHECK(pick.kind == multistream::PickKind::Track);
	CHECK(pick.index == 2);
}

OVERLAY_TEST(VerticalTargetWithoutTheTrackGetsItsOwnEncoder)
{
	multistream::PickFacts facts;

	facts.tracks = {&MAIN_VIDEO};
	facts.canvas_video = &VERTICAL_VIDEO;
	facts.vertical = true;

	CHECK(multistream::pick_encoder(facts).kind == multistream::PickKind::Own);
}

OVERLAY_TEST(NoEncoderWithoutTracksOrCanvas)
{
	multistream::PickFacts main_target;
	multistream::PickFacts vertical;

	main_target.canvas_video = &MAIN_VIDEO;
	vertical.vertical = true;

	CHECK(multistream::pick_encoder(main_target).kind == multistream::PickKind::None);
	CHECK(multistream::pick_encoder(vertical).kind == multistream::PickKind::None);
}

OVERLAY_TEST(OwnBitrateIsTheSmallerOfMainAndTheCap)
{
	CHECK(multistream::own_bitrate(4500) == 4500);
	CHECK(multistream::own_bitrate(8000) == 6000);
	CHECK(multistream::own_bitrate(0) == 6000);
}

OVERLAY_TEST(SignalsDriveTheState)
{
	CHECK(multistream::next_state(multistream::Signal::Start, 0) == multistream::State::Live);
	CHECK(multistream::next_state(multistream::Signal::Reconnect, 0) == multistream::State::Reconnecting);
	CHECK(multistream::next_state(multistream::Signal::ReconnectSuccess, 0) == multistream::State::Live);
	CHECK(multistream::next_state(multistream::Signal::Stop, 0) == multistream::State::Stopped);
	CHECK(multistream::next_state(multistream::Signal::Stop, -2) == multistream::State::Failed);
}

OVERLAY_TEST(OnlyStoppedAndFailedTargetsAreNotGoing)
{
	CHECK(multistream::is_going(multistream::State::Starting));
	CHECK(multistream::is_going(multistream::State::Reconnecting));
	CHECK(!multistream::is_going(multistream::State::Stopped));
	CHECK(!multistream::is_going(multistream::State::Failed));
}

OVERLAY_TEST(KbpsMeterSamplesAtMostEveryTenSeconds)
{
	multistream::KbpsMeter meter;
	overlay::Clock::time_point start = overlay::Clock::now();

	CHECK(meter.sample(0, start) == -1);
	CHECK(meter.sample(1000, start + std::chrono::seconds(9)) == -1);
	CHECK(meter.sample(7500000, start + std::chrono::seconds(10)) == 6000);
	CHECK(meter.sample(8000000, start + std::chrono::seconds(15)) == -1);
}

OVERLAY_TEST(StateDataCarriesCodeAndKbpsOnlyWhenKnown)
{
	multistream::Entry live;
	multistream::Entry failed;

	live.id = "yt";
	live.state = multistream::State::Live;
	live.kbps = 6000;
	failed.id = "kick";
	failed.state = multistream::State::Failed;
	failed.has_code = true;
	failed.code = -2;

	json data = json::parse(multistream::state_data({live, failed}));

	CHECK(data["targets"][0] == json({{"id", "yt"}, {"state", "live"}, {"kbps", 6000}}));
	CHECK(data["targets"][1] == json({{"id", "kick"}, {"state", "failed"}, {"code", -2}}));
}

OVERLAY_TEST(CleanStateKeepsOnlyItsFields)
{
	std::string given = R"({"targets":[{"id":"yt","state":"failed","code":-2,"kbps":10,"error":"rtmp://x/key"},)"
			    R"({"id":"BAD","state":"live"},{"id":"b","state":"exploded"}],"url":"rtmp://x"})";

	json data = json::parse(multistream::clean_state(given));

	CHECK(data == json::parse(R"({"targets":[{"id":"yt","state":"failed","code":-2,"kbps":10}]})"));
	CHECK(multistream::clean_state("[]").empty());
}

OVERLAY_TEST(CleanConfirmedKeepsOnlyIdAndConfirmed)
{
	std::string given = R"({"id":"yt","confirmed":true,"key":"secret"})";

	CHECK(multistream::clean_confirmed(given) == R"({"confirmed":true,"id":"yt"})");
	CHECK(multistream::clean_confirmed(R"({"id":"yt","confirmed":"yes"})").empty());
	CHECK(multistream::clean_confirmed(R"({"id":"Y T","confirmed":true})").empty());
}

OVERLAY_TEST(AnswersAreTheWireShapes)
{
	multistream::Answered answered;

	answered.id = "yt";
	answered.result = multistream::Result::Unconfirmed;

	CHECK(multistream::start_answer({answered}) == R"({"targets":[{"id":"yt","result":"unconfirmed"}]})");
	CHECK(multistream::stop_answer({"a", "b"}) == R"({"stopped":["a","b"]})");
}

OVERLAY_TEST(AlsoLineJoinsNamesWithoutRepeats)
{
	CHECK(multistream::also_line({"YouTube", "live.example", "YouTube", ""}) == "YouTube, live.example");
	CHECK(multistream::also_line({}).empty());
}

OVERLAY_TEST(TargetsStartOnlyFromStartedUntilStopping)
{
	CHECK(multistream::air_open_after(multistream::AirEvent::Started));
	CHECK(!multistream::air_open_after(multistream::AirEvent::Stopping));
	CHECK(!multistream::air_open_after(multistream::AirEvent::Stopped));
}

OVERLAY_TEST(TargetsStopWhenTheMainStreamStopsOrFails)
{
	CHECK(multistream::stops_targets(multistream::AirEvent::Stopping));
	CHECK(multistream::stops_targets(multistream::AirEvent::Stopped));
	CHECK(!multistream::stops_targets(multistream::AirEvent::Started));
}
