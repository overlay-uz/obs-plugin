/* SPDX-License-Identifier: GPL-2.0-or-later */

/*
 * dock-pictures — картинки родного дока без OBS и без Windows: окна Qt (`QT_QPA_PLATFORM=offscreen`)
 * рисуют виды сервера теми же виджетами плагина (`src/obs/dock_*`), что и OBS, и пишут их в PNG.
 *
 * Заметки:
 * - Это картинка, не OBS: стиль — руками расписанный Yami (`yami.cpp`), значков темы нет; слова плагина
 *   из `data/locale`, у uz английские (файла uz у плагина нет).
 * - Виды читаются из папки (`<сцена>.<язык>.json` и `scenes.json`) — их пишет тест сервера
 *   `pictures_test.go`, а не рука: картинка не расходится с настоящим строителем.
 * - Док шире своего окна (прокрутка по горизонтали) называется в stderr и помечается на странице;
 *   выход 1 он даёт только при `DOCK_PICTURES_STRICT=1`.
 *
 * Подробно: книга overlay.uz о плагине «Картинки дока»
 */

#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QLabel>
#include <QScrollArea>
#include <QTime>
#include <QVBoxLayout>

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>

#include <nlohmann/json.hpp>

#include "../core/dock_diff.hpp"
#include "../core/dock_ids.hpp"
#include "../core/dock_view.hpp"
#include "../obs/dock_panel.hpp"
#include "index_page.hpp"
#include "yami.hpp"

