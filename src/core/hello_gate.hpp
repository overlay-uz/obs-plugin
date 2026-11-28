/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <string>
#include <vector>

namespace overlay {

/*
 * HelloGate — события новой жизни связи ждут, пока уйдёт `PluginHello`.
 *
 * Заметки:
 * - Сервер отбрасывает свои события плагина, пока не узнал его по hello: состояние целей и холста,
 *   ушедшее раньше hello, потерялось бы, и после переподключения панель показала бы не те выходы.
 * - Ждут не больше `HELD_LIMIT` кадров, лишние отбрасываются: hello уходит первым же кадром, долго
 *   копить нечего.
 * - Не потокобезопасен: замок держит тот, кто зовёт.
 */
class HelloGate {
public:
	static const size_t HELD_LIMIT = 64;

	/* close — новая жизнь связи: hello ещё не ушёл. */
	void close();

	/* hold — придержать кадр до hello; ложь — hello уже ушёл, кадр идёт сразу. */
	bool hold(std::string &frame);

	/* open — hello ушёл: придержанные кадры в порядке прихода. */
	std::vector<std::string> open();

private:
	bool opened = false;
	std::vector<std::string> held;
};

} // namespace overlay
