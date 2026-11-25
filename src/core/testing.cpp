/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "testing.hpp"

#include <cstdio>

namespace overlay::testing {

namespace {

int failures = 0;
const char *current = ""; // имя идущего теста — в строку провала

} // namespace

std::vector<Case> &cases()
{
	static std::vector<Case> all;

	return all;
}

Register::Register(const char *name, Body body)
{
	cases().push_back({name, body});
}

void check(bool passed, const char *expression, Place place)
{
	if (passed) {
		return;
	}

	failures++;
	std::printf("  FAIL %s at %s:%d: %s\n", current, place.file, place.line, expression);
}

} // namespace overlay::testing

/* main — прогон всех тестов; имя теста печатается до него, чтобы упавший тест было видно. */
int main()
{
	for (const overlay::testing::Case &test : overlay::testing::cases()) {
		overlay::testing::current = test.name;
		std::printf("%s\n", test.name);
		std::fflush(stdout);
		test.body();
	}

	std::printf("%zu tests, %d failed checks\n", overlay::testing::cases().size(), overlay::testing::failures);

	return overlay::testing::failures == 0 ? 0 : 1;
}
