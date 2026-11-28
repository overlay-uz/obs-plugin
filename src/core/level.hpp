/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <atomic>
#include <chrono>
#include <mutex>
#include <string>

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
 *   Странице уходит 25 раз в секунду: каждые 40 мс — пик за прошедший отрезок.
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

/*
 * MicAim — какой вход слушает измеритель: цель от сервера (`OverlayMic`) и есть ли новая.
 *
 * Заметки:
 * - До первого `OverlayMic` цель — `off`: без сервера плагин не слушает ничего и не шлёт страницам
 *   25 событий в секунду. Сервер называет цель при каждом подъёме связи.
 * - `aim` зовёт поток запросов, `take` — поток измерителя.
 */
class MicAim {
public:
	MicAim();

	/* aim — новая цель, из любого потока. */
	void aim(const MicTarget &target);

	/* take — новая цель с прошлого `take` в `target`; ложь — её нет, `target` не тронут. */
	bool take(MicTarget &target);

private:
	std::mutex mutex;
	MicTarget next;
	bool waiting = false;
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
