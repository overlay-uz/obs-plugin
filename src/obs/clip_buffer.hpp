/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <atomic>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <obs.h>

#include "../core/clip_plan.hpp"

namespace overlay {

/* ClipBufferEvents — что случилось с выходом; оба зовутся в потоке интерфейса. */
struct ClipBufferEvents {
	std::function<void(const std::string &raw)> saved; // сырой дописан
	std::function<void()> stopped;                     // выход погас: по просьбе или сам
};

/*
 * ClipBuffer — свой экземпляр выхода OBS `replay_buffer` на кодировщиках эфира: последние две минуты в памяти.
 *
 * Заметки:
 * - Только поток интерфейса; сигналы выхода приходят из чужих потоков и перекладываются в него.
 * - Погашенный выход не отпускается, пока пишет файл: `obs_output_release` ждал бы конца записи. Он лежит в
 *   `retired`, `saved` ещё слышен, а уносит его `tidy`.
 * - Буфер повторов и запись стримера — другие экземпляры: их этот класс не видит.
 */
class ClipBuffer {
public:
	explicit ClipBuffer(ClipBufferEvents events);
	~ClipBuffer();

	ClipBuffer(const ClipBuffer &) = delete;
	ClipBuffer &operator=(const ClipBuffer &) = delete;

	/* start — завести буфер, что пишет в папку `folder`; не завёлся — почему. */
	std::optional<clip::Failure> start(const std::string &folder);

	/* save — записать буфер сырым `raw`. */
	void save(const std::string &raw);

	/* forget — запись сырого больше не ждут: дописан он или вышел его срок. */
	void forget(const std::string &raw);

	/* stop — погасить; начатая запись дописывается. */
	void stop();

	/* fell — буфер встал без просьбы; такой уже отложен к погашенным. */
	bool fell();

	/* ending — погашенный выход ещё держит кодировщик эфира. */
	bool ending() const;

	/* tidy — отпустить погашенные, что ничего больше не пишут. */
	void tidy();

	/* idle — нет ни буфера, ни погашенных. */
	bool idle() const;

	/* close — OBS выходит: погасить и отпустить всё сразу. */
	void close();

private:
	/* Held — выход и сырой, запись которого он должен. */
	struct Held {
		ClipBuffer *owner = nullptr;
		obs_output_t *output = nullptr;
		std::string raw;
	};

	static void on_saved(void *param, calldata_t *);
	static void on_stop(void *param, calldata_t *);
	static void hook(Held *held, bool on);
	static void let_go(Held &held);
	static bool may_go(const Held &held);

	void later(std::function<void()> work);

	const ClipBufferEvents events;
	std::unique_ptr<Held> current;
	std::vector<std::unique_ptr<Held>> retired;
	std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>>(true);
};

} // namespace overlay
