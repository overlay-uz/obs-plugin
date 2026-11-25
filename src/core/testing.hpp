/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <vector>

namespace overlay::testing {

/*
 * Маленький набор тестов для кода без OBS: его собирает `g++` на любой машине (`test.sh`).
 *
 * Заметки:
 * - Тест — функция без параметров, объявленная через `OVERLAY_TEST(Имя)`; имя — одно
 *   утверждение в CamelCase, как у тестов Go.
 * - `CHECK` не прерывает тест: провал печатается с файлом и строкой, и прогон завершается
 *   с кодом 1.
 */

using Body = void (*)();

/* Case — тест: имя и тело. */
struct Case {
	const char *name;
	Body body;
};

/* cases — все тесты прогона. */
std::vector<Case> &cases();

/* Register — записывает тест в прогон при старте программы. */
struct Register {
	Register(const char *name, Body body);
};

/* Place — где в тесте стоит проверка. */
struct Place {
	const char *file;
	int line;
};

/* check — проверка условия: провал печатается и запоминается. */
void check(bool passed, const char *expression, Place place);

} // namespace overlay::testing

#define OVERLAY_TEST(name)                                              \
	static void name();                                             \
	static overlay::testing::Register name##_register(#name, name); \
	static void name()

#define CHECK(condition) overlay::testing::check((condition), #condition, {__FILE__, __LINE__})
