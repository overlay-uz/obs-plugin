/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <functional>
#include <string>
#include <vector>

#include <QWidget>

class QLabel;
class QToolButton;
class QVBoxLayout;
class QWidget;

namespace overlay {

/* SectionLine — строка секции: текст словами плагина и беда ли это (цвет предупреждения). */
struct SectionLine {
	std::string text;
	bool trouble = false;
};

/*
 * StreamsSection — секция «Мультистрим и вертикаль» вверху дока overlay.uz: в эфире — строки выходов, под
 * ними кнопка «Настройки…».
 *
 * Заметки:
 * - Рисует плагин сам из своих выходов, вид — как у секций сервера: сервер не может спрятать, куда уходит
 *   видео.
 * - Без Q_OBJECT и moc: кнопки — лямбдами; все методы — из потока интерфейса.
 */
class StreamsSection : public QWidget {
public:
	StreamsSection(QWidget *parent, std::function<void()> settings);

	/* show_lines — строки эфира; пусто — вне эфира, только кнопка. */
	void show_lines(const std::vector<SectionLine> &lines);

private:
	void fold(bool now_open);

	QToolButton *arrow = nullptr;
	QWidget *body = nullptr;
	QVBoxLayout *rows = nullptr;
	std::vector<QLabel *> labels;
	bool open = true;
};

} // namespace overlay
