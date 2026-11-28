/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "call_ticket.hpp"

namespace overlay {

bool CallTicket::begin()
{
	int waiting = 0;

	return stage.compare_exchange_strong(waiting, 1);
}

bool CallTicket::cancel()
{
	int waiting = 0;

	return stage.compare_exchange_strong(waiting, 2);
}

} // namespace overlay
