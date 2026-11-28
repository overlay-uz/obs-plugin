/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "hello_gate.hpp"

namespace overlay {

void HelloGate::close()
{
	opened = false;
	held.clear();
}

bool HelloGate::hold(std::string &frame)
{
	if (opened) {
		return false;
	}

	if (held.size() < HELD_LIMIT) {
		held.push_back(std::move(frame));
	}

	return true;
}

std::vector<std::string> HelloGate::open()
{
	std::vector<std::string> released;

	opened = true;
	released.swap(held);

	return released;
}

} // namespace overlay
