/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "latest.hpp"

#include "testing.hpp"

OVERLAY_TEST(SlotTakesTheNewestValue)
{
	overlay::LatestSlot<int> slot;

	slot.put(1);
	slot.put(2);
	slot.put(3);

	std::optional<int> taken = slot.take();

	CHECK(taken.has_value() && *taken == 3);
	CHECK(!slot.take().has_value());
}

OVERLAY_TEST(SlotAsksForATakeOnlyWhenItWasEmpty)
{
	overlay::LatestSlot<int> slot;

	CHECK(slot.put(1));
	CHECK(!slot.put(2));

	slot.take();

	CHECK(slot.put(3));
}

OVERLAY_TEST(EmptySlotGivesNothing)
{
	overlay::LatestSlot<int> slot;

	CHECK(!slot.take().has_value());
}
