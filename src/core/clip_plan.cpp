/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "clip_plan.hpp"

namespace overlay::clip {

Step BufferPlan::take_flag(bool given)
{
	open = given;

	return converge();
}

Step BufferPlan::take_wanted(bool on)
{
	if (on && !wanted) {
		failure.reset();
	}

	wanted = on;

	return converge();
}

Step BufferPlan::take_air(AirMoment moment, Clock::time_point now)
{
	bool begins = moment == AirMoment::Starting || moment == AirMoment::Started;

	if (!begins) {
		return end_air(now);
	}

	if (!on_air) {
		failure.reset();
	}

	on_air = moment == AirMoment::Started || on_air;

	return phase == Phase::Tail ? stop() : converge();
}

/* end_air — эфир кончился: молодой буфер гаснет сразу, старый — после хвоста. */
Step BufferPlan::end_air(Clock::time_point now)
{
	if (!on_air) {
		return Step::None;
	}

	on_air = false;
	failure.reset();

	if (phase != Phase::Running) {
		return Step::None;
	}

	if (now - since < TAIL_AFTER) {
		return stop();
	}

	phase = Phase::Tail;
	deadline = now + TAIL_LIMIT;
	tail_asked = !busy;

	return busy ? Step::None : Step::WriteTail;
}

Step BufferPlan::take_exit()
{
	exiting = true;

	return converge();
}

void BufferPlan::started(Clock::time_point now)
{
	phase = Phase::Running;
	since = now;
	busy = false;
}

void BufferPlan::failed(Failure why)
{
	if (phase == Phase::Idle || phase == Phase::Running) {
		failure = why;
	}

	phase = Phase::Idle;
}

Step BufferPlan::writing(bool now_writing)
{
	busy = now_writing;

	if (busy || phase != Phase::Tail) {
		return Step::None;
	}

	if (tail_asked) {
		return stop();
	}

	tail_asked = true;

	return Step::WriteTail;
}

Step BufferPlan::tick(Clock::time_point now)
{
	return phase == Phase::Tail && now >= deadline ? stop() : Step::None;
}

Step BufferPlan::ended()
{
	if (phase != Phase::Ending) {
		return Step::None;
	}

	phase = Phase::Idle;

	return converge();
}

bool BufferPlan::running() const
{
	return phase == Phase::Running;
}

bool BufferPlan::tailing() const
{
	return phase == Phase::Tail;
}

const char *BufferPlan::word() const
{
	if (!open || !wanted) {
		return "off";
	}

	if (failure.has_value()) {
		return "failed";
	}

	return running() ? "running" : "waiting";
}

const char *BufferPlan::reason() const
{
	if (!open || !wanted || !failure.has_value()) {
		return "";
	}

	switch (*failure) {
	case Failure::Output:
		return "output";
	case Failure::Encoder:
		return "encoder";
	case Failure::Start:
		return "start";
	case Failure::Stopped:
		break;
	}

	return "stopped";
}

/* converge — чего не хватает до нужного: буфер идёт, только пока открыт флаг, сервер просит и OBS в эфире. */
Step BufferPlan::converge()
{
	bool asked = open && wanted && !exiting;
	bool going = phase == Phase::Running || phase == Phase::Tail;

	if (going && !asked) {
		return stop();
	}

	return phase == Phase::Idle && asked && on_air && !failure.has_value() ? Step::Start : Step::None;
}

Step BufferPlan::stop()
{
	phase = Phase::Ending;

	return Step::Stop;
}

} // namespace overlay::clip
