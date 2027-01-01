/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <atomic>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "look_parts.hpp"

namespace overlay::look {

/* Fetched — ответ загрузки: байты (не больше `FILE_LIMIT + 1`) и сбой словами; пусто — загрузилось. */
struct Fetched {
	std::string bytes;
	std::string failure;
};

/* DownloadOptions — чем грузить, где искать готовый файл и куда класть проверенный. */
struct DownloadOptions {
	std::function<Fetched(const std::string &url, const std::atomic<bool> &stop)> fetch; // бросает работу на `stop`
	std::function<std::string(const std::string &sha256)> cached; // путь проверенного файла в кэше; нет — пусто
	std::function<std::string(const std::string &sha256, const std::string &bytes)> keep; // путь или пусто
};

/* FileState — что с файлом стингера сейчас. */
enum class FileState { Ready, Busy, Failed, Refused };

/* FileAnswer — состояние, путь готового файла и слова сбоя или отказа. */
struct FileAnswer {
	FileState state = FileState::Busy;
	std::string path;
	std::string words;
};

/*
 * StingerDownloads — файл стингера в фоне: свой поток, одна загрузка за раз, поток запросов никогда не ждёт сеть.
 *
 * Заметки:
 * - `ask` не ждёт: файл в кэше — `Ready`; грузится — `Busy` (сервер пришлёт снова); прошлая загрузка этого хэша
 *   кончилась сбоем или отказом — его слова один раз, и тут же новая попытка.
 * - Просьба другого хэша обрывает идущую загрузку: нужен только последний вид.
 * - `stop` поднимает флаг, который загрузка читает (`CURLOPT_XFERINFOFUNCTION` в плагине, не реже раза в секунду), и
 *   дожидается её конца: выход OBS не ждёт сеть. Просьба, что пришла в этот миг, флага не снимает.
 */
class StingerDownloads {
public:
	explicit StingerDownloads(DownloadOptions options);
	~StingerDownloads();

	StingerDownloads(const StingerDownloads &) = delete;
	StingerDownloads &operator=(const StingerDownloads &) = delete;

	/* ask — файл этого стингера: готов, грузится, сбой или отказ; из потока запросов, не ждёт. */
	FileAnswer ask(const Stinger &stinger);

	/* stop — оборвать загрузку и дождаться её конца; новых нет. Можно звать повторно. */
	void stop();

	/* running — идёт ли загрузка. */
	bool running();

private:
	void run(Stinger stinger);
	void start(const Stinger &stinger);

	DownloadOptions options;
	std::mutex mutex;
	std::thread thread;
	std::atomic<bool> stopping{false}; // флаг обрыва для идущей загрузки
	bool stopped = false;              // `stop` уже был: новых загрузок нет
	bool busy = false;                 // загрузка идёт
	std::string loading;               // хэш идущей загрузки
	std::string ended;                 // хэш последней загрузки, что кончилась сбоем или отказом
	FileAnswer ended_answer;           // её слова
};

const char *const STINGER_EXTENSION = ".webm";
const char *const PART_EXTENSION = ".webm.part"; // файл, который ещё пишется

/* CachedFile — файл в папке кэша: имя и время записи (больше — новее). */
struct CachedFile {
	std::string name;
	long long written = 0;
};

const size_t CACHE_KEEP = 4; // сколько новейших файлов, кроме текущего, остаётся в кэше

/* CacheNow — чей файл стоит в переходе и идёт ли загрузка. */
struct CacheNow {
	std::string current_sha256;
	bool downloading = false;
};

/*
 * files_to_prune — какие файлы кэша удалить: остаются текущий (`<sha256>.webm`) и `CACHE_KEEP` новейших.
 *
 * Заметки:
 * - Недописанный файл (`<sha256>.webm.part`) остаётся после пропавшего питания; пока загрузка идёт, он нужен ей.
 */
std::vector<std::string> files_to_prune(std::vector<CachedFile> files, const CacheNow &now);

} // namespace overlay::look
