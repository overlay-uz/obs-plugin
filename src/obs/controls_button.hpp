/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <functional>

#include <QPointer>
#include <QString>

class QPushButton;
class QWidget;

namespace overlay {

/*
 * ControlsButton — кнопка «Мультистрим и вертикаль» в доке OBS «Управление», прямо под «Настройками», той же
 * кнопкой темы, что её соседи.
 *
 * Заметки:
 * - API для этого у OBS нет: кнопка ищет док `controlsDock`, в нём `settingsButton` и встаёт в его столбец
 *   (`buttonsVLayout` рамки `controlsFrame`) — так в OBS 32.0.4 и 33.0.1 (`OBSBasic.cpp`,
 *   `forms/OBSBasicControls.ui`). Не нашлось — кнопки нет, остаётся пункт «Сервис».
 * - Каждый указатель проверяется, своя кнопка держится `QPointer`: док OBS может уйти раньше плагина.
 */
class ControlsButton {
public:
	/* attach — найти «Настройки» в «Управлении» и встать под ними; только поток интерфейса. */
	bool attach(QWidget *main_window, const QString &text, std::function<void()> clicked);

	/* show — видна, пока у комнаты открыт флаг `multistream`; только поток интерфейса. */
	void show(bool shown);

private:
	QPointer<QPushButton> button;
	bool shown = false;
};

} // namespace overlay
