/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <optional>
#include <string>

#include "backoff.hpp"
#include "overlay.hpp"

namespace overlay {

/*
 * Уровень микрофона для страницы в OBS.
 *
 * Заметки:
 * - Источник — измеритель libobs (`obs_volmeter`) на входе микрофона, а не событие
 *   `InputVolumeMeters`: obs-websocket шлёт это событие, только пока на него подписан клиент
 *   его сервера WebSocket. Подписки у API для плагинов нет, а при выключенном сервере событий
 *   нет вовсе.
 * - Измеритель зовёт плагин на каждом звуковом такте (около 47 раз в секунду при 48 кГц).
 *   Такт уровня — 25 раз в секунду: каждые 40 мс — пик за прошедший отрезок; какой такт уходит странице,
 *   решает `PagePace`.
 * - Уровень на странице — от 0 до 1: −60 дБ и тише — 0, 0 дБ — 1, между ними линейно в дБ,
 *   как шкала микшера OBS.
 */

const std::chrono::milliseconds LEVEL_PERIOD = std::chrono::milliseconds(40);
const float SILENCE_DB = -60.0f;
const float NOTHING_DB = -1000.0f; // отрезок без единого такта
const float QUIETEST_DB = -100.0f; // JSON не знает −∞

/* level_of — пик в дБ → уровень от 0 до 1. */
float level_of(float peak_db);

const int BAR_TOP = 1000; // шкала полосы `meter` родного дока

/* bar_of — уровень 0..1 → деление полосы 0..`BAR_TOP`; не число и вне шкалы — к краю. */
int bar_of(float level);

/*
 * PeakHold — пик за отрезок между отправками.
 *
 * Заметки:
 * - `hear` зовёт звуковой поток OBS, `take` — поток отправки; без замков, на атомарном
 *   значении.
 * - Пустой отрезок (`hear` не звали) отдаёт тишину: страница видит, что звука нет.
 */
class PeakHold {
public:
	/* hear — пик звукового такта в дБ. */
	void hear(float peak_db);

	/* take — пик с прошлого `take`, и отрезок начинается заново. */
	float take();

private:
	std::atomic<float> peak{NOTHING_DB};
};

const float PAGE_QUIET_DB = -20.0f; // тише — на странице ноль: её шкала начинается с −14 дБ
const std::chrono::milliseconds PAGE_TAIL = std::chrono::milliseconds(10000); // страница гасит громкость 8,7 с
const std::chrono::milliseconds PAGE_PULSE = std::chrono::milliseconds(1000); // её предел тишины плагина — 2 с

/*
 * PagePace — какой такт уровня уходит страницам: громкий и 10 с после него — каждый, тишина — раз в секунду.
 *
 * Заметки:
 * - Страница гасит громкость, только когда приходит событие, поэтому полный темп держится, пока крик не погас.
 * - Числа сверены с воротами страницы: рядом с ними стоит тест, который читает и этот файл.
 */
class PagePace {
public:
	/* due — уходит ли страницам такт с пиком `peak_db`; ушедший начинает новую секунду тишины. */
	bool due(float peak_db, Clock::time_point now);

	/* restart — новый вход: его первый такт уходит сразу; крик прежнего входа гаснет дальше в полном темпе. */
	void restart();

private:
	std::optional<Clock::time_point> loud_at;
	std::optional<Clock::time_point> sent_at;
};

/* MicStep — что такт измерителя делает со входом. */
enum class MicStep { Keep, Attach, Detach };

/* MicTick — такт измерителя: выключен ли он сервером, держит ли вход, пора ли искать вход. */
struct MicTick {
	bool off = false;
	bool attached = false;
	bool attach_due = false;
};

/*
 * mic_step — шаг такта: выключенный отпускает вход и не ищет его, включённый без входа ищет в свой срок.
 *
 * Заметки:
 * - Без входа событие `overlay-mic` не уходит: так `OverlayMic {off: true}` гасит 25 событий в секунду
 *   в каждый браузерный источник.
 */
MicStep mic_step(const MicTick &tick);

/* MeterRest — чего ждёт измеритель между тактами: выключен ли он, держит ли вход и сроки его дел. */
struct MeterRest {
	bool off = false;
	bool attached = false;
	Clock::time_point next_level;
	Clock::time_point next_attach;
	Clock::time_point next_report;
};

/*
 * meter_wake — когда измерителю проснуться самому; пусто — только от новой цели или остановки.
 *
 * Заметки:
 * - Без входа такт уровня не нужен: поток просыпается искать вход и раз в секунду сказать серверу, что его нет.
 */
std::optional<Clock::time_point> meter_wake(const MeterRest &rest);

/* next_level_at — срок следующего такта уровня: по расписанию, а опоздавший такт пропущенного не отрабатывает. */
Clock::time_point next_level_at(Clock::time_point due, Clock::time_point now);

/*
 * MicAim — какой вход слушает измеритель: цель от сервера (`OverlayMic`), есть ли новая и сон до неё.
 *
 * Заметки:
 * - До первого `OverlayMic` цель — `off`: без сервера плагин не слушает ничего. Сервер называет цель при каждом
 *   подъёме связи.
 * - `aim` и `close` зовут другие потоки, `take` и `wait` — поток измерителя. Признак новой цели меняется и читается
 *   под одним замком: цель, пришедшая между проверкой и сном, сон не проспит.
 */
class MicAim {
public:
	MicAim();

	/* aim — новая цель, из любого потока; будит `wait`. */
	void aim(const MicTarget &target);

	/* take — новая цель с прошлого `take` в `target`; ложь — её нет, `target` не тронут. */
	bool take(MicTarget &target);

	/* wait — спать до новой цели, `close` или срока `until`; срока нет — сколько угодно. */
	void wait(const std::optional<Clock::time_point> &until);

	/* close — остановка: `wait` возвращается сразу, и теперь, и потом. */
	void close();

	bool closed();

private:
	std::mutex mutex;
	std::condition_variable wake;
	MicTarget next;
	bool waiting = false;
	bool shut = false;
};

/* MeterCounts — счёт секунды для `PluginMeter`. */
struct MeterCounts {
	int sent = 0;
	int failed = 0;
	int code = -1;
	bool listening = false;
	float peak_db = NOTHING_DB;
};

/*
 * meter_data — данные `PluginMeter`: сколько событий ушло странице, сколько нет, код итога, слушается
 * ли вход и пик секунды в дБ.
 *
 * Заметки:
 * - Пик не тише −100 дБ: JSON не знает −∞.
 */
std::string meter_data(const MeterCounts &counts);

} // namespace overlay
