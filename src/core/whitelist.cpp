/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "whitelist.hpp"

namespace overlay {

namespace {

/* Запросы, которые плагин пропускает в obs-websocket.

   Заметки:
   - GetCurrentProgramScene здесь нет: без сцены в эфире obs-websocket 5.7.6 роняет на нём OBS
     (решение 2026-11-22 «Плагин 0.4.3 не пропускает GetCurrentProgramScene»). */
const char *const ALLOWED[] = {
	"GetVersion",   "GetStats",         "GetVideoSettings",      "GetStreamStatus",
	"GetSceneList", "GetSceneItemList", "GetGroupSceneItemList", "GetSceneItemTransform",
	"GetInputList", "GetInputSettings", "SetSceneItemEnabled",   "PressInputPropertiesButton",
};

} // namespace

bool is_allowed(const std::string &request_type)
{
	for (const char *allowed : ALLOWED) {
		if (request_type == allowed) {
			return true;
		}
	}

	return false;
}

} // namespace overlay
