/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <deque>
#include <functional>
#include <map>
#include <string>

#include "backoff.hpp"
#include "frame.hpp"
#include "url.hpp"

namespace overlay {

/* InputFacts — что OBS знает о входе: есть ли он, какого он вида и какой адрес в его настройках. */
struct InputFacts {
	bool found = false;
	std::string kind;
	std::string url;
};

/* SceneRef — как запрос называет сцену или вход: именем или uuid. */
struct SceneRef {
	std::string name;
	std::string uuid;
};

/*
 * ObsFacts — вопросы лимитов к OBS; в плагине на них отвечает libobs (`src/obs/facts.cpp`), в
 * тестах — подделка.
 */
struct ObsFacts {
	std::function<InputFacts(const SceneRef &input)> input;
	std::function<bool(const SceneRef &scene)> within_program;
};

/* Cut — ответ obs-websocket после лимита; `refusal` не пуст — ответ не уходит, отказ 903. */
struct Cut {
	std::string data;
	std::string refusal;
};

/* browser_settings_cut — настройки браузерного источника → только то, что можно вынести. */
std::string browser_settings_cut(const std::string &settings, const AppOrigin &origin);

/*
 * Limits — ограничения аргументов запросов из белого списка (код 903).
 *
 * Заметки:
 * - Белый список решает, какой запрос можно; лимиты — над чем: сломанный сервер может спрятать
 *   источник программной сцены, но не прочесть чужой виджет.
 * - `SetSceneItemEnabled` и `OverlayCameraShot` считаются за всю жизнь OBS, а не за сокет: новый
 *   звонок счёт не сбрасывает. Снимок рисует источник в графике OBS, поэтому их не больше 8 в секунду.
 */
class Limits {
public:
	Limits(ObsFacts facts, AppOrigin origin);

	/* before — можно ли выполнять запрос, из белого списка или свой; слова отказа или пусто. */
	std::string before(const Request &request, Clock::time_point now);

	/* after — ответ obs-websocket на запрос `type` после лимита. */
	Cut after(const std::string &type, const std::string &data) const;

private:
	std::string check_toggle(const std::string &data, Clock::time_point now);
	std::string check_press(const std::string &data) const;
	std::string check_per_minute(const std::string &type, Clock::time_point now);

	ObsFacts facts;
	AppOrigin origin;
	std::deque<Clock::time_point> toggles;
	std::deque<Clock::time_point> shots;
	std::map<std::string, std::deque<Clock::time_point>> per_minute; // свои запросы с пределом в минуту
};

} // namespace overlay
