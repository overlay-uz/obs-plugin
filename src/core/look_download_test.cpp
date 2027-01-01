/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "look_download.hpp"

#include <algorithm>
#include <chrono>
#include <future>
#include <map>
#include <memory>
#include <string>
#include <thread>

#include "sha256.hpp"
#include "testing.hpp"

/*
 * Загрузка стингера в фоне с подделкой сети: `ask` не ждёт загрузку, сбой отвечается один раз, `stop` обрывает
 * зависшую загрузку. Подделка смотрит на флаг обрыва раз в миллисекунду; в плагине его читает
 * `CURLOPT_XFERINFOFUNCTION` не реже раза в секунду.
 */

namespace {

using Clock = std::chrono::steady_clock;
using overlay::look::FileState;

const std::chrono::seconds PATIENCE = std::chrono::seconds(10);  // сколько тест ждёт конца загрузки
const std::chrono::seconds STOP_BOUND = std::chrono::seconds(2); // `stop` возвращается не дольше
const std::chrono::seconds HOLD_CAP = std::chrono::seconds(5);   // дольше подделка сеть не держит: тест не виснет

/* FakeNet — сеть и кэш подделки: байты по адресу, держит ли сеть ответ, сколько было загрузок. */
struct FakeNet {
	std::map<std::string, std::string> files;
	std::map<std::string, std::string> cache;
	std::atomic<bool> hold{false};
	std::atomic<int> fetches{0};
	std::string failure;
};

overlay::look::DownloadOptions options_of(FakeNet &net)
{
	overlay::look::DownloadOptions options;

	options.fetch = [&net](const std::string &url, const std::atomic<bool> &stop) {
		overlay::look::Fetched fetched;

		net.fetches++;

		Clock::time_point until = Clock::now() + HOLD_CAP;

		while (net.hold && !stop && Clock::now() < until) {
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
		}

		fetched.bytes = net.files[url];
		fetched.failure = net.failure;

		return fetched;
	};
	options.cached = [&net](const std::string &sha256) {
		return net.cache.count(sha256) > 0 ? net.cache[sha256] : std::string();
	};
	options.keep = [&net](const std::string &sha256, const std::string &) {
		net.cache[sha256] = "C:/cache/" + sha256 + ".webm";

		return net.cache[sha256];
	};

	return options;
}

overlay::look::Stinger stinger_of(FakeNet &net, const std::string &bytes)
{
	overlay::look::Stinger stinger;

	stinger.sha256 = overlay::sha256_hex(bytes);
	stinger.url = "https://app.overlay.uz/looks/stingers/" + stinger.sha256 + ".webm";
	net.files[stinger.url] = bytes;

	return stinger;
}

bool settles(overlay::look::StingerDownloads &downloads)
{
	Clock::time_point until = Clock::now() + PATIENCE;

	while (downloads.running() && Clock::now() < until) {
		std::this_thread::sleep_for(std::chrono::milliseconds(1));
	}

	return !downloads.running();
}

} // namespace

OVERLAY_TEST(ASlowDownloadNeverHoldsTheRequest)
{
	FakeNet net;
	overlay::look::StingerDownloads downloads(options_of(net));
	overlay::look::Stinger stinger = stinger_of(net, "stinger");

	net.hold = true;

	Clock::time_point start = Clock::now();
	overlay::look::FileAnswer first = downloads.ask(stinger);
	overlay::look::FileAnswer second = downloads.ask(stinger);
	Clock::duration asked = Clock::now() - start;
	bool still_loading = downloads.running();

	net.hold = false;

	bool settled = settles(downloads);
	overlay::look::FileAnswer ready = downloads.ask(stinger);

	CHECK(asked < STOP_BOUND);
	CHECK(first.state == FileState::Busy);
	CHECK(second.state == FileState::Busy);
	CHECK(still_loading);
	CHECK(settled);
	CHECK(ready.state == FileState::Ready);
	CHECK(ready.path == "C:/cache/" + stinger.sha256 + ".webm");
	CHECK(net.fetches == 1);
}

OVERLAY_TEST(StopAbortsAHangingDownloadWithinItsBound)
{
	FakeNet net;
	overlay::look::StingerDownloads downloads(options_of(net));

	net.hold = true;
	downloads.ask(stinger_of(net, "stinger"));

	Clock::time_point start = Clock::now();

	downloads.stop();

	Clock::duration took = Clock::now() - start;

	CHECK(took < STOP_BOUND);
	CHECK(!downloads.running());
	CHECK(downloads.ask(stinger_of(net, "other")).state == FileState::Busy);
	CHECK(!downloads.running());
}

