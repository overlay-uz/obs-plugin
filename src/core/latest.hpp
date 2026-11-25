/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <mutex>
#include <optional>
#include <utility>

namespace overlay {

/*
 * LatestSlot — место для самого нового значения между двумя потоками: не взятое ещё значение
 * заменяется новым.
 *
 * Заметки:
 * - Так виды дока не копятся в очереди интерфейса: поток запросов кладёт, поток интерфейса берёт
 *   только последний, и OBS не перестраивает доки по виду, который уже устарел.
 * - `put` говорит, было ли место пусто: только тогда интерфейс зовут взять, иначе зов уже в пути.
 */
template<typename Value> class LatestSlot {
public:
	/* put — положить значение; истина — место было пусто, и брать надо позвать. */
	bool put(Value value)
	{
		std::lock_guard<std::mutex> lock(mutex);
		bool was_empty = !held.has_value();

		held = std::move(value);

		return was_empty;
	}

	/* take — взять значение и освободить место; пусто — брать нечего. */
	std::optional<Value> take()
	{
		std::lock_guard<std::mutex> lock(mutex);
		std::optional<Value> taken;

		taken.swap(held);

		return taken;
	}

private:
	std::mutex mutex;
	std::optional<Value> held;
};

} // namespace overlay
