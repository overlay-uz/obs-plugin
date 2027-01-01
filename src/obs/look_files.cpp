/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "look_files.hpp"

#include <cstdio>
#include <vector>

#include <sys/stat.h>

#include <curl/curl.h>
#include <obs-module.h>
#include <plugin-support.h>
#include <util/platform.h>

namespace overlay::look {

namespace {

const long CONNECT_TIMEOUT_MS = 10000;
const long LOW_SPEED_BYTES = 1024; // медленнее 1 КиБ/с дольше `LOW_SPEED_SECONDS` — обрыв
const long LOW_SPEED_SECONDS = 30;
const long HTTP_OK = 200;

/* Body — куда пишется ответ и чем обрывается загрузка. */
struct Body {
	std::string bytes;
	const std::atomic<bool> *stop;
};

/* on_body — кусок ответа; сверх `FILE_LIMIT + 1` байт загрузка обрывается: размер уже судит `file_refusal`. */
size_t on_body(char *data, size_t size, size_t count, void *param)
{
	Body *body = static_cast<Body *>(param);
	size_t length = size * count;
	size_t room = FILE_LIMIT + 1 - body->bytes.size();

	body->bytes.append(data, length < room ? length : room);

	return length <= room ? length : 0;
}

/* on_progress — libcurl зовёт его и без данных, не реже раза в секунду: ненулевой ответ обрывает загрузку. */
int on_progress(void *param, curl_off_t, curl_off_t, curl_off_t, curl_off_t)
{
	return *static_cast<Body *>(param)->stop ? 1 : 0;
}

Fetched fetch(const std::string &url, const std::atomic<bool> &stop)
{
	Fetched fetched;
	Body body;
	CURL *curl = curl_easy_init();
	long status = 0;

	body.stop = &stop;

	if (curl == nullptr) {
		fetched.failure = "libcurl did not start";

		return fetched;
	}

	curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
	curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 0L);
	curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
	// поиск имени libcurl не отменяет: без этого обрыв ждал бы ответа DNS, а его ждёт окно OBS
	curl_easy_setopt(curl, CURLOPT_QUICK_EXIT, 1L);
	curl_easy_setopt(curl, CURLOPT_USERAGENT, "overlay-uz-plugin");
	curl_easy_setopt(curl, CURLOPT_SSL_OPTIONS, static_cast<long>(CURLSSLOPT_REVOKE_BEST_EFFORT));
	curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, CONNECT_TIMEOUT_MS);
	curl_easy_setopt(curl, CURLOPT_LOW_SPEED_LIMIT, LOW_SPEED_BYTES);
	curl_easy_setopt(curl, CURLOPT_LOW_SPEED_TIME, LOW_SPEED_SECONDS);
	curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, on_body);
	curl_easy_setopt(curl, CURLOPT_WRITEDATA, &body);
	curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
	curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, on_progress);
	curl_easy_setopt(curl, CURLOPT_XFERINFODATA, &body);

	CURLcode code = curl_easy_perform(curl);

	curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
	curl_easy_cleanup(curl);

	bool cut_over = body.bytes.size() > FILE_LIMIT;

	fetched.bytes = std::move(body.bytes);

	if (!cut_over && code != CURLE_OK) {
		fetched.failure = std::string("the stinger file did not download: ") + curl_easy_strerror(code);
	} else if (!cut_over && status != HTTP_OK) {
		fetched.failure = "the stinger file did not download: HTTP " + std::to_string(status);
	}

	return fetched;
}

std::string config_path(const std::string &name)
{
	char *found = obs_module_config_path(name.c_str());
	std::string copy = found == nullptr ? "" : found;

	bfree(found);

	return copy;
}

std::string file_path(const std::string &sha256)
{
	return config_path("looks/" + sha256 + STINGER_EXTENSION);
}

/* read_bytes — файл целиком, не больше `FILE_LIMIT + 1` байт; нет файла — пусто. */
std::string read_bytes(const std::string &path)
{
	FILE *file = os_fopen(path.c_str(), "rb");
	std::string bytes;

	if (file == nullptr) {
		return bytes;
	}

	bytes.resize(FILE_LIMIT + 1);
	bytes.resize(fread(bytes.data(), 1, bytes.size(), file));
	fclose(file);

	return bytes;
}

bool write_bytes(const std::string &path, const std::string &bytes)
{
	FILE *file = os_fopen(path.c_str(), "wb");

	if (file == nullptr) {
		return false;
	}

	bool written = fwrite(bytes.data(), 1, bytes.size(), file) == bytes.size();

	return fclose(file) == 0 && written;
}

/* cached — путь файла в кэше, если он есть и проверку проходит. */
std::string cached(const std::string &sha256)
{
	std::string path = file_path(sha256);
	bool good = !path.empty() && os_file_exists(path.c_str()) && file_refusal(read_bytes(path), sha256).empty();

	return good ? path : "";
}

/* keep — проверенные байты под временным именем, затем на место; путь или пусто. */
std::string keep(const std::string &sha256, const std::string &bytes)
{
	std::string path = file_path(sha256);
	std::string temporary = config_path("looks/" + sha256 + PART_EXTENSION);

	os_mkdirs(config_path("looks").c_str());
	os_unlink(path.c_str());

	if (path.empty() || !write_bytes(temporary, bytes) || os_rename(temporary.c_str(), path.c_str()) != 0) {
		os_unlink(temporary.c_str());

		return "";
	}

	return path;
}

} // namespace

DownloadOptions download_options()
{
	DownloadOptions options;

	options.fetch = fetch;
	options.cached = cached;
	options.keep = keep;

	return options;
}

void prune_cache(const CacheNow &now)
{
	std::string folder = config_path("looks");
	os_dir_t *dir = folder.empty() ? nullptr : os_opendir(folder.c_str());
	std::vector<CachedFile> files;

	for (os_dirent *entry = dir != nullptr ? os_readdir(dir) : nullptr; entry != nullptr; entry = os_readdir(dir)) {
		std::string name = entry->d_name;
		struct stat facts = {};

		if (!entry->directory && os_stat((folder + "/" + name).c_str(), &facts) == 0) {
			files.push_back({name, static_cast<long long>(facts.st_mtime)});
		}
	}

	if (dir != nullptr) {
		os_closedir(dir);
	}

	for (const std::string &name : files_to_prune(files, now)) {
		os_unlink((folder + "/" + name).c_str());
	}
}

} // namespace overlay::look