/* OBS закрывается и ждёт конца загрузки, а поток запросов просит тот же файл: обрыв остаётся в силе. */
OVERLAY_TEST(TheSameAskDuringTheStopLeavesTheDownloadAborted)
{
	FakeNet net;
	overlay::look::Stinger stinger = stinger_of(net, "stinger");
	overlay::look::DownloadOptions options = options_of(net);
	std::promise<void> aborted;
	std::promise<void> asked_again;
	bool still_aborted = false;

	options.fetch = [&aborted, &asked_again, &still_aborted](const std::string &, const std::atomic<bool> &stop) {
		Clock::time_point until = Clock::now() + HOLD_CAP;

		while (!stop && Clock::now() < until) {
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
		}

		aborted.set_value();
		asked_again.get_future().wait();
		still_aborted = stop;

		return overlay::look::Fetched{"", "aborted"};
	};

	overlay::look::StingerDownloads downloads(options);

	downloads.ask(stinger);

	std::thread exiting([&downloads] { downloads.stop(); });

	aborted.get_future().wait();
	downloads.ask(stinger);
	asked_again.set_value();
	exiting.join();

	CHECK(still_aborted);
}

OVERLAY_TEST(AFailedDownloadAnswersOnceAndTriesAgain)
{
	FakeNet net;
	overlay::look::StingerDownloads downloads(options_of(net));
	overlay::look::Stinger stinger = stinger_of(net, "stinger");

	net.failure = "the stinger file did not download: HTTP 503";
	downloads.ask(stinger);
	settles(downloads);
	net.failure.clear();

	overlay::look::FileAnswer failed = downloads.ask(stinger);
	bool retried = settles(downloads);
	overlay::look::FileAnswer ready = downloads.ask(stinger);

	CHECK(failed.state == FileState::Failed);
	CHECK(failed.words == "the stinger file did not download: HTTP 503");
	CHECK(retried);
	CHECK(net.fetches == 2);
	CHECK(ready.state == FileState::Ready);
}

OVERLAY_TEST(AFileWithAnotherHashIsRefusedOnce)
{
	FakeNet net;
	overlay::look::StingerDownloads downloads(options_of(net));
	overlay::look::Stinger stinger = stinger_of(net, "stinger");

	net.files[stinger.url] = "tampered";
	downloads.ask(stinger);
	settles(downloads);

	overlay::look::FileAnswer refused = downloads.ask(stinger);

	settles(downloads);

	CHECK(refused.state == FileState::Refused);
	CHECK(refused.words == "the stinger file has another sha256");
	CHECK(net.cache.empty());
}

OVERLAY_TEST(AnotherHashStopsTheRunningDownload)
{
	FakeNet net;
	overlay::look::StingerDownloads downloads(options_of(net));
	overlay::look::Stinger old_look = stinger_of(net, "old");
	overlay::look::Stinger new_look = stinger_of(net, "new");

	net.hold = true;
	downloads.ask(old_look);

	overlay::look::FileAnswer waiting = downloads.ask(new_look);
	bool settled = settles(downloads);

	net.hold = false;
	downloads.ask(new_look);
	settles(downloads);

	CHECK(waiting.state == FileState::Busy);
	CHECK(settled);
	CHECK(net.cache.count(old_look.sha256) == 0);
	CHECK(downloads.ask(new_look).state == FileState::Ready);
}

OVERLAY_TEST(ThePruneKeepsTheCurrentAndTheFourNewest)
{
	std::vector<overlay::look::CachedFile> files = {
		{"a.webm", 1}, {"b.webm", 2}, {"c.webm", 3},   {"d.webm", 4},
		{"e.webm", 5}, {"f.webm", 6}, {"now.webm", 0},
	};

	std::vector<std::string> pruned = overlay::look::files_to_prune(files, {"now", false});

	CHECK(pruned.size() == 2);
	CHECK(std::find(pruned.begin(), pruned.end(), "a.webm") != pruned.end());
	CHECK(std::find(pruned.begin(), pruned.end(), "b.webm") != pruned.end());
	CHECK(std::find(pruned.begin(), pruned.end(), "now.webm") == pruned.end());
}

OVERLAY_TEST(AFewCachedFilesAreNeverPruned)
{
	std::vector<overlay::look::CachedFile> files = {{"a.webm", 1}, {"now.webm", 2}};

	CHECK(overlay::look::files_to_prune(files, {"now", false}).empty());
}

/* Питание пропало посреди записи: половина лежит в кэше, пока её не уберут; пока загрузка идёт, половина — её. */
OVERLAY_TEST(AHalfWrittenStingerGoesOnlyWhenNothingDownloads)
{
	std::vector<overlay::look::CachedFile> files = {
		{"half.webm.part", 9}, {"a.webm", 1}, {"b.webm", 2}, {"c.webm", 3}, {"d.webm", 4}, {"now.webm", 5},
	};

	std::vector<std::string> idle = overlay::look::files_to_prune(files, {"now", false});
	std::vector<std::string> downloading = overlay::look::files_to_prune(files, {"now", true});

	CHECK(idle == std::vector<std::string>({"half.webm.part"}));
	CHECK(downloading.empty());
}

OVERLAY_TEST(AFileOfAnotherKindIsNeverPruned)
{
	std::vector<overlay::look::CachedFile> files = {
		{"a.webm", 9}, {"b.webm", 8}, {"c.webm", 7}, {"d.webm", 6}, {"notes.txt", 1}, {"movie.part", 1},
	};

	CHECK(overlay::look::files_to_prune(files, {"now", false}).empty());
}
