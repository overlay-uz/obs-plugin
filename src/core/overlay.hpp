/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <functional>
#include <string>
#include <vector>

#include "clip_requests.hpp"
#include "dispatch.hpp"
#include "dock_requests.hpp"
#include "look_parts.hpp"
#include "roads.hpp"
#include "room_flags.hpp"
#include "room_links.hpp"
#include "setup.hpp"
#include "vertical_requests.hpp"
#include "url.hpp"

namespace overlay {

/*
 * Свои запросы плагина: сервер просит то, чего нет в obs-websocket, а плагин делает сам.
 *
 * Заметки:
 * - Провод только растёт: запрос не меняет смысла и вида, новое поле — новый запрос. Сервер шлёт
 *   только то, что плагин назвал в `PluginHello`; незнакомое плагин отвергает кодом 900.
 */

const int WHITELIST_VERSION = 12; // растёт с каждой правкой белого списка и лимитов

/* own_requests — имена своих запросов: они же уходят в `PluginHello`. */
const std::vector<std::string> &own_requests();

/* is_own — запрос плагина, а не obs-websocket. */
bool is_own(const std::string &type);

/* MicTarget — какой вход слушать: uuid, иначе канал вывода (1..6) общих входов OBS. */
struct MicTarget {
	std::string uuid;
	int channel = 3;
	bool off = false; // `{off: true}`: не слушать ничего до следующей цели; в `config.json` не идёт
};

/* Update — строка об обновлении в доке. */
struct Update {
	std::string version;
	std::string url;
};

/* OwnHandlers — что плагин делает по своим запросам; аргументы уже проверены. */
struct OwnHandlers {
	std::function<void(const std::string &url)> dock;
	std::function<void(const MicTarget &target)> mic;
	std::function<void(const Update *update)> notice;
	std::function<Answer(const std::string &source_uuid)> camera_shot;
	std::function<Answer(const setup::Ask &ask)> setup_scene;
	dock::DockHandlers native;
	vertical::VerticalHandlers verticals;
	look::LookHandlers looks;
	clip::ClipHandlers clips;
	road::RoadHandlers roads;
	std::function<void(const RoomFlags &flags)> room_flags;
	std::function<void(const RoomLinks &links)> room_links;
};

/* OwnRequest — свой запрос плагина: тип и данные (текст JSON или пусто). */
struct OwnRequest {
	std::string type;
	std::string data;
};

/*
 * handle_own — свой запрос плагина → ответ; аргументы вне лимитов — код 903.
 *
 * Заметки:
 * - Адрес дока — только на нашем хосте: сломанный сервер не откроет в OBS чужую страницу.
 */
Answer handle_own(const OwnRequest &request, const AppOrigin &origin, const OwnHandlers &handlers);

/*
 * DockPage — какой адрес стоит в панели дока и надо ли его менять.
 *
 * Заметки:
 * - Сервер шлёт `OverlayDock` после каждого hello: тот же адрес после деплоя не перезагружает страницу
 *   в эфире.
 * - Потерянная связь адрес не трогает: у страницы свой сокет и свои тревоги. Убирает его только 4002.
 */
class DockPage {
public:
	/* take — новый адрес от сервера; истина — панель должна открыть его. */
	bool take(const std::string &url);

	/* revoke — устройство отвязано: страницы больше нет. */
	void revoke();

	/* url — адрес, который стоит сейчас; пусто — страницы нет. */
	const std::string &url() const { return current; }

private:
	std::string current;
};

/* HelloFacts — что плагин сообщает о себе первым кадром. */
struct HelloFacts {
	std::string obs;
	std::string plugin;
	unsigned int websocket_api = 0;
	std::string qt;
	std::string cef;
	bool ready = false;
	std::string locale;
};

/*
 * hello_data — данные `PluginHello`: версии, готовность, свои запросы и события, версия белого списка,
 * язык OBS, виды элементов родного дока и части оформления (`look`: версия и эффекты фильтра камеры).
 *
 * Заметки:
 * - `cef` — `panel-<версия>` интерфейса панели obs-browser, пусто — панели нет: версию самого CEF
 *   obs-browser не отдаёт.
 * - `dock.kinds` — виды, которые плагин рисует: элемент другого вида сервер в вид не кладёт.
 * - `events` — свои события плагина: с `OverlaySceneItemMoved` сервер не опрашивает место камеры.
 */
std::string hello_data(const HelloFacts &facts);

/* PairKind — что прислал сервер в сокет привязки. */
enum class PairKind { Other, Code, ShowCode, Paired };

/* PairFrame — разобранный кадр привязки. */
struct PairFrame {
	PairKind kind = PairKind::Other;
	std::string code;
	std::string token;
};

/*
 * parse_pair_frame — кадр сокета привязки `{type, data}`.
 *
 * Заметки:
 * - Код — только буквы, цифры и дефис, иначе кадр не считается кодом: код идёт в адрес браузера.
 * - `OverlayPairShowCode` кода не несёт: сервер только просит показать тот, что плагин уже знает.
 */
PairFrame parse_pair_frame(const std::string &text);

/* PairEnd — чем кончилась привязка без токена. */
enum class PairEnd { Failed, Expired, Dropped, Stopping, Busy };

/*
 * pair_end — как назвать конец привязки стримеру.
 *
 * Заметки:
 * - 1012 — сервер останавливается. 1000 после кода — срок кода вышел (стол закрывает так); всё
 *   остальное после кода — обрыв, а без кода сервер просто не ответил.
 */
PairEnd pair_end(bool got_code, int close_code);

/*
 * pair_refused — как назвать отказ сервера до апгрейда сокета привязки по его коду HTTP.
 *
 * Заметки:
 * - 503 и 429 — стол привязки занят или этот клиент открыл все свои коды: стример жмёт «Привязать»
 *   через минуту, а не проверяет интернет.
 */
PairEnd pair_refused(long http_status);

/* shown_code — код для глаз: `ABC123` → `ABC-123`. */
std::string shown_code(const std::string &code);

/* pair_socket_url — адрес сокета привязки: адрес сервера с `?pair=1`. */
std::string pair_socket_url(const std::string &server);

/* pair_page_url — страница панели с кодом в якоре: якорь не доходит до журналов сервера. */
std::string pair_page_url(const std::string &server, const std::string &code);

} // namespace overlay
