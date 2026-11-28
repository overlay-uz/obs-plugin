/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace overlay::dock {

/*
 * Вид родного дока: то, что сервер строит в комнате и шлёт запросом `OverlayDockView`.
 * Плагин только рисует его и шлёт нажатия назад.
 *
 * Заметки:
 * - Вид проверяется целиком до рисования: вид за пределом, слишком глубокий или с повтором id
 *   отбрасывается, а док держит последний хороший. Предел есть у каждого списка вида: тысячи строк
 *   в 64 КиБ заперли бы окно OBS перестройкой виджетов. Элемент незнакомого вида пропускается: так
 *   плагин живёт с более новым сервером.
 * - Текст вида — только простой текст: управляющие символы и знаки, переворачивающие строку,
 *   вычищает `plain_text`; разметку не толкует ни ядро, ни Qt (`Qt::PlainText`).
 * - `life` — число или строка; хранится как текст JSON и уходит назад в действии тем же значением.
 */

const size_t VIEW_BYTES_LIMIT = 65536;
const size_t DOCKS_LIMIT = 12;
const size_t SECTIONS_LIMIT = 12; // в одном доке
const size_t ELEMENTS_LIMIT = 24; // в одной секции, шапка и тело вместе
const size_t TEXT_LIMIT = 200;    // символов, не байт
const size_t LABEL_LIMIT = 40;
const size_t ID_LIMIT = 64;
const size_t ROWS_LIMIT = 64;       // строк в элементе `list`
const size_t CARDS_LIMIT = 32;      // карточек в элементе `cards`
const size_t LINES_LIMIT = 32;      // строк в элементе `text`
const size_t BUTTONS_LIMIT = 64;    // кнопок в элементе `buttons` и в карточке
const size_t LINKS_LIMIT = 16;      // связей в элементе `status`
const size_t WITH_LIMIT = 16;       // полей в `with` кнопки
const size_t VIEW_DEPTH_LIMIT = 15; // вложенность вида; кадр с ним — на уровень глубже, до `DEPTH_LIMIT`
const int DOCK_VERSION = 2;         // 2 — плагин заводит два дока; сервер шлёт плагину 1 и пять прежних

/* Kind — вид элемента, версия 1. */
enum class Kind { Status, Alarm, Text, Buttons, Toggle, Number, Slider, List, Cards, Meter };

/* Tone — оттенок текста, кнопки или тревоги; `Plain` — без оттенка. */
enum class Tone { Plain, Muted, Good, Warn, Bad, Danger };

/* Mark — точка связи или строки: есть, нет и не нужна, пропала. */
enum class Mark { Up, Off, Down };

/* Button — кнопка элемента `buttons`, строки `list` или карточки `cards`. */
struct Button {
	std::string id;
	std::string label;
	Tone tone = Tone::Plain;
	bool active = false;
	bool disabled = false;
	bool confirm = false; // `confirm: "second"` — со второго нажатия
	std::string arg;
	std::vector<std::string> with; // id элементов `number`, чьи значения уходят с нажатием
};

/* Line — строка элемента `text`; `{t}` в тексте — часы до `until` или от `since`. */
struct Line {
	std::string text;
	Tone tone = Tone::Plain;
	std::optional<long long> until;
	std::optional<long long> since;
};

/* LinkMark — связь в элементе `status`. */
struct LinkMark {
	std::string name;
	Mark state = Mark::Off;
};

/* Row — строка элемента `list`. */
struct Row {
	std::string id;
	Mark dot = Mark::Off;
	std::string name;
	std::string note;
	Tone tone = Tone::Plain;
	std::optional<Button> button;
};

/* Card — карточка элемента `cards` (донат, ждущий решения). */
struct Card {
	std::string id;
	std::string title;
	std::string amount;
	std::string source;
	std::string text;
	std::vector<Button> buttons;
};

/*
 * Element — элемент секции. Поля общие на все виды: каждый вид читает свои.
 *
 * Заметки:
 * - `print` — канонический текст JSON элемента: по нему сравнение двух видов решает, трогать ли
 *   виджет (`dock_diff`).
 */
struct Element {
	std::string id;
	Kind kind = Kind::Text;
	std::string print;
	std::optional<long long> live_since; // status: в эфире с этого момента сервера
	std::vector<LinkMark> links;         // status
	std::string text;                    // alarm
	Tone tone = Tone::Plain;             // alarm
	std::optional<long long> since;      // alarm
	std::vector<Line> lines;             // text
	int columns = 1;                     // buttons, list
	std::vector<Button> buttons;         // buttons
	std::string label;                   // toggle, number, slider, meter
	bool on = false;                     // toggle
	bool disabled = false;               // toggle
	bool local_cues = false;             // toggle: `local: "cues"` — свой переключатель плагина
	std::string unit;                    // number
	std::string placeholder;             // number
	std::optional<long long> value;      // number (пусто — значение сервера), slider
	long long min = 0;                   // number
	long long max = 0;                   // number
	std::vector<Row> rows;               // list
	std::vector<Card> cards;             // cards
};

/* Section — секция дока: шапка видна и в свёрнутой. */
struct Section {
	std::string id;
	std::string title;
	bool open = true;
	std::string summary;
	std::vector<Element> head;
	std::vector<Element> body;
	size_t unknown = 0; // элементов незнакомого вида пропущено
};

/* Dock — один док OBS. */
struct Dock {
	std::string id;
	std::string title;
	bool show = false;
	std::vector<Section> sections;
};

/* View — вид комнаты целиком. */
struct View {
	std::string life; // текст JSON жизни комнаты
	long long rev = 0;
	long long at = 0;
	std::string lang;
	std::vector<Dock> docks;
};

/* ViewRead — разобранный вид или слова о том, чем он плох (пусто — хорош). */
struct ViewRead {
	View view;
	std::string problem;
};

/*
 * parse_view — данные `OverlayDockView` → вид в пределах контракта.
 *
 * Заметки:
 * - В `problem` — только наши слова о пределе, ни слова из вида: строка идёт в журнал OBS.
 */
ViewRead parse_view(const std::string &data);

/* plain_text — текст без управляющих символов и знаков, переворачивающих строку. */
std::string plain_text(const std::string &text);

/* text_length — длина текста UTF-8 в символах. */
size_t text_length(const std::string &text);

/* button_text — подпись для кнопки Qt: `&` удваивается, иначе Qt съест его как подчёркнутую букву. */
std::string button_text(const std::string &label);

/* is_element_id — id элемента, секции или дока: `[a-z0-9.-]{1,64}`. */
bool is_element_id(const std::string &id);

/* Place — где в виде стоит элемент или кнопка: док и секция. */
struct Place {
	std::string dock;
	std::string section;
};

/* place_of — док и секция элемента или кнопки по id; нет такого — пусто. */
std::optional<Place> place_of(const View &view, const std::string &id);

/* kind_names — виды, которые этот плагин рисует: они уходят в hello. */
const std::vector<std::string> &kind_names();

} // namespace overlay::dock
