/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "multistream_plan.hpp"

#include "testing.hpp"

namespace {

namespace multistream = overlay::multistream;

multistream::StepFacts ready()
{
	return multistream::StepFacts();
}

const int MAIN_VIDEO = 1;
const int VERTICAL_VIDEO = 2;

} // namespace

OVERLAY_TEST(StartStepStartsATargetThatFits)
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

OVERLAY_TEST(AlsoLineJoinsNamesWithoutRepeats)
{
	multistream::Output youtube = {"YouTube", false, multistream::State::Live};
	multistream::Output again = {"YouTube", false, multistream::State::Live};
	multistream::Output nameless = {"", false, multistream::State::Live};

	CHECK(multistream::also_line({youtube, again, nameless}) == "YouTube 16:9");
	CHECK(multistream::also_line({}).empty());
}

OVERLAY_TEST(AlsoLineNamesEachLiveOutputWithItsCanvas)
{
	multistream::Output main_youtube = {"YouTube", false, multistream::State::Live};
	multistream::Output vertical_youtube = {"YouTube", true, multistream::State::Live};
	multistream::Output kick = {"live.example", false, multistream::State::Live};

	std::string line = multistream::also_line({main_youtube, vertical_youtube, kick});

	CHECK(line == "YouTube 16:9, YouTube 9:16, live.example 16:9");
}

OVERLAY_TEST(AlsoLineLeavesOutWhatIsNotSending)
{
	multistream::Output starting = {"YouTube", false, multistream::State::Starting};
	multistream::Output reconnecting = {"live.example", false, multistream::State::Reconnecting};
	multistream::Output stopped = {"YouTube", false, multistream::State::Stopped};
	multistream::Output failed = {"vk.example", false, multistream::State::Failed};
	multistream::Output vertical = {"YouTube", true, multistream::State::Live};

	std::string line = multistream::also_line({starting, reconnecting, stopped, failed, vertical});

	CHECK(line == "YouTube 9:16");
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
