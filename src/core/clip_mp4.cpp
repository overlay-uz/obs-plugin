/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "clip_mp4.hpp"

#include <algorithm>
#include <chrono>
#include <fstream>
#include <optional>
#include <thread>
#include <vector>

#include "clip_mp4_boxes.hpp"
#include "clip_mp4_movie.hpp"
#include "clip_mp4_plan.hpp"
#include "clip_mp4_write.hpp"

namespace overlay::clip {

namespace {

namespace fs = std::filesystem;

using namespace mp4;

const uint64_t MOVIE_CAP = 64 * 1024 * 1024; // больше `moov` не читается: у файла на две минуты он около 200 КиБ
const uint64_t TYPE_CAP = 4096;              // и больше `ftyp`
const size_t COPY_BYTES = 1024 * 1024;       // столько данных клипа в памяти разом

/* Raw — открытый исходник: его тип и дорожки; `reason` не пуст — не читается. */
struct Raw {
	std::string reason;
	std::ifstream file;
	uint64_t size = 0;
	std::string type; // бокс ftyp целиком
	Movie movie;
};

/* read_at — `size` байтов файла с места `at`; не вышло — пусто. */
std::optional<std::string> read_at(std::ifstream &file, uint64_t at, uint64_t size)
{
	std::string bytes(static_cast<size_t>(size), '\0');

	file.clear();
	file.seekg(static_cast<std::streamoff>(at));
	file.read(bytes.data(), static_cast<std::streamsize>(bytes.size()));

	return file.good() ? std::optional<std::string>(std::move(bytes)) : std::nullopt;
}

/* Place — где в файле лежит содержимое бокса; `reason` не пуст — боксы лгут или не читаются. */
struct Place {
	std::string reason;
	uint64_t at = 0;
	uint64_t size = 0;
};

/* find_movie — содержимое `moov`: боксы файла идут друг за другом до него. */
Place find_movie(Raw &raw)
{
	uint64_t at = 0;

	for (size_t i = 0; i < BOXES_CAP && at < raw.size; i++) {
		uint64_t room = raw.size - at;
		std::optional<std::string> bytes = read_at(raw.file, at, std::min<uint64_t>(room, WIDE_BOX_HEAD));

		if (!bytes.has_value()) {
			return {"read"};
		}

		std::optional<BoxHead> head = read_head(*bytes, room);

		if (!head.has_value()) {
			return {"format"};
		}

		if (head->name == "moov") {
			return {"", at + head->head, head->size - head->head};
		}

		at += head->size;
	}

	return {"format"};
}

/* read_type — `ftyp`, первый бокс файла: без него это не mp4. */
std::string read_type(Raw &raw)
{
	std::optional<std::string> bytes = read_at(raw.file, 0, std::min<uint64_t>(raw.size, BOX_HEAD));

	if (!bytes.has_value()) {
		return "read";
	}

	std::optional<BoxHead> head = read_head(*bytes, std::min(raw.size, TYPE_CAP));

	if (!head.has_value() || head->name != "ftyp") {
		return "format";
	}

	std::optional<std::string> type = read_at(raw.file, 0, head->size);

	raw.type = type.value_or("");

	return type.has_value() ? "" : "read";
}

/* open_raw — файл → дорожки; данные кадров при этом не читаются. */
Raw open_raw(const fs::path &path)
{
	Raw raw;
	std::error_code failure;

	raw.size = fs::file_size(path, failure);

	if (!failure) {
		raw.file.open(path, std::ios::binary);
	}

	if (failure || !raw.file.is_open()) {
		raw.reason = "read";

		return raw;
	}

	raw.reason = read_type(raw);

	if (!raw.reason.empty()) {
		return raw;
	}

	Place place = find_movie(raw);

	if (!place.reason.empty() || place.size > MOVIE_CAP) {
		raw.reason = place.reason.empty() ? "format" : place.reason;

		return raw;
	}

	std::optional<std::string> bytes = read_at(raw.file, place.at, place.size);
	std::optional<Movie> movie = bytes.has_value() ? read_movie(*bytes, raw.size) : std::nullopt;

	if (!movie.has_value()) {
		raw.reason = bytes.has_value() ? "format" : "read";

		return raw;
	}

	raw.movie = std::move(*movie);

	return raw;
}

/* PartFile — `<target>.part`: исчезает сам, если клип не готов. */
class PartFile {
public:
	explicit PartFile(const fs::path &target) : target_(target), path_(target)
	{
		path_ += ".part";
		file_.open(path_, std::ios::binary | std::ios::trunc);
		mine_ = file_.is_open();
	}

