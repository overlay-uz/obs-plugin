/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <atomic>
#include <filesystem>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "clip_index.hpp"
#include "clip_mp4.hpp"
#include "clip_shelf.hpp"

namespace overlay::clip {

/*
 * Файлы клипов на диске: папка сырых с индексом и папка готовых. Всё зовёт поток файлов, кроме `free_bytes`
 * и `clips_folder`: их зовёт поток запросов.
 *
 * Заметки:
 * - Удаляются только файлы нашего вида (`raw-<id>.mp4`) в нашей папке сырых; готовый клип — никогда.
 * - Половину клипа (`….mp4.part`) резак убирает сам, а что осталось (OBS убит, файл держит чужая программа) —
 *   следующая резка или запуск: точные пути лежат в записке `CUTTING_FILE`, чужих `.part` никто не ищет.
 * - Пустой индекс — это нет файла и нет папки. Что есть, но не прочиталось, не судят: по индексу и записке ничего не
 *   удаляют и поверх них не пишут, а недописанный сырой ждёт следующего запуска. Запись, что не вышла, прежнего не
 *   портит и называет причину (`write_file`, а ещё `remove` — пустой не убрался, `read` — прежний не прочитался).
 */

const char *const CUTTING_FILE = "cutting.txt"; // половины, которых ещё не убрали, по пути в строке
const char *const UNREAD_REASON = "read";       // файл есть, но не прочитался: что в нём, неизвестно
const int HELD_TRIES = 200;                     // взглядов на сырой после записи и перед резкой: десять секунд по 50 мс

using ProbeFile = std::function<Probe(const std::filesystem::path &file)>;
using IsThere = std::function<bool(const std::filesystem::path &file)>;
using CutFile = std::function<Cut(const std::filesystem::path &raw, const std::filesystem::path &target,
				  const Window &window, const std::atomic<bool> &stop)>;

/* path_of — текст UTF-8 → путь; text_of — обратно. */
std::filesystem::path path_of(const std::string &text);
std::string text_of(const std::filesystem::path &path);

/* ShelfAsk — что прочесть и чем: папка сырых, который час, длина файла и пауза между чтениями. */
struct ShelfAsk {
	std::filesystem::path folder;
	long long wall_ms = 0;
	ProbeFile probe_file;
	std::function<void()> pause;
};

/*
 * read_shelf — папка сырых после запуска: индекс без просроченного и пропавшего, чужие индексу сырые удалены.
 *
 * Заметки:
 * - Пусто — индекс есть, но не прочитался и с короткими повторами: что лежит на полке, неизвестно, и на диске всё
 *   осталось как было. Повторы кончает и поднятый `stop`.
 * - Папки стримера здесь не трогают: клипы такие, какими их помнит индекс. Пропавшая сетевая папка отвечает секунды на
 *   файл, а сервер ждёт полку: взгляд на файлы (`look_at_clips`) и половины (`clear_halves`) — после первого события.
 * - Сломанный индекс (не JSON) — прочитанный: повтор его не вылечит, а без сроков и пределов сырые лежали бы вечно.
 *   Он пуст, сырые удалены, и следующая запись его заменит.
 */
std::optional<Index> read_shelf(const ShelfAsk &ask, const std::atomic<bool> &stop);

/*
 * ShelfReads — когда читать полку: одно чтение за раз, а непрочитанную — снова, пока не прочитается.
 *
 * Заметки:
 * - Таймер ставит слой OBS, и он один: чтение перед хвостом, что тоже не вышло, второго не заводит.
 */
class ShelfReads {
public:
	/* begin — начать ли чтение: полка не прочитана, и её уже не читают. */
	bool begin();

	/* end — чтение кончилось; истина — полка не прочитана, и на новое чтение пора ставить таймер. */
	bool end(bool was_read);

	/* due — таймер сработал. */
	void due();

	/* unread — индекс есть, но ни одно чтение ещё не вышло. */
	bool unread() const;

private:
	enum class Phase { Closed, Unread, Read };

