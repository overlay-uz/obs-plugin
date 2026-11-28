/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

namespace overlay::cue {

/* MonitorCall — чем включить монитор у источника сигналов. */
enum class MonitorCall {
	Enabled, // obs_source_set_monitoring_enabled, OBS 33 и новее
	Type,    // obs_source_set_monitoring_type, OBS 32
};

/*
 * pick_monitor — вызов монитора по символу, найденному в libobs во время работы.
 *
 * Заметки:
 * - Плагин собран против OBS 32, где нового вызова нет; OBS 33 пишет в журнал, что старый устарел.
 */
MonitorCall pick_monitor(const void *enabled_symbol);

} // namespace overlay::cue
