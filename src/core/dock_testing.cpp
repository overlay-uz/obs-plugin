/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "dock_testing.hpp"

namespace overlay::dock::testing {

std::string full_view()
{
	return R"({
  "life": 1767225600000, "rev": 7, "at": 1767229200000, "lang": "ru",
  "docks": [
    {"id": "live", "title": "Эфир", "show": true, "sections": [
      {"id": "live.status", "title": "Статус", "open": true, "head": [], "body": [
        {"id": "live.status.bar", "kind": "status", "live": {"since": 1767225600000},
         "links": [{"name": "Twitch", "state": "up"}, {"name": "OBS", "state": "down"}]},
        {"id": "live.status.obs", "kind": "alarm", "text": "OBS не на связи", "tone": "bad",
         "since": 1767229100000}
      ]},
      {"id": "live.screens", "title": "Экраны", "open": true,
       "head": [{"id": "live.screens.minutes", "kind": "number", "label": "мин", "value": null,
                 "min": 0, "max": 180, "placeholder": "5"}],
       "body": [{"id": "live.screens.buttons", "kind": "buttons", "columns": 2, "items": [
         {"id": "live.screens.brb", "label": "BRB", "confirm": "second", "with": ["live.screens.minutes"]},
         {"id": "live.screens.clear", "label": "Убрать", "tone": "danger"}
       ]}]},
      {"id": "live.actions", "title": "Действия", "open": true, "summary": "очередь: 2", "head": [], "body": [
        {"id": "live.actions.buttons", "kind": "buttons", "columns": 4, "items": [
          {"id": "live.actions.skip", "label": "SKIP", "confirm": "second", "arg": "card-41"},
          {"id": "live.actions.mute", "label": "MUTE", "active": true}
        ]},
        {"id": "live.actions.line", "kind": "text", "lines": [
          {"text": "BRB · {t}", "tone": "warn", "until": 1767229500000}
        ]}
      ]}
    ]},
    {"id": "donations", "title": "Донаты", "show": true, "sections": [
      {"id": "donations.queue", "title": "Очередь", "open": true, "summary": "ждут 1",
       "head": [{"id": "donations.queue.auto", "kind": "toggle", "label": "Сразу в эфир", "on": false}],
       "body": [{"id": "donations.queue.cards", "kind": "cards", "items": [
         {"id": "card-7", "title": "Зритель", "amount": "50 000 UZS", "source": "Taps", "text": "Привет",
          "buttons": [{"id": "donations.queue.approve", "label": "В эфир", "arg": "d-7"},
                      {"id": "donations.queue.reject", "label": "Скрыть", "tone": "danger", "arg": "d-7"}]}
       ]}]}
    ]},
    {"id": "scene", "title": "Сцена", "show": true, "sections": [
      {"id": "scene.cs2", "title": "CS2", "open": true, "head": [], "body": [
        {"id": "scene.cs2.voice", "kind": "toggle", "label": "Голос", "on": true}
      ]}
    ]},
    {"id": "health", "title": "Здоровье", "show": true, "sections": [
      {"id": "health.pages", "title": "Страницы", "open": true, "head": [], "body": [
        {"id": "health.pages.list", "kind": "list", "columns": 2, "rows": [
          {"id": "page-alerts", "dot": "up", "name": "alerts"},
          {"id": "page-chat", "dot": "down", "name": "chat", "note": "нет", "tone": "bad"}
        ]}
      ]}
    ]},
    {"id": "totals", "title": "Итоги", "show": false, "sections": [
      {"id": "totals.totals", "title": "Итоги", "open": false, "head": [], "body": [
        {"id": "totals.totals.members", "kind": "number", "value": 12, "min": 0, "max": 10000000}
      ]}
    ]},
    {"id": "firewall", "title": "FIREWALL", "show": false, "sections": [
      {"id": "firewall.round", "title": "Раунд", "open": true, "head": [], "body": [
        {"id": "firewall.round.line", "kind": "text", "lines": [{"text": "идёт {t}", "since": 1767229000000}]}
      ]}
    ]},
    {"id": "sound", "title": "Звук", "show": false, "sections": [
      {"id": "sound.sfx", "title": "Звуки", "open": true, "head": [], "body": [
        {"id": "sound.sfx.volume", "kind": "slider", "label": "Громкость", "value": 70},
        {"id": "sound.sfx.cues", "kind": "toggle", "label": "Сигналы", "on": true, "local": "cues"}
      ]}
    ]}
  ]
})";
}

std::string small_view(long long rev)
{
	return R"({"life": 1767225600000, "rev": )" + std::to_string(rev) + R"(, "at": 1767229200000, "lang": "en",
  "docks": [{"id": "live", "title": "Live", "show": true, "sections": [
    {"id": "live.status", "title": "Status", "open": true, "head": [], "body": [
      {"id": "live.status.bar", "kind": "status", "live": null, "links": []}
    ]},
    {"id": "live.actions", "title": "Actions", "open": true, "head": [], "body": [
      {"id": "live.actions.buttons", "kind": "buttons", "columns": 2, "items": [
        {"id": "live.actions.breach", "label": "BREACH"},
        {"id": "live.actions.clear", "label": "CLEAR"}
      ]}
    ]}
  ]}]})";
}

} // namespace overlay::dock::testing
