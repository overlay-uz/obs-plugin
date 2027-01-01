/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace overlay::clip_kit {

/*
 * Набор тестов резака: писатель маленьких mp4 побайтно и свой читатель, оба без кода резака.
 *
 * Заметки:
 * - Байты кадра — его имя («v0012»…): по ним видно, какой кадр исходника показан и на каком месте.
 * - Писатель и проверки самого набора лежат в `clip_mp4_kit_test.cpp`, читатель — в `clip_mp4_kit_read_test.cpp`.
 */

const uint32_t MOVIE_SCALE = 1000; // шкала фильма у mov-мультиплексора ffmpeg

/* Frame — кадр дорожки: время в её шкале, `shift` — показ минус декодирование. */
struct Frame {
	std::string bytes;
	long long dts = 0;
	long long shift = 0;
	long long duration = 0;
	bool key = true;
};

/* Edit — строка списка правок: длина в шкале фильма; `media` -1 — пустая. */
struct Edit {
	long long duration = 0;
	long long media = 0;
};

/* Track — дорожка исходника. */
struct Track {
	std::string kind; // vide, soun
	uint32_t id = 0;  // место в файле: его ставит `raw_bytes`
	uint32_t scale = 0;
	std::vector<Frame> frames;
	std::vector<Edit> edits;
	std::string description;          // содержимое stsd
	std::string look;                 // хвост tkhd: слой, громкость, матрица, ширина и высота
	std::vector<size_t> chunks = {1}; // кадров в куске, по кругу
	int shift_version = -1;           // версия ctts; -1 — таблицы нет
	bool keys = false;                // есть ли stss
	bool wide = false;                // co64 вместо stco
	bool merged = true;               // равные соседние строки таблиц слиты, как пишет ffmpeg
};

/* VideoShape — какой ряд кадров построить. */
struct VideoShape {
	int frames = 120;
	int gop = 30;
	int between = 2;         // B-кадров подряд
	uint32_t scale = 15'360; // шкала дорожки
	long long step = 512;    // тактов на кадр
	bool open = false;       // B-кадры перед ключевым ссылаются через него
	bool negative = false;   // ctts версии 1, сдвиги бывают меньше нуля
};

Track video_track(const VideoShape &shape);

/* sound_track — `frames` кадров AAC по 1024 отсчёта; размеры кадров разные, как у живого звука. */
Track sound_track(int frames, uint32_t rate = 48'000);

std::string raw_bytes(const std::vector<Track> &tracks);

/* Box — где в файле лежит бокс: `path` — «moov/trak/mdia», `at` и `size` — вместе с заголовком. */
struct Box {
	std::string path;
	size_t at = 0;
	size_t size = 0;
};

std::vector<Box> boxes_of(const std::string &bytes);

/* box_at — бокс с этим путём, `nth` по счёту в файле; нет такого — размер 0. */
Box box_at(const std::string &bytes, const std::string &path, size_t nth = 0);

uint64_t number_at(const std::string &bytes, size_t at, size_t width);
void put_number(std::string &bytes, size_t at, uint32_t value);

/* replaced — файл, где у бокса `path` новое содержимое; размеры его родителей исправлены. */
std::string replaced(const std::string &bytes, const std::string &path, const std::string &body);

/* Shown — показанный кадр: имя и время от начала фильма, мкс. */
struct Shown {
	std::string bytes;
	long long at_us = 0;
	long long end_us = 0;
};

/* ReadTrack — дорожка, прочитанная обратно; `shown` — по времени показа. */
struct ReadTrack {
	std::string kind;
	std::string description;
	std::string look;
	uint32_t id = 0;
	uint32_t flags = 0;
	long long head_us = 0;     // длина из tkhd
	long long media_ticks = 0; // длина из mdhd
	std::vector<Frame> frames;
	std::vector<uint64_t> offsets;
	std::vector<Edit> edits;
	std::vector<Shown> shown;
	long long length_us = 0;
};

std::vector<ReadTrack> read_tracks(const std::string &bytes);

/* track_of — дорожка вида `kind`; нет — пустая. */
ReadTrack track_of(const std::string &bytes, const std::string &kind);

std::vector<std::string> names_of(const std::vector<Shown> &shown);

const long MEMORY_LIMIT_KB = 64 * 1024; // на столько резак вправе поднять пик памяти, каким бы ни был файл

/* peak_kb — пик памяти прогона, КиБ: он только растёт. */
long peak_kb();

/* Folder — временная папка теста, исчезает вместе с ним. */
struct Folder {
	std::filesystem::path path;

	Folder();
	~Folder();
	Folder(const Folder &) = delete;
	Folder &operator=(const Folder &) = delete;

	std::filesystem::path write(const std::string &name, const std::string &bytes) const;
	std::string read(const std::string &name) const;

	/* names — что лежит в папке, по алфавиту. */
	std::vector<std::string> names() const;
};

} // namespace overlay::clip_kit
