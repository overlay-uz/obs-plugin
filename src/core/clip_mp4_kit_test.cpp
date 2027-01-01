/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "clip_mp4_kit.hpp"

#include <algorithm>
#include <fstream>
#include <sstream>

#include <sys/resource.h>
#include <unistd.h>

#include "testing.hpp"

namespace overlay::clip_kit {

namespace {

namespace fs = std::filesystem;

std::string number(uint64_t value, int width = 4)
{
	std::string bytes;

	for (int i = width - 1; i >= 0; i--) {
		bytes.push_back(static_cast<char>((value >> (8 * i)) & 0xFF));
	}

	return bytes;
}

std::string box(const std::string &type, const std::string &body)
{
	return number(body.size() + 8) + type + body;
}

/* table — бокс таблицы: версия, флаги, число строк, строки. */
std::string table(const std::string &type, uint32_t version, const std::vector<std::string> &rows)
{
	std::string body = number(uint64_t(version) << 24) + number(rows.size());

	for (const std::string &row : rows) {
		body += row;
	}

	return box(type, body);
}

/* add_run — строка «столько-то подряд»; у слитой таблицы равный сосед растит прежнюю строку. */
void add_run(std::vector<std::pair<uint64_t, uint64_t>> &runs, uint64_t value, bool merged)
{
	if (merged && !runs.empty() && runs.back().second == value) {
		runs.back().first++;
	} else {
		runs.push_back({1, value});
	}
}

std::vector<std::string> rows_of(const std::vector<std::pair<uint64_t, uint64_t>> &runs)
{
	std::vector<std::string> rows;

	for (const auto &[count, value] : runs) {
		rows.push_back(number(count) + number(value));
	}

	return rows;
}

/* sizes_box — stsz: у кадров одного размера ffmpeg пишет только его, без таблицы. */
std::string sizes_box(const Track &track)
{
	size_t size = track.frames.front().bytes.size();
	bool same = std::all_of(track.frames.begin(), track.frames.end(),
				[size](const Frame &frame) { return frame.bytes.size() == size; });
	std::string body = number(0) + number(same ? size : 0) + number(track.frames.size());

	for (const Frame &frame : track.frames) {
		body += same ? "" : number(frame.bytes.size());
	}

	return box("stsz", body);
}

/* Chunk — подряд идущие кадры одной дорожки. */
struct Chunk {
	size_t track = 0;
	size_t first = 0;
	size_t count = 0;
	double seconds = 0;
	uint64_t offset = 0;
};

/* chunks_of — куски всех дорожек вперемежку по времени, с местом от начала `mdat`. */
std::vector<Chunk> chunks_of(const std::vector<Track> &tracks)
{
	std::vector<Chunk> chunks;

	for (size_t i = 0; i < tracks.size(); i++) {
		const Track &track = tracks[i];

		size_t first = 0;

		for (size_t turn = 0; first < track.frames.size(); turn++) {
			Chunk chunk;

			chunk.track = i;
			chunk.first = first;
			chunk.count = std::min(track.chunks[turn % track.chunks.size()], track.frames.size() - first);
			chunk.seconds = double(track.frames[first].dts) / track.scale;
			chunks.push_back(chunk);
			first += chunk.count;
		}
	}

	std::stable_sort(chunks.begin(), chunks.end(),
			 [](const Chunk &one, const Chunk &two) { return one.seconds < two.seconds; });

	uint64_t at = 0;

	for (Chunk &chunk : chunks) {
		chunk.offset = at;

		for (size_t i = 0; i < chunk.count; i++) {
			at += tracks[chunk.track].frames[chunk.first + i].bytes.size();
		}
	}

	return chunks;
}

std::string sample_tables(const Track &track, const std::vector<Chunk> &chunks, uint64_t base)
{
	std::vector<std::pair<uint64_t, uint64_t>> times, shifts;
	std::vector<std::string> keys, runs, offsets;
	size_t before = 0;

	for (size_t i = 0; i < track.frames.size(); i++) {
		add_run(times, uint64_t(track.frames[i].duration), track.merged);
		add_run(shifts, uint64_t(track.frames[i].shift), track.merged);

		if (track.frames[i].key) {
			keys.push_back(number(i + 1));
		}
	}

	for (const Chunk &chunk : chunks) {
		offsets.push_back(number(base + chunk.offset, track.wide ? 8 : 4));

		if (!track.merged || chunk.count != before) {
			runs.push_back(number(offsets.size()) + number(chunk.count) + number(1));
		}

		before = chunk.count;
	}

	std::string tables = box("stsd", track.description) + table("stts", 0, rows_of(times));

	tables += track.keys ? table("stss", 0, keys) : "";
	tables += box("sdtp", number(0) + std::string(track.frames.size(), '\x20'));
	tables += track.shift_version >= 0 ? table("ctts", uint32_t(track.shift_version), rows_of(shifts)) : "";
	tables += table("stsc", 0, runs) + sizes_box(track) + table(track.wide ? "co64" : "stco", 0, offsets);
	tables += box("sgpd", number(0x0100'0000) + "roll" + number(2) + number(1) + number(0xFFFF, 2));
	tables += box("sbgp", number(0) + "roll" + number(1) + number(track.frames.size()) + number(1));

	return tables;
}

/* length_of — длина дорожки фильма в его шкале: сумма правок. */
uint64_t length_of(const Track &track)
{
	long long length = 0;

	for (const Edit &edit : track.edits) {
		length += edit.duration;
	}

	return uint64_t(length);
}

/* look_of — хвост tkhd, как у ffmpeg: группа и громкость у звука, размеры у картинки; матрица повёрнута на 180°. */
std::string look_of(bool sound)
{
	std::string matrix = number(0xFFFF'0000) + number(0) + number(0) + number(0) + number(0xFFFF'0000) + number(0) +
			     number(0) + number(0) + number(0x4000'0000);

	return number(0) + number(0) + number(0, 2) + number(sound ? 1 : 0, 2) + number(sound ? 0x100 : 0, 2) +
	       number(0, 2) + matrix + number(sound ? 0 : 1920u << 16) + number(sound ? 0 : 1080u << 16);
}

std::string track_box(const Track &track, const std::vector<Chunk> &chunks, uint64_t base)
{
	const Frame &last = track.frames.back();
	uint64_t length = uint64_t(last.dts + last.duration);
	std::vector<std::string> edits;

	for (const Edit &edit : track.edits) {
		edits.push_back(number(uint64_t(edit.duration)) + number(uint64_t(edit.media)) + number(0x1'0000));
	}

	std::string head = number(3) + number(0) + number(0) + number(track.id) + number(0) + number(length_of(track)) +
			   track.look;
	std::string media =
		number(0) + number(0) + number(0) + number(track.scale) + number(length) + number(0x55C4'0000);
	std::string handler = number(0) + number(0) + track.kind + std::string(13, '\0');
	std::string files = box("dinf", table("dref", 0, {box("url ", number(1))}));
	std::string kind = track.kind == "vide" ? box("vmhd", number(1) + std::string(8, '\0'))
						: box("smhd", std::string(8, '\0'));
	std::string info = kind + files + box("stbl", sample_tables(track, chunks, base));

	return box("trak", box("tkhd", head) + (edits.empty() ? "" : box("edts", table("elst", 0, edits))) +
				   box("mdia", box("mdhd", media) + box("hdlr", handler) + box("minf", info)));
}

std::string name_of(char kind, int index)
{
	std::string digits = std::to_string(index);

	return kind + std::string(4 - digits.size(), '0') + digits + std::string(size_t(index % 7), '.');
}

} // namespace

Track video_track(const VideoShape &shape)
{
	Track track;

	track.kind = "vide";
	track.scale = shape.scale;
	track.look = look_of(false);
	track.keys = shape.gop > 1;
	track.shift_version = shape.between == 0 ? -1 : (shape.negative ? 1 : 0);
	track.description = number(0) + number(1) + box("avc1", std::string(78, '\1') + box("avcC", "video config"));

	std::vector<int> order; // номера кадров по показу в порядке декодирования
	int before = -1;

	while (before + 1 < shape.frames) {
		int anchor = before < 0 ? 0 : before + 1 + shape.between;

		if (!shape.open) {
			anchor = std::min(anchor, ((before + 1) / shape.gop + 1) * shape.gop - 1);
			anchor = (before + 1) % shape.gop == 0 ? before + 1 : anchor;
		}

		anchor = std::min(anchor, shape.frames - 1);
		order.push_back(anchor);

		for (int i = before + 1; i < anchor; i++) {
			order.push_back(i);
		}

		before = anchor;
	}

	long long delay = shape.between > 0 && !shape.negative ? shape.step : 0;

	for (size_t i = 0; i < order.size(); i++) {
		Frame frame;

		frame.bytes = name_of('v', order[i]);
		frame.dts = (long long)i * shape.step;
		frame.shift = order[i] * shape.step + delay - frame.dts;
		frame.duration = shape.step;
		frame.key = order[i] % shape.gop == 0;
		track.frames.push_back(frame);
	}

	long long ticks = shape.frames * shape.step * MOVIE_SCALE;

	track.edits.push_back({(ticks + shape.scale - 1) / shape.scale, delay});

	return track;
}

Track sound_track(int frames, uint32_t rate)
{
	Track track;

	track.kind = "soun";
	track.scale = rate;
	track.look = look_of(true);
	track.description = number(0) + number(1) + box("mp4a", std::string(28, '\2') + box("esds", "sound config"));

	for (int i = 0; i < frames; i++) {
		Frame frame;

		frame.bytes = name_of('a', i);
		frame.dts = i * 1024LL;
		frame.duration = 1024;
		track.frames.push_back(frame);
	}

	track.edits.push_back({(frames * 1024LL * MOVIE_SCALE + rate - 1) / rate, 0});

	return track;
}

std::string raw_bytes(const std::vector<Track> &tracks)
{
	std::vector<Chunk> chunks = chunks_of(tracks);
	std::string file = box("ftyp", "isom" + number(0x200) + "isomiso2avc1mp41") + box("free", "");
	std::string media;
	uint64_t length = 0;

	for (const Track &track : tracks) {
		length = std::max(length, length_of(track));
	}

	std::string movie = box("mvhd", number(0) + number(0) + number(0) + number(MOVIE_SCALE) + number(length) +
						std::string(76, '\0') + number(tracks.size() + 1));
	uint64_t base = file.size() + 8;

	for (const Chunk &chunk : chunks) {
		for (size_t i = 0; i < chunk.count; i++) {
			media += tracks[chunk.track].frames[chunk.first + i].bytes;
		}
	}

	for (size_t i = 0; i < tracks.size(); i++) {
		Track track = tracks[i];
		std::vector<Chunk> own;

		track.id = uint32_t(i + 1);

		std::copy_if(chunks.begin(), chunks.end(), std::back_inserter(own),
			     [i](const Chunk &chunk) { return chunk.track == i; });
		movie += track_box(track, own, base);
	}

	return file + box("mdat", media) + box("moov", movie + box("udta", "title"));
}

long peak_kb()
{
	rusage usage = {};

	getrusage(RUSAGE_SELF, &usage);

	return usage.ru_maxrss;
}

Folder::Folder()
{
	std::string pattern = (fs::temp_directory_path() / "overlay-clip-XXXXXX").string();
	const char *made = mkdtemp(pattern.data());

	CHECK(made != nullptr);
	path = pattern;
}

Folder::~Folder()
{
	std::error_code ignored;

	fs::remove_all(path, ignored);
}

fs::path Folder::write(const std::string &name, const std::string &bytes) const
{
	std::ofstream file(path / name, std::ios::binary);

	file << bytes;

	return path / name;
}

std::string Folder::read(const std::string &name) const
{
	std::ifstream file(path / name, std::ios::binary);
	std::stringstream text;

	text << file.rdbuf();

	return text.str();
}

std::vector<std::string> Folder::names() const
{
	std::vector<std::string> all;

	for (const fs::directory_entry &entry : fs::directory_iterator(path)) {
		all.push_back(entry.path().filename().string());
	}

	std::sort(all.begin(), all.end());

	return all;
}

} // namespace overlay::clip_kit

using namespace overlay::clip_kit;

OVERLAY_TEST(TheClipKitReadsBackWhatItWrote)
{
	VideoShape shape;

	shape.frames = 40;

	Track video = video_track(shape);
	Track sound = sound_track(50);

	sound.chunks = {1, 2, 1, 3};

	std::vector<ReadTrack> tracks = read_tracks(raw_bytes({video, sound}));

	CHECK(tracks.size() == 2);

	if (tracks.size() != 2) {
		return;
	}

	CHECK(tracks[0].shown.size() == 40);
	CHECK(tracks[0].shown.front().bytes == "v0000");
	CHECK(tracks[0].shown.back().bytes == "v0039....");
	CHECK(tracks[0].frames[1].bytes == "v0003...");
	CHECK(tracks[0].description == video.description);
	CHECK(tracks[1].shown.size() == 50);
	CHECK(tracks[1].shown.back().bytes == "a0049");
}

OVERLAY_TEST(TheClipKitPutsBFramesOfAnOpenGopAfterTheirKeyframe)
{
	VideoShape shape;

	shape.open = true;

	Track video = video_track(shape);

	CHECK(video.frames[28].bytes == "v0030..");
	CHECK(video.frames[28].key);
	CHECK(video.frames[29].bytes == "v0028");
	CHECK(video.frames[29].dts + video.frames[29].shift < video.frames[28].dts + video.frames[28].shift);
}
