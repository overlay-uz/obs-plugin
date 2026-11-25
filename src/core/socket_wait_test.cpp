/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "socket_wait.hpp"

#include <sys/resource.h>
#include <unistd.h>

#include "testing.hpp"

namespace {

const int HIGH_NUMBER = 1500; // выше `FD_SETSIZE` (1024): здесь `select()` писал бы мимо `fd_set`

/* HighPipe — труба, чьи концы стоят на номерах выше `FD_SETSIZE`. */
struct HighPipe {
	int read_end = -1;
	int write_end = -1;

	HighPipe()
	{
		rlimit files = {};
		rlim_t wanted = static_cast<rlim_t>(HIGH_NUMBER + 2);

		getrlimit(RLIMIT_NOFILE, &files);

		if (files.rlim_cur < wanted && files.rlim_max >= wanted) {
			files.rlim_cur = wanted;
			setrlimit(RLIMIT_NOFILE, &files);
		}

		int ends[2] = {-1, -1};

		if (pipe(ends) != 0) {
			return;
		}

		read_end = dup2(ends[0], HIGH_NUMBER);
		write_end = dup2(ends[1], HIGH_NUMBER + 1);
		close(ends[0]);
		close(ends[1]);
	}

	~HighPipe()
	{
		close(read_end);
		close(write_end);
	}
};

} // namespace

OVERLAY_TEST(SocketAboveTheSelectSetIsReadableOnceDataArrives)
{
	HighPipe link;

	CHECK(link.read_end == HIGH_NUMBER);
	CHECK(write(link.write_end, "x", 1) == 1);
	CHECK(overlay::wait_ready(link.read_end, overlay::Wanted::Read, std::chrono::milliseconds(20)));
}

OVERLAY_TEST(SocketWithoutDataIsNotReadableWithinItsLimit)
{
	HighPipe link;

	CHECK(link.read_end == HIGH_NUMBER);
	CHECK(!overlay::wait_ready(link.read_end, overlay::Wanted::Read, std::chrono::milliseconds(20)));
}

OVERLAY_TEST(SocketAboveTheSelectSetIsWritable)
{
	HighPipe link;

	CHECK(link.write_end == HIGH_NUMBER + 1);
	CHECK(overlay::wait_ready(link.write_end, overlay::Wanted::Write, std::chrono::milliseconds(20)));
}
