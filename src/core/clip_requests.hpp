/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <functional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "clip_mp4.hpp"
#include "dispatch.hpp"

namespace overlay::clip {

/*
 * Запросы «Клипов из OBS»: пять имён, их аргументы и слова ответа; решают и трогают OBS обработчики.
 *
 * Заметки:
 * - Занятый буфер — не отказ: ответ 100 со словом. 903 — кривые аргументы, закрытый флаг `obsClips` и темп.
 */

const char *const WANT_REQUEST = "OverlayClips";
const char *const SAVE_REQUEST = "OverlayClipSave";
const char *const DROP_REQUEST = "OverlayClipDrop";
const char *const CUT_REQUEST = "OverlayClipCut";
const char *const FOLDER_REQUEST = "OverlayClipsFolder";

const size_t DROP_LIMIT = 16;         // сырых в одном `OverlayClipDrop`
const long long CLIP_MIN_MS = 5000;   // короче клипа не бывает
const long long CLIP_MAX_MS = 90000;  // длиннее тоже
const long long FROM_CAP_MS = 600000; // начало дальше любого сырого: окно и так пустое, а сумма не переполнится

/* request_names — пять имён: они же уходят в `PluginHello`. */
const std::vector<std::string> &request_names();

bool is_clip_request(const std::string &type);

/* is_id — id сервера или плагина: `[a-z0-9-]{1,40}`. */
bool is_id(const std::string &text);

/* is_tail_id — id хвоста, что пишет сам плагин: сервер такого не придумывает. */
bool is_tail_id(const std::string &text);

/* CutAsk — просьба вырезать: id клипа и сырого, окно и имя словами сервера. */
struct CutAsk {
	std::string clip;
	std::string raw;
	Window window;
	std::string name;
};

/* ClipHandlers — что плагин делает; аргументы уже проверены, флаг открыт. */
struct ClipHandlers {
	std::function<bool()> open;
	std::function<Answer(bool on)> want;
	std::function<Answer(const std::string &raw)> save;
	std::function<Answer(const std::vector<std::string> &raws)> drop;
	std::function<Answer(const CutAsk &ask)> cut;
	std::function<Answer()> folder;
};

/* word_answer — ответ 100 с одним словом: `{"save": "taken"}`; пустой ключ — `{}`. */
Answer word_answer(const char *key, const std::string &word);

/* cut_answer — ответ на резку словом полки; пустое слово — темп новых клипов исчерпан, 903. */
Answer cut_answer(const std::string &word);

/* handle_request — запрос клипов → ответ; флаг закрыт или аргументы кривые — 903. */
Answer handle_request(const std::string &type, const std::string &data, const ClipHandlers &handlers);

/* hello_part — `clips` для `PluginHello`. */
nlohmann::json hello_part();

} // namespace overlay::clip
