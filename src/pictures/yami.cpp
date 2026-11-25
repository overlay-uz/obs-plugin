/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "yami.hpp"

#include "../core/theme_text.hpp"

namespace overlay::pictures {

/*
 * Цвета — палитра Yami (frontend/data/themes/Yami.obt, OBS 32.0.4): grey1–8, blue1–5, red3, green3, yellow3.
 * Размеры классов текста — из `core/theme_text`, списанные с той же темы.
 */
QString yami_style()
{
	return QString::fromStdString(dock::yami_text_rules()) + R"(
QWidget {
    background-color: #1D1F26;
    color: #FFFFFF;
    font-family: 'Open Sans', Helvetica, Arial, sans-serif;
    font-size: 10pt;
    selection-background-color: #284CB8;
}
QWidget:disabled { color: #999999; }
QLabel, QCheckBox { background: transparent; }
QScrollArea, QScrollArea > QWidget > QWidget { background-color: #1D1F26; }
[class~="text-muted"] { color: #999999; }
[class~="text-warning"] { color: #B88A16; }
[class~="text-danger"] { color: #C01C37; }
[class~="text-success"] { color: #25A231; }
QPushButton {
    background-color: #3C404D;
    color: #FFFFFF;
    border: 1px solid #3C404D;
    border-radius: 4px;
    min-height: 20px;
    margin-top: 2px;
    margin-bottom: 2px;
    padding: 4px 16px;
    outline: none;
}
QPushButton:hover { background-color: #464B59; border-color: #5B6273; }
QPushButton:pressed { background-color: #1D1F26; border-color: #3C404D; }
QPushButton:checked { background-color: #284CB8; border-color: #476BD7; }
QPushButton:disabled { background-color: #272A33; border-color: #3C404D; color: #999999; }
QPushButton[class~="button-primary"] { background-color: #213E97; border-color: #284CB8; }
QPushButton[class~="text-danger"] { color: #FFFFFF; background-color: #7D1224; border-color: #C01C37; }
QLineEdit {
    background-color: #3C404D;
    border: 1px solid #3C404D;
    border-radius: 4px;
    padding: 4px 8px;
    min-height: 20px;
}
QLineEdit:hover { background-color: #1D1F26; border-color: #5B6273; }
QLineEdit:focus { background-color: #1D1F26; border-color: #284CB8; }
QLineEdit[class~="text-danger"] { color: #E85E75; border-color: #C01C37; }
QCheckBox { margin-top: 2px; margin-bottom: 2px; spacing: 4px; }
QCheckBox::indicator {
    width: 16px;
    height: 16px;
    margin-right: 4px;
    border: 1px solid #5B6273;
    border-radius: 3px;
    background-color: #1D1F26;
}
QCheckBox::indicator:checked { background-color: #284CB8; border-color: #718CDC; }
QCheckBox::indicator:disabled { border-color: #3C404D; }
QSlider::groove:horizontal { height: 4px; background-color: #3C404D; border-radius: 2px; }
QSlider::sub-page:horizontal { background-color: #476BD7; border-radius: 2px; }
QSlider::handle:horizontal {
    width: 12px;
    margin: -5px 0;
    background-color: #D6D6D6;
    border-radius: 6px;
}
QProgressBar { background-color: #3C404D; border: none; border-radius: 2px; min-height: 8px; max-height: 8px; }
QProgressBar::chunk { background-color: #25A231; border-radius: 2px; }
QToolButton { background-color: transparent; border: none; border-radius: 4px; padding: 2px; }
QToolButton:hover { background-color: #464B59; }
QFrame[frameShape="1"], QFrame[frameShape="2"], QFrame[frameShape="3"], QFrame[frameShape="4"] {
    border: 1px solid #272A33;
}
QScrollBar:vertical { background: #272A33; width: 12px; }
QScrollBar::handle:vertical { background: #3C404D; border-radius: 4px; min-height: 20px; }
QScrollBar::add-line, QScrollBar::sub-line { height: 0; width: 0; }
QLabel#dock-title {
    background-color: #3C404D;
    font-weight: bold;
    padding: 4px;
    border-top-left-radius: 4px;
    border-top-right-radius: 4px;
}
)";
}

} // namespace overlay::pictures
