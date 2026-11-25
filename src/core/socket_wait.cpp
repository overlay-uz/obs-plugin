/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "socket_wait.hpp"

#ifdef _WIN32
#include <winsock2.h>
#else
#include <poll.h>
#endif

namespace overlay {

bool wait_ready(SocketHandle socket, Wanted wanted, std::chrono::milliseconds limit)
{
	pollfd watched = {};

	watched.fd = socket;
	watched.events = wanted == Wanted::Read ? POLLIN : POLLOUT;

#ifdef _WIN32
	int ready = WSAPoll(&watched, 1, static_cast<int>(limit.count()));
#else
	int ready = poll(&watched, 1, static_cast<int>(limit.count()));
#endif

	return ready > 0 && watched.revents != 0;
}

} // namespace overlay
