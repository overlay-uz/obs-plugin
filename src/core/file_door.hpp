/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <atomic>
#include <functional>
#include <string>

namespace overlay {

/*
 * Свой файл плагина глазами ядра: чтение целиком, короткие повторы и запись.
 *
 * Заметки:
 * - «Не прочитался» (файл держит антивирус или резервная копия, отказал диск) — не «файла нет»: что в нём лежит,
 *   неизвестно, и запись поверх стёрла бы это навсегда. Поэтому непрочитанный файл не пишут и по нему не судят.
 * - Прочитанный, но сломанный файл — прочитанный: повтор даст тот же текст.
 */

const int READ_TRIES = 5; // чтений подряд, между ними четыре паузы

/* FileState — что вышло из чтения: файла нет, он есть, но не прочитался, или прочитан целиком. */
enum class FileState { Absent, Unread, Read };

/* FileText — состояние файла и его текст; текст есть только у прочитанного. */
struct FileText {
	FileState state = FileState::Absent;
	std::string text;
};

/* read_file — файл по пути UTF-8; прочитанный не до конца — непрочитанный. */
FileText read_file(const std::string &path);

/*
 * write_file — файл целиком: новый рядом, под именем `….new`, и на место прежнего; пусто — вышло, иначе причина.
 *
 * Заметки:
 * - `write` — новый не записался (кончилось место, нет прав), `replace` — не встал на место: прежний держит другая
 *   программа. Прежний при этом цел, а рядом ничего не остаётся.
 */
std::string write_file(const std::string &path, const std::string &text);

/* rest_between_reads — 50 мс между чтениями файла, который держит другая программа. */
void rest_between_reads();

/* rests_until — та же пауза для `read_patiently`, пока не поднят `stop`: выход OBS ждёт не больше одной. */
std::function<bool()> rests_until(const std::atomic<bool> &stop, std::function<void()> rest);

/* read_patiently — чтение с короткими повторами; `wait` — пауза между ними, ложь из неё — ждать больше некогда. */
FileText read_patiently(const std::function<FileText()> &read, const std::function<bool()> &wait);

/*
 * StartPauses — паузы чтений у файлов, что читает при загрузке модуля поток окна OBS: на всех их столько, сколько у одного.
 *
 * Заметки:
 * - Так окно OBS ждёт не дольше четырёх пауз, сколько бы файлов ни держали. Пока плагин ждал первый, шло время и у
 *   второго: ему хватает одного чтения.
 */
class StartPauses {
public:
	explicit StartPauses(std::function<void()> rest);

	/* wait — пауза перед ещё одним чтением; ложь — паузы кончились. */
	bool wait();

private:
	const std::function<void()> rest;
	int left = READ_TRIES - 1;
};

/* FileDoor — файл, который плагин и читает, и пишет: чтение, запись целиком через временный файл и ожидание. */
struct FileDoor {
	std::function<FileText()> read;
	std::function<bool(const std::string &text)> write;
	std::function<bool()> wait; // пауза перед ещё одним чтением; ложь — ждать больше некогда
};

/* SaveWord — новое записано, не записалось или ждёт в памяти, пока файл не прочитается. */
enum class SaveWord { Saved, Failed, Waits };

} // namespace overlay
