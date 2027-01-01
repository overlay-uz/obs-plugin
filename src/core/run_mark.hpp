/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <optional>
#include <string>

namespace overlay::run {

/* Stage — этап сеанса OBS с плагином; пишется в метку только при смене. */
enum class Stage { Load, PostLoad, Ready, Exiting, Clean };

const int SAFE_START_AFTER = 2;   // столько обрывов загрузки подряд с теми же версиями — безопасный запуск
const int FAILED_STARTS_CAP = 99; // счётчик дальше не растёт: в файле не бывает огромного числа

/* Facts — версии плагина и OBS и система: по ним видно, что это тот же плагин. */
struct Facts {
	std::string plugin;
	std::string obs;
	std::string os;
};

/* Mark — метка этапа (`run.json`): факты, этап, обрывы загрузки подряд и безопасен ли этот запуск. */
struct Mark {
	Facts facts;
	Stage stage = Stage::Clean;
	int failed_starts = 0;
	bool safe = false;
};

/*
 * Метка этапа и безопасный запуск: OBS, который дважды подряд упал при загрузке с этой версией плагина,
 * в третий раз открывается с одним доком привязки.
 *
 * Заметки:
 * - Обрыв загрузки — это прошлый этап `load` или `post_load` у тех же версий плагина и OBS. Обрыв в эфире
 *   или на выходе загрузкой не считается.
 * - Счётчик сбрасывают обычный запуск, дошедший до `ready`, новая версия плагина или OBS и «Попробовать снова».
 *   Безопасный запуск, дошедший до `ready`, счётчик не трогает: иначе каждый второй запуск падал бы снова.
 * - Метки нет или она испорчена — запуск обычный: метка не может ни уронить OBS, ни запереть плагин.
 */

/* parse_mark — текст файла → метка; пусто, не JSON или поле не того вида — нет метки. */
std::optional<Mark> parse_mark(const std::string &text);

/* mark_text — метка → текст файла. */
std::string mark_text(const Mark &mark);

/* begin — метка нового запуска на `obs_module_load`: этап `load`, счётчик и решение о безопасном запуске. */
Mark begin(const std::optional<Mark> &previous, const Facts &facts);

/* reach — метка на новом этапе; обычный запуск на `ready` сбрасывает счётчик. */
Mark reach(const Mark &mark, Stage stage);

/* try_again — «Попробовать снова»: счётчик в ноль, следующий запуск обычный. */
Mark try_again(const Mark &mark);

/* stage_name — имя этапа в файле: `load`, `post_load`, `ready`, `exiting`, `clean`. */
const char *stage_name(Stage stage);

} // namespace overlay::run
