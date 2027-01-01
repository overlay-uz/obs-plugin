/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <functional>
#include <map>
#include <optional>
#include <string>

#include <QWidget>

#include "../core/dock_diff.hpp"
#include "../core/dock_own.hpp"
#include "dock_elements.hpp"

class QLabel;
class QStackedLayout;
class QVBoxLayout;

namespace overlay {

class SectionBox;

/* FoldMemory — свёрнутые стримером секции: свои у плагина, сервер их не знает. */
struct FoldMemory {
	std::function<std::optional<bool>(const std::string &section)> open;
	std::function<void(const std::string &section, bool open)> remember;
};

/*
 * ViewPanel — один док OBS родного дока: строка о связи, записка или секции вида.
 *
 * Заметки:
 * - Новый вид меняет только то, что назвал план (`dock_diff`): виджет без перемен не трогается.
 * - Пока стоит тревога о связи, содержимое заперто целиком, а строка пишет время данных.
 */
class ViewPanel : public QWidget {
public:
	ViewPanel(QWidget *parent, DockInput input, FoldMemory folds);

	/* show_note — записка вместо секций (`Native.*` из слов плагина); секции убираются. */
	void show_note(const char *key);

	/* show_dock — док нового вида по плану. */
	void show_dock(const dock::Dock &dock, const dock::DockPlan &plan);

	/* refresh — запертые и взведённые кнопки и часы. */
	void refresh(const DockLive &live);

	/* show_alarm — своя тревога плагина над секциями; пусто — убрать и отпереть. */
	void show_alarm(const QString &text);

	/* show_error — строка под секцией: отказ или молчание сервера; пусто — убрать. */
	void show_error(const std::string &section, const QString &text);

	/* number — поле `number` по id; нет его — `nullptr`. */
	NumberBox *number(const std::string &id) const;

	/* add_configure — кнопка «Настроить» под секциями: элементы дока выбираются в панели; `page` — её адрес сейчас. */
	void add_configure(const std::function<std::string()> &page);

	/* show_own — своя секция плагина под `dock::OWN_AFTER`; пусто — спрятать. */
	void show_own(const std::optional<dock::Section> &section);

protected:
	void changeEvent(QEvent *event) override;

private:
	void restyle();
	void place_own();
	void clear();
	void order(const dock::Dock &dock);

	DockInput input;
	FoldMemory folds;
	QLabel *alarm = nullptr;
	QStackedLayout *pages = nullptr;
	QLabel *note = nullptr;
	QWidget *content = nullptr;
	QVBoxLayout *column = nullptr;
	std::map<std::string, SectionBox *> sections;
	SectionBox *own = nullptr; // своя секция плагина: вид сервера её не трогает
};

} // namespace overlay
