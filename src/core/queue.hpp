/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <cstddef>
#include <deque>
#include <string>

namespace overlay {

/* is_heavy — запрос занимает графику OBS: снимок источника. */
bool is_heavy(const std::string &type);

/*
 * WorkQueue — очередь потока запросов; полная отвечает 901, и сервер спросит снова.
 *
 * Заметки:
 * - Тяжёлых запросов ждут не больше 8. Быстрые чтения ждут в той же очереди, но до 64: сервер
 *   шлёт их пачкой (настройки всех браузерных источников), и 8 рвали бы каждую пачку.
 * - Не потокобезопасна: замок держит поток, который её зовёт.
 *
 * Подробно: книга overlay.uz о плагине «Плагин»
 */
class WorkQueue {
public:
	/* push — положить кадр запроса типа `type`; ложь — места нет. */
	bool push(const std::string &type, std::string frame);

	/* pop — первый кадр очереди; ложь — очередь пуста. */
	bool pop(std::string &frame);

	/* clear — забыть всё: связь кончилась, отвечать некому. */
	void clear();

private:
	struct Job {
		std::string frame;
		bool heavy;
	};

	std::deque<Job> jobs;
	size_t heavy_count = 0;

	static constexpr size_t HEAVY_LIMIT = 8;
	static constexpr size_t TOTAL_LIMIT = 64;
};

} // namespace overlay
