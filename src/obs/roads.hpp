/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <atomic>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <curl/curl.h>

#include "../core/roads.hpp"

namespace overlay {

/*
 * Roads — поток дорог к сервисам донатов: соединения libcurl и байты между ними и книгой (`road::Book`).
 *
 * Заметки:
 * - Поток один на все дороги и встаёт с первой просьбой: комната без дорог не платит ничем. Соединения идут через
 *   `curl_multi`: имя, что ищется десять секунд, не держит живую дорогу.
 * - Поток запросов только пишет в книгу и будит поток дорог; события забирает поток связи (`due`), когда сокет к серверу
 *   готов их нести.
 * - Выход OBS и конец связи закрывают всё сразу: поиск имени libcurl доживает в своём потоке сам
 *   (`CURLOPT_QUICK_EXIT`).
 */
class Roads {
public:
	/* Say — строка журнала OBS. */
	using Say = std::function<void(const std::string &line)>;

	explicit Roads(Say say);
	~Roads();

	Roads(const Roads &) = delete;
	Roads &operator=(const Roads &) = delete;

	/* handlers — три запроса дорог для потока запросов; `life` — жизнь связи, из которой пришёл запрос. */
	road::RoadHandlers handlers(long long life);

	/* due — кадры событий серверу, по порядку; зовёт поток связи перед отправкой. */
	std::vector<std::string> due();

	/* link_ended — жизнь связи с сервером кончилась: дорог нет. */
	void link_ended(long long life);

	/* stop — закрыть всё и дождаться потока; после него дорог не будет. Можно звать повторно. */
	void stop();

private:
	/* Wire — соединение одной дороги. */
	struct Wire {
		CURL *curl = nullptr;
		bool standing = false;
	};

	Answer open(const road::Call &call, const std::string &place);
	bool stand_up();
	void wake();
	void run();
	void turn();
	void drop_gone();
	void begin(const road::Start &start);
	void settle();
	void carry(long long id, Wire &wire);
	bool write_out(long long id, Wire &wire);
	void read_in(long long id, Wire &wire);
	void end(long long id, const char *reason);
	std::vector<curl_waitfd> waits();
	void drop(Wire &wire);

	const Say say;
	std::mutex mutex; // книга и поток; сеть под ним не ждут
	road::Book book;
	std::thread thread;
	CURLM *multi = nullptr;           // живёт от первой просьбы до `stop`
	std::atomic<bool> running{false}; // поток стоит
	std::atomic<bool> leaving{false}; // пора кончать
	bool closed = false;
	std::map<long long, Wire> wires; // `id` дороги → соединение; только поток дорог
};

} // namespace overlay
