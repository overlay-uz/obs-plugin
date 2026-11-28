/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "controls_button.hpp"

#include <QBoxLayout>
#include <QDockWidget>
#include <QPushButton>
#include <QWidget>

#include "../core/dock_view.hpp"

namespace overlay {

namespace {

const char *const CONTROLS_DOCK = "controlsDock";          // `OBSBasic.cpp`: док «Управление»
const char *const SETTINGS_BUTTON = "settingsButton";      // `OBSBasicControls.ui`: «Настройки»
const char *const OUR_BUTTON = "overlayUzPlatformsButton"; // своя кнопка: второй раз не ставится

/* settings_of — кнопка «Настройки» дока «Управление»; нет дока или кнопки — пусто. */
QPushButton *settings_of(QWidget *main_window)
{
	if (main_window == nullptr) {
		return nullptr;
	}

	QDockWidget *controls = main_window->findChild<QDockWidget *>(CONTROLS_DOCK);

	return controls != nullptr ? controls->findChild<QPushButton *>(SETTINGS_BUTTON) : nullptr;
}

} // namespace

bool ControlsButton::attach(QWidget *main_window, const QString &text, std::function<void()> clicked)
{
	QPushButton *settings = settings_of(main_window);
	QWidget *frame = settings != nullptr ? settings->parentWidget() : nullptr;
	QBoxLayout *column = frame != nullptr ? qobject_cast<QBoxLayout *>(frame->layout()) : nullptr;
	int at = column != nullptr ? column->indexOf(settings) : -1;

	if (at < 0 || button != nullptr || frame->findChild<QPushButton *>(OUR_BUTTON) != nullptr) {
		return false;
	}

	// `&` в «Multistream & Vertical» Qt съел бы как подчёркнутую букву кнопки.
	button = new QPushButton(QString::fromStdString(dock::button_text(text.toStdString())), frame);
	button->setObjectName(OUR_BUTTON);
	button->setSizePolicy(settings->sizePolicy());
	button->setMinimumSize(settings->minimumSize());
	button->setVisible(shown);
	column->insertWidget(at + 1, button);

	QObject::connect(button, &QPushButton::clicked, button, [clicked] {
		if (clicked) {
			clicked();
		}
	});

	return true;
}

void ControlsButton::show(bool now)
{
	shown = now;

	if (button != nullptr) {
		button->setVisible(shown);
	}
}

} // namespace overlay