	~PartFile()
	{
		std::error_code ignored;

		if (mine_) {
			file_.close();
			fs::remove(path_, ignored);
		}
	}

	PartFile(const PartFile &) = delete;
	PartFile &operator=(const PartFile &) = delete;

	bool write(const char *bytes, size_t size)
	{
		file_.write(bytes, static_cast<std::streamsize>(size));

		return file_.good();
	}

	/* finish — всё дописано на диск, и файл получает имя клипа; занятый файл пробует снова, пока не `stop`. */
	bool finish(const Patience &patience)
	{
		file_.close();

		if (!mine_ || file_.fail()) {
			return false;
		}

		take_name();

		for (int left = NAME_RETRIES; mine_ && left > 0 && !patience.stop; left--) {
			patience.pause();
			take_name();
		}

		return !mine_;
	}

private:
	void take_name()
	{
		std::error_code failure;

		fs::rename(path_, target_, failure);
		mine_ = static_cast<bool>(failure);
	}

	fs::path target_;
	fs::path path_;
	std::ofstream file_;
	bool mine_ = false; // файл создан нами и ещё не стал клипом
};

/* Copy — копия данных: откуда, куда и слово «хватит»; буфер один на весь клип. */
struct Copy {
	std::ifstream &from;
	PartFile &to;
	const Patience &patience;
	std::vector<char> buffer = std::vector<char>(COPY_BYTES);
};

/* copy_range — кусок исходника в клип; пусто — скопирован, иначе причина. */
std::string copy_range(Copy &copy, const Range &range)
{
	uint64_t left = range.size;

	copy.from.clear();
	copy.from.seekg(static_cast<std::streamoff>(range.offset));

	while (left > 0) {
		size_t portion = static_cast<size_t>(std::min<uint64_t>(left, copy.buffer.size()));

		if (copy.patience.stop) {
			return "stopped";
		}

		copy.from.read(copy.buffer.data(), static_cast<std::streamsize>(portion));

		if (!copy.from.good()) {
			return "read";
		}

		if (!copy.to.write(copy.buffer.data(), portion)) {
			return "write";
		}

		left -= portion;
	}

	return "";
}

/* write_clip — заголовки и данные плана в файл `copy.to`; пусто — готов. */
std::string write_clip(Copy &copy, const Plan &plan, const std::string &heads)
{
	if (!copy.to.write(heads.data(), heads.size())) {
		return "write";
	}

	for (const Range &range : plan.ranges) {
		std::string reason = copy_range(copy, range);

		if (!reason.empty()) {
			return reason;
		}
	}

	if (!copy.patience.stop && copy.to.finish(copy.patience)) {
		return "";
	}

	return copy.patience.stop ? "stopped" : "write";
}

} // namespace

Probe probe(const fs::path &file)
{
	Raw raw = open_raw(file);

	if (!raw.reason.empty()) {
		return {raw.reason};
	}

	return {"", rescale(raw.movie.video.end, raw.movie.video.scale, 1000)};
}

Cut cut(const fs::path &raw, const fs::path &target, const Window &window, const std::atomic<bool> &stop)
{
	auto pause = [] {
		std::this_thread::sleep_for(std::chrono::milliseconds(NAME_PAUSE_MS));
	};

	return cut_with(raw, target, window, {stop, pause});
}

Cut cut_with(const fs::path &raw, const fs::path &target, const Window &window, const Patience &patience)
{
	if (patience.stop) {
		return {"stopped"};
	}

	Raw source = open_raw(raw);

	if (!source.reason.empty()) {
		return {source.reason};
	}

	Plan plan = plan_of(source.movie, window);

	if (!plan.reason.empty()) {
		return {plan.reason};
	}

	PartFile part(target);
	Copy copy = {source.file, part, patience};
	std::string heads = heads_of(plan, source.type);
	std::string reason = write_clip(copy, plan, heads);

	if (!reason.empty()) {
		return {reason};
	}

	return {"", plan.ms, static_cast<long long>(heads.size() + plan.bytes)};
}

} // namespace overlay::clip
