/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "multistream.hpp"

#include <algorithm>

#include <plugin-support.h>

namespace overlay {

/*
 * leave_connecting — новый эфир застал цели прошлого в соединении: каждая остановится, как соединится или
 * откажет, и тогда стартует заново (`start_again`).
 *
 * Заметки:
 * - Погасить такой выход сразу можно только силой, а это ждёт конца соединения в потоке интерфейса.
 * - Второй выход рядом не стартует: у площадки один ключ, и две передачи разом она принимает за сбой.
 */
void Multistream::leave_connecting()
{
	std::lock_guard<std::mutex> lock(mutex);

	for (auto &entry : running) {
		Running &one = *entry.second;

		one.again = multistream::still_connects(one.state);
		one.asked = one.asked || one.again;
	}
}

void Multistream::start_again(const std::string &id)
{
	std::vector<local::StoredTarget> list = targets();
	auto stored =
		std::find_if(list.begin(), list.end(), [&id](const local::StoredTarget &one) { return one.id == id; });

	if (stored != list.end() && stored->enabled && air_open && !exiting) {
		start_stored(*stored, StartWay::OnAir);
	}
}

void Multistream::stop_late(Running *late)
{
	obs_output_t *output = nullptr;

	{
		std::lock_guard<std::mutex> lock(mutex);

		for (auto &entry : running) {
			Running &one = *entry.second;

			if (&one == late && (one.asked || !air_open)) {
				output = obs_output_get_ref(one.output.output);
				obs_log(LOG_INFO, "multistream target %s: connected after the stop, stopping it",
					one.id.c_str());
			}
		}
	}

	if (output != nullptr) {
		obs_output_force_stop(output);
		obs_output_release(output);
	}
}

} // namespace overlay