namespace overlay::pictures {

namespace {

const int DOCK_WIDTH = 320;         // обычная ширина дока справа в OBS; `DOCK_PICTURES_WIDTH` — другая
const char *DATA_TIME = "14:32:07"; // время «последних данных» в картинке о потерянном сервере

using Table = std::map<std::string, std::string>;

std::string read_file(const std::string &path)
{
	std::ifstream file(path, std::ios::binary);
	std::stringstream text;

	text << file.rdbuf();

	return text.str();
}

/* load_words — строки `Ключ="значение"` файла слов OBS. */
Table load_words(const std::string &path)
{
	Table table;
	std::istringstream lines(read_file(path));
	std::string line;

	while (std::getline(lines, line)) {
		size_t equals = line.find('=');

		if (equals == std::string::npos || line.size() < equals + 3) {
			continue;
		}

		table[line.substr(0, equals)] = line.substr(equals + 2, line.size() - equals - 3);
	}

	return table;
}

std::vector<Scene> load_scenes(const std::string &views)
{
	nlohmann::json list = nlohmann::json::parse(read_file(views + "/scenes.json"));
	std::vector<Scene> scenes;

	for (const nlohmann::json &each : list) {
		Scene scene;

		scene.name = each.at("name").get<std::string>();
		scene.caption = each.at("caption").get<std::string>();
		scene.lost = each.at("lost").get<bool>();
		scene.docks = each.at("docks").get<std::vector<std::string>>();
		scenes.push_back(scene);
	}

	return scenes;
}

const int TIMERS_WAIT_MS = 150; // дольше такта полосы уровня
const float MIC_LEVEL = 0.62f;  // уровень измерителя в картинке: у звукового дока видна полоса

/* Report — итог запуска: что не легло и какие доки шире своей ширины (имя картинки → на сколько px). */
struct Report {
	bool failed = false;
	std::map<std::string, int> wide;
};

/* One — всё, чтобы нарисовать один вид на одном языке. */
struct One {
	const Scene &scene;
	std::string lang;
	const dock::View &view;
	const Table &words;
	std::string out;
	Report &report;
};

DockInput input_of(const Table &words)
{
	DockInput input;

	input.word = [&words](const char *key) {
		auto found = words.find(key);

		return found == words.end() ? QString(key) : QString::fromStdString(found->second);
	};
	input.press = [](const dock::Button &) {
	};
	input.toggle = [](const std::string &, bool, bool) {
	};
	input.slide = [](const std::string &, int) {
	};
	input.mic_level = []() {
		return MIC_LEVEL;
	};

	return input;
}

/* wait_for_timers — дать таймерам виджетов (полоса уровня опрашивает раз в 40 мс) сработать до снимка. */
void wait_for_timers()
{
	QElapsedTimer waited;

	waited.start();

	while (waited.elapsed() < TIMERS_WAIT_MS) {
		QApplication::processEvents(QEventLoop::AllEvents, 10);
	}
}

/*
 * overflow — на сколько px содержимое дока шире его окна: столько прятала бы горизонтальная
 * прокрутка; 0 — помещается.
 */
int overflow(const QScrollArea &scroll)
{
	return std::max(0, scroll.widget()->minimumSizeHint().width() - scroll.viewport()->width());
}

/* dock_width — ширина картинок: `DOCK_PICTURES_WIDTH` (узкая колонка дока), иначе 320. */
int dock_width()
{
	const char *given = std::getenv("DOCK_PICTURES_WIDTH");
	int width = given == nullptr ? 0 : std::atoi(given);

	return width > 0 ? width : DOCK_WIDTH;
}

/* shoot — один док в PNG: заголовок как у дока OBS, под ним панель плагина. */
bool shoot(const One &one, const dock::Dock &dock, const dock::DockPlan &plan)
{
	QWidget frame;
	QVBoxLayout *column = new QVBoxLayout(&frame);
	QLabel *title = new QLabel(&frame);
	FoldMemory folds;

	folds.open = [](const std::string &) {
		return std::optional<bool>();
	};
	folds.remember = [](const std::string &, bool) {
	};

	ViewPanel *panel = new ViewPanel(&frame, input_of(one.words), folds);
	DockLive live;

	column->setContentsMargins(0, 0, 0, 0);
	column->setSpacing(0);
	title->setObjectName("dock-title");
	title->setTextFormat(Qt::PlainText);
	title->setText(dock.id == dock::LIVE_DOCK ? "overlay.uz"
						  : QString("overlay.uz · ") + QString::fromStdString(dock.title));
	column->addWidget(title);
	column->addWidget(panel, 1);

	live.locked = [&one](const std::string &) {
		return one.scene.lost;
	};
	live.armed = [](const std::string &) {
		return false;
	};
	live.server_now = one.view.at;

	panel->show_dock(dock, plan);
	panel->refresh(live);

	if (one.scene.lost) {
		panel->show_alarm(QString(one.words.at("Native.LinkDownSince").c_str()).arg(DATA_TIME));
	}

	frame.setFixedWidth(dock_width());
	frame.resize(dock_width(), 10);
	frame.show();
	QApplication::processEvents();

	QScrollArea *scroll = panel->findChild<QScrollArea *>();
	QLayout *content = scroll->widget()->layout();

	scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

	QWidget *alarm = panel->layout()->itemAt(0)->widget();
	int sections = content->hasHeightForWidth() ? content->totalHeightForWidth(dock_width())
						    : content->sizeHint().height();
	int head = title->sizeHint().height() + (alarm->isVisible() ? alarm->heightForWidth(dock_width()) : 0);

	frame.setFixedHeight(head + sections + 4);
	QApplication::processEvents();
	wait_for_timers();

	std::string file = picture_name(one.scene, one.lang, dock.id);
	int over = overflow(*scroll);

	if (over > 0) {
		one.report.wide[file] = over;
	}

	QString name = QString::fromStdString(one.out + "/" + file);

	return frame.grab().save(name, "PNG");
}

/* draw — картинки сцены на одном языке; ложь, если вид не годится или файл не лёг. */
bool draw(const Scene &scene, const std::string &lang, const std::string &views, const std::string &out,
	  const std::string &locale_dir, Report &report)
{
	dock::ViewRead read = dock::parse_view(read_file(views + "/" + scene.name + "." + lang + ".json"));

	if (!read.problem.empty()) {
		std::cerr << scene.name << "." << lang << ": the view is refused: " << read.problem << "\n";

		return false;
	}

	Table words = load_words(locale_dir + (lang == "ru" ? "/ru-RU.ini" : "/en-US.ini"));
	dock::ViewPlan plan = dock::diff_views(dock::View(), read.view);
	One one{scene, lang, read.view, words, out, report};
	bool done = true;

	for (size_t i = 0; i < read.view.docks.size(); i++) {
		const dock::Dock &dock = read.view.docks[i];
		bool wanted = scene.docks.empty();

		for (const std::string &each : scene.docks) {
			wanted = wanted || each == dock.id;
		}

		if (wanted && !shoot(one, dock, plan.docks[i])) {
			std::cerr << picture_name(scene, lang, dock.id) << ": not saved\n";
			done = false;
		}
	}

	return done;
}

} // namespace

} // namespace overlay::pictures

int main(int argc, char **argv)
{
	using namespace overlay::pictures;

	if (argc != 4) {
		std::cerr << "usage: dock-pictures <views-dir> <out-dir> <locale-dir>\n";

		return 2;
	}

	qputenv("QT_QPA_PLATFORM", "offscreen");
	qputenv("QT_SCALE_FACTOR", "2");

	QApplication app(argc, argv);
	std::string views = argv[1];
	std::string out = argv[2];
	Report report;

	app.setStyleSheet(yami_style());

	std::vector<Scene> scenes = load_scenes(views);

	for (const Scene &scene : scenes) {
		for (const std::string &lang : languages()) {
			report.failed = !draw(scene, lang, views, out, argv[3], report) || report.failed;
		}
	}

	std::ofstream(out + "/index.html") << index_html(scenes, report.wide);

	for (const auto &entry : report.wide) {
		std::cerr << "WIDER THAN THE DOCK: " << entry.first << " by " << entry.second << " px (of "
			  << dock_width() << ")\n";
	}

	const char *strict = std::getenv("DOCK_PICTURES_STRICT");
	bool strict_wide = strict != nullptr && std::string(strict) == "1" && !report.wide.empty();

	return report.failed || strict_wide ? 1 : 0;
}
