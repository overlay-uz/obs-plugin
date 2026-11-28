/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "call_ticket.hpp"

#include "testing.hpp"

OVERLAY_TEST(CancelledWorkNeverBegins)
{
	overlay::CallTicket ticket;

	CHECK(ticket.cancel());
	CHECK(!ticket.begin());
}

OVERLAY_TEST(BegunWorkCannotBeCancelled)
{
	overlay::CallTicket ticket;

	CHECK(ticket.begin());
	CHECK(!ticket.cancel());
	CHECK(!ticket.begin());
}
