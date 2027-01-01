/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <functional>
#include <set>
#include <string>
#include <vector>

#include "config.hpp"
#include "file_door.hpp"

namespace overlay {

/*
 * Файл `config.json` на диске: чтение, запись и запуск, в котором файл есть, но не прочитался.
 *
 * Заметки:
 * - В нём привязка и ключи площадок, поэтому запуск, которому он не прочитался, идёт с умолчаниями, а на диск не
 *   пишет ничего.
 * - Перед записью непрочитанный файл читается ещё раз: прочитался — из него берётся всё, кроме изменённого в этом
 *   запуске (`with_run`), и дальше запись идёт как обычно.
 */

/* RunConfig — запуск, которому файл не прочитался: его настройки и поля файла, что в нём менялись. */
struct RunConfig {
	Config config;
	std::set<std::string> changed;
};

/* changed_fields — поля файла, которые разнят настройки. */
std::set<std::string> changed_fields(const Config &before, const Config &after);

/*
 * with_run — настройки прочитанного файла и поверх них то, что изменилось в запуске без него.
 *
 * Заметки:
 * - Привязка — одно целое: сменился токен — с ним из запуска идут флаги комнаты и привязанные площадки. Закрытые
 *   флаги — умолчание, среди изменённого их не видно, и прежние открыли бы отвязанному плагину клипы и мультистрим.
 * - Цели складываются: прежних стример не видел и убрать не мог, поэтому сверх восьми не помещается введённая в этом
 *   запуске (`ConfigFile::left_out`). Она держит свой id, по нему может идти выход, а цель файла с тем же id берёт
 *   свободный.
 * - Что стояло в OBS до нас (`lookOwn`), знает файл: запуск без него запомнил бы вместо этого уже наше.
 */
Config with_run(const Config &file, const RunConfig &run);

/* ConfigFile — настройки в памяти и их файл; один поток за раз, замок держит зовущий. */
class ConfigFile {
public:
	/* load — прочитать файл, с короткими повторами; его нет — написать с умолчаниями. */
	FileState load(FileDoor given);

	/* read_again — ещё одна попытка у непрочитанного файла, без ожидания; правда — прочитался сейчас. */
	bool read_again();

	/* change — правка настроек и запись; файл не читается и сейчас — правка ждёт в памяти. */
	SaveWord change(const std::function<void(Config &config)> &edit);

	/* config — настройки сейчас. */
	const Config &config() const { return run.config; }

	/* problem — что не так в прочитанном файле; пусто — всё так. */
	const std::string &problem() const { return wrong; }

	/* left_out — цели запуска, которым не хватило места в прочитанном файле: `t1 (youtube)`, без адреса и ключа. */
	const std::vector<std::string> &left_out() const { return unplaced; }

	/* is_unread — файл есть, но ещё не прочитан: на диск ничего не идёт. */
	bool is_unread() const { return unread; }

private:
	Config take(const FileText &file);

	FileDoor door;
	RunConfig run;
	std::string text; // последний известный текст файла: из него в запись идут чужие поля
	std::string wrong;
	std::vector<std::string> unplaced;
	bool unread = false;
};

} // namespace overlay
