/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <atomic>
#include <filesystem>
#include <functional>
#include <string>

namespace overlay::clip {

/*
 * Резак клипов: файл, который записал OBS (`obs-ffmpeg-mux`, mp4), → файл короче, без декодирования и кодирования.
 *
 * Заметки:
 * - Клип начинается с ключевого кадра на `from_ms` или раньше, конец точный по времени показа.
 * - Исходник не считается целым: любая ложь в таблицах — причина `format`, а не падение и не память без предела.
 * - Готовый файл на миг держит чужая программа (антивирус, индексатор): имя клипа он получает не с одной попытки.
 */

/* Window — что вырезать: от начала сырого файла, мс. */
struct Window {
	long long from_ms = 0;
	long long ms = 0;
};

/* Probe — длина видеодорожки файла, мс; `reason` не пуст — файл не читается. */
struct Probe {
	std::string reason; // read, format
	long long ms = 0;
};

/* Cut — итог: `reason` пуст — файл готов. */
struct Cut {
	std::string reason; // read, format, write, empty, stopped
	long long ms = 0;
	long long bytes = 0;
};

Probe probe(const std::filesystem::path &file);

/* cut — окно файла `raw` новым файлом `target`; `stop` стал true — `stopped`, и половины файла нет. */
Cut cut(const std::filesystem::path &raw, const std::filesystem::path &target, const Window &window,
	const std::atomic<bool> &stop);

const int NAME_RETRIES = 8;          // столько раз ещё занятому файлу дают имя клипа
const long long NAME_PAUSE_MS = 200; // с такой паузой: вместе 1,6 с

/* Patience — чем резак останавливают и как он ждёт занятый файл. */
struct Patience {
	const std::atomic<bool> &stop;
	std::function<void()> pause;
};

/* cut_with — `cut` со своей паузой. */
Cut cut_with(const std::filesystem::path &raw, const std::filesystem::path &target, const Window &window,
	     const Patience &patience);

} // namespace overlay::clip