	Phase phase = Phase::Closed;
	bool reading = false;
	bool timed = false; // новое чтение уже стоит на таймере
};

/*
 * UnsavedLines — слова журнала OBS о записях, что не вышли: о каждой причине у каждого файла раз за запуск OBS.
 *
 * Заметки:
 * - Индекс пишется после каждой перемены полки: на полном диске строка на каждую неудачу залила бы журнал.
 * - Зовёт их только поток файлов, поэтому замка нет.
 */
class UnsavedLines {
public:
	/* index, halves — что сказать о записи индекса и записки; причины нет или о ней уже сказано — пусто. */
	std::string index(const std::string &fault);
	std::string halves(const std::string &fault);

private:
	std::string line(const std::string &what, const std::string &fault);

	std::set<std::string> told;
};

/*
 * clear_halves — убрать половины клипов из записки; чужая программа не отдала или диск вынут — строка остаётся в ней.
 * Ответ — как у `write_index`: о записи записки.
 */
std::string clear_halves(const std::filesystem::path &folder);

/* write_index — индекс на место; пусто — вышло, иначе причина. */
std::string write_index(const std::filesystem::path &folder, const Index &index);

/* remove_raws — удалить сырые по id; remove_all_raws — все нашего вида. */
void remove_raws(const std::filesystem::path &folder, const std::vector<std::string> &ids);
void remove_all_raws(const std::filesystem::path &folder);

/* RawAsk — на какой сырой смотреть, чем его читать и пауза между взглядами, пока его держит другая программа. */
struct RawAsk {
	std::filesystem::path file;
	ProbeFile probe_file = probe;
	std::function<void()> pause = [] {
	};
};

/*
 * look_at_raw — что OBS записал: длина и размер или причина; взглядов не больше `tries`, и поднятый `stop` их кончает.
 *
 * Заметки:
 * - `UNREAD_REASON` — не «негодный»: файл держит другая программа, и судить о нём рано. Негодный — `format`, файла
 *   нет — `missing`.
 */
FileFacts look_at_raw(const RawAsk &ask, int tries, const std::atomic<bool> &stop);

/*
 * look_at_saved — что вышло из записи, которую OBS только что дописал; пусто — OBS выходит, а файл ещё держат: сырой
 * остаётся недописанным, и судит его следующий запуск.
 *
 * Заметки:
 * - Новый файл в сотни мегабайт антивирус проверяет секунды: его ждут `HELD_TRIES` взглядов, и сервер слышит `writing`.
 */
std::optional<FileFacts> look_at_saved(const RawAsk &ask, const std::atomic<bool> &stop);

/* MakeAsk — что вырезать, куда и под каким именем; `unsaved` слышит, чем кончилась запись записки о половинах. */
struct MakeAsk {
	RawAsk raw;
	std::filesystem::path folder;
	std::string stem;
	Window window;
	std::function<void(const std::string &fault)> unsaved = [](const std::string &) {
	};
};

/*
 * make_clip — готовый файл в папке стримера; причина `space` — на её диске кончилось место. Сырой, который держит
 * другая программа, резка ждёт, как и только что записанный.
 */
FileFacts make_clip(const MakeAsk &ask, const CutFile &cut_file, const std::atomic<bool> &stop);

/* is_file — обычный файл на месте; уснувший или пропавший сетевой диск отвечает секунды. */
bool is_file(const std::filesystem::path &path);

/*
 * look_at_clips — чьи файлы на месте; `stop` обрывает взгляд между файлами: выход OBS ждёт не больше одного ответа.
 *
 * Заметки:
 * - Названы только те, до кого взгляд дошёл: неувиденный клип не становится `gone`.
 */
Shelf::ClipLook look_at_clips(const std::vector<ClipRow> &clips, const IsThere &is_there,
			      const std::atomic<bool> &stop);

/* free_bytes — сколько свободно на диске папки (её самой может ещё не быть); не узнать — 0. */
long long free_bytes(const std::filesystem::path &folder);

/* clips_folder — папка готовых: `overlay.uz` в папке записей OBS, а нет её (пусто, адрес, пропала) — в «Видео». */
std::filesystem::path clips_folder(const std::string &record_path, const std::string &videos);

} // namespace overlay::clip
