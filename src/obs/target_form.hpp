/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <vector>

#include <QString>

#include "../core/local_targets.hpp"
#include "targets_window.hpp"

class QLabel;
class QWidget;

namespace overlay {

const char *const DOTS = "\xe2\x80\xa2\xe2\x80\xa2\xe2\x80\xa2\xe2\x80\xa2"; // четыре точки перед подсказкой ключа

/* word — слово плагина по ключу, на языке OBS. */
QString word(const char *key);

/* note_of — строка-пояснение окна: перенос по словам, только текст. */
QLabel *note_of(QWidget *parent, const QString &text);

/* FormContext — что окно правки знает: правимая цель (у новой пусто), основной эфир, серверы Twitch и своя картинка. */
struct FormContext {
	const local::StoredTarget *current;
	local::MainKind main;
	std::vector<stream::ServerItem> servers;
	PictureLine picture;
};

/*
 * ask_form — окно правки цели «overlay.uz · Мультистрим и вертикаль»; ложь — стример отменил или OBS закрыла окно.
 *
 * Заметки:
 * - Ключ вводится полем пароля и очищается сразу после чтения; своя картинка — галочкой у YouTube 16:9.
 * - Форма живёт в куче: на выходе и при смене коллекции OBS удаляет её вместе с `parent`, пока крутится её `exec`.
 * - Правда — значит жив и `parent`: форма — его ребёнок. После лжи его трогать нельзя.
 */
bool ask_form(QWidget *parent, const FormContext &context, local::TargetForm &form);

} // namespace overlay
