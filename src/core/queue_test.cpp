/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "queue.hpp"

#include "testing.hpp"

OVERLAY_TEST(NinthHeavyRequestFindsNoRoom)
{
	overlay::WorkQueue queue;

	for (int i = 0; i < 8; i++) {
		CHECK(queue.push("OverlayCameraShot", "shot"));
	}

	CHECK(!queue.push("OverlayCameraShot", "shot"));
}

OVERLAY_TEST(FastReadsPassWhileHeavyRequestsAreFull)
{
	overlay::WorkQueue queue;

	for (int i = 0; i < 8; i++) {
		queue.push("OverlayCameraShot", "shot");
	}

	CHECK(queue.push("GetInputSettings", "read"));
}

OVERLAY_TEST(SixtyFifthRequestFindsNoRoom)
{
	overlay::WorkQueue queue;

	for (int i = 0; i < 64; i++) {
		CHECK(queue.push("GetInputSettings", "read"));
	}

	CHECK(!queue.push("GetInputSettings", "read"));
}

OVERLAY_TEST(TakenHeavyRequestFreesItsPlace)
{
	overlay::WorkQueue queue;
	std::string frame;

	for (int i = 0; i < 8; i++) {
		queue.push("OverlayCameraShot", "shot");
	}

	CHECK(queue.pop(frame));
	CHECK(queue.push("OverlayCameraShot", "shot"));
	CHECK(!queue.push("OverlayCameraShot", "shot"));
}

OVERLAY_TEST(QueueIsFirstInFirstOut)
{
	overlay::WorkQueue queue;
	std::string frame;

	queue.push("GetStats", "first");
	queue.push("OverlayCameraShot", "second");

	CHECK(queue.pop(frame));
	CHECK(frame == "first");
	CHECK(queue.pop(frame));
	CHECK(frame == "second");
	CHECK(!queue.pop(frame));
}

OVERLAY_TEST(ClearedQueueHasRoomAgain)
{
	overlay::WorkQueue queue;
	std::string frame;

	for (int i = 0; i < 8; i++) {
		queue.push("OverlayCameraShot", "shot");
	}

	queue.clear();

	CHECK(!queue.pop(frame));
	CHECK(queue.push("OverlayCameraShot", "shot"));
}
