/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "look_download.hpp"

#include <algorithm>

namespace overlay::look {

namespace {

bool ends_with(const std::string &name, const std::string &ending)
{
	return name.size() > ending.size() && name.compare(name.size() - ending.size(), ending.size(), ending) == 0;
}

} // namespace

StingerDownloads::StingerDownloads(DownloadOptions given) : options(std::move(given)) {}

StingerDownloads::~StingerDownloads()
{
	stop();
}

FileAnswer StingerDownloads::ask(const Stinger &stinger)
{
	FileAnswer answer;
	std::string path = options.cached(stinger.sha256);

	if (!path.empty()) {
		answer.state = FileState::Ready;
		answer.path = path;

		return answer;
	}

	std::lock_guard<std::mutex> lock(mutex);

	if (busy) {
		// другой хэш больше не нужен, а после `stop` — и этот: загрузка обрывается, следующая просьба начнёт свою
		stopping = stopped || loading != stinger.sha256;

		return answer;
	}

	if (ended == stinger.sha256) {
		answer = ended_answer;
		ended.clear();
	}

	start(stinger);

	return answer;
}

/* start — новая загрузка в своём потоке; прошлый поток уже кончил работу. Под замком. */
void StingerDownloads::start(const Stinger &stinger)
{
	if (stopped) {
		return;
	}

	if (thread.joinable()) {
		thread.join();
	}

	busy = true;
	loading = stinger.sha256;
	stopping = false;
	thread = std::thread([this, stinger] { run(stinger); });
}

/*
 * run — загрузка, проверка размера и хэша, файл — в кэш; итог помнится для следующей просьбы.
 *
 * Заметки:
 * - Оборванная загрузка итога не оставляет: следующая просьба просто начнёт снова.
 */
void StingerDownloads::run(Stinger stinger)
{
	Fetched fetched = options.fetch(stinger.url, stopping);
	FileAnswer answer;

	if (!stopping && fetched.failure.empty()) {
		answer.words = file_refusal(fetched.bytes, stinger.sha256);
		answer.state = answer.words.empty() ? FileState::Ready : FileState::Refused;
	} else {
		answer.state = FileState::Failed;
		answer.words = fetched.failure.empty() ? "the stinger download was stopped" : fetched.failure;
	}

	if (answer.state == FileState::Ready && options.keep(stinger.sha256, fetched.bytes).empty()) {
		answer.state = FileState::Failed;
		answer.words = "the stinger file could not be saved";
	}

	std::lock_guard<std::mutex> lock(mutex);

	busy = false;
	loading.clear();

	if (answer.state != FileState::Ready && !stopping) {
		ended = stinger.sha256;
		ended_answer = answer;
	}
}

void StingerDownloads::stop()
{
	std::thread finishing;

	{
		std::lock_guard<std::mutex> lock(mutex);

		stopped = true;
		stopping = true;
		finishing = std::move(thread);
	}

	if (finishing.joinable()) {
		finishing.join();
	}
}

bool StingerDownloads::running()
{
	std::lock_guard<std::mutex> lock(mutex);

	return busy;
}

std::vector<std::string> files_to_prune(std::vector<CachedFile> files, const CacheNow &now)
{
	std::vector<std::string> pruned;
	size_t kept = 0;
	std::string current = now.current_sha256 + STINGER_EXTENSION;

	std::sort(files.begin(), files.end(),
		  [](const CachedFile &left, const CachedFile &right) { return left.written > right.written; });

	for (const CachedFile &file : files) {
		bool half = ends_with(file.name, PART_EXTENSION);
		bool other = ends_with(file.name, STINGER_EXTENSION) && file.name != current;

		if ((half && !now.downloading) || (other && kept >= CACHE_KEEP)) {
			pruned.push_back(file.name);
		} else if (other) {
			kept++;
		}
	}

	return pruned;
}

} // namespace overlay::look
