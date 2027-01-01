/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

namespace overlay::safe {

/*
 * Показ дока безопасного запуска: что сделать с доком, который OBS вернул скрытым, и что из этого вернуть перед
 * тем, как OBS запишет раскладку.
 *
 * Заметки:
 * - Новый док OBS заводит плавающим и скрытым, и раскладка его ещё не знает. Скрытый док, который стоит в области
 *   окна, стример закрыл сам: он показывается на своём месте, иначе это место было бы потеряно.
 * - Док, который стример передвинул сам, уже не наш: его место OBS запоминает.
 */

const int RIGHT_AREA = 2;           // `Qt::RightDockWidgetArea`; сверяет `src/obs/safe_start.cpp`
const long long SETTLE_MS = 60'000; // столько после загрузки OBS ещё возвращает раскладку профиля

/* DockPlace — где док сейчас: скрыт ли, плавает ли и область окна (`Qt::DockWidgetArea`). */
struct DockPlace {
	bool hidden = true;
	bool floating = true;
	int area = 0;
};

/* DockShow — как показать док: только поднять, показать на своём месте или поставить справа. */
enum class DockShow { Raise, InPlace, OnTheRight };

/* ShownDock — что безопасный запуск сделал, где док стоял до того и убран ли он сейчас на время записи раскладки. */
struct ShownDock {
	DockShow how = DockShow::Raise;
	DockPlace found;
	bool away = false;
};

/* plan_show — как показать док, который OBS вернул на место `found`. */
DockShow plan_show(const DockPlace &found);

/* is_ours — стоит ли док там, куда его поставил безопасный запуск: тогда перед записью его убирают; убранный — нет. */
bool is_ours(const ShownDock &shown, const DockPlace &now);

/*
 * shows_again — показать ли скрытый док снова: первую минуту его прячет раскладка профиля, дальше — стример.
 *
 * Заметки:
 * - Раскладку подключённого аккаунта OBS возвращает уже после `FINISHED_LOADING`, а у Twitch — дважды: второй раз,
 *   когда нашлась его cookie.
 * - Чья это рука, по событию не узнать: меню «Доки» прячет док без `QEvent::Close`, а `restoreState` в Qt 6.11.1 шлёт
 *   его сам.
 * - Док, убранный на время записи, спрятали мы сами, и вернёт его свой вызов: показанный раньше него, он перестал бы
 *   числиться нашим и остался бы в раскладке открытым.
 */
bool shows_again(const ShownDock &shown, const DockPlace &now, long long since_loaded_ms);

} // namespace overlay::safe
