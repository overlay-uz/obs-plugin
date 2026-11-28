/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "hello_gate.hpp"

#include "testing.hpp"

OVERLAY_TEST(FramesBeforeTheHelloWaitForIt)
{
	overlay::HelloGate gate;
	std::string first = "state-1";
	std::string second = "state-2";

	gate.close();

	CHECK(gate.hold(first));
	CHECK(gate.hold(second));

	std::vector<std::string> released = gate.open();

	CHECK(released == std::vector<std::string>({"state-1", "state-2"}));
}

OVERLAY_TEST(FramesAfterTheHelloGoAtOnce)
{
	overlay::HelloGate gate;
	std::string frame = "state";

	gate.close();
	gate.open();

	CHECK(!gate.hold(frame));
	CHECK(frame == "state");
}

OVERLAY_TEST(NewLifeHoldsAgainAndForgetsTheOld)
{
	overlay::HelloGate gate;
	std::string old_frame = "old";
	std::string fresh = "fresh";

	gate.close();
	gate.hold(old_frame);
	gate.close();
	gate.hold(fresh);

	std::vector<std::string> released = gate.open();

	CHECK(released == std::vector<std::string>({"fresh"}));
}

OVERLAY_TEST(HeldFramesStopAtTheLimit)
{
	overlay::HelloGate gate;

	gate.close();

	for (size_t i = 0; i < overlay::HelloGate::HELD_LIMIT + 5; i++) {
		std::string frame = "f";

		CHECK(gate.hold(frame));
	}

	CHECK(gate.open().size() == overlay::HelloGate::HELD_LIMIT);
}
