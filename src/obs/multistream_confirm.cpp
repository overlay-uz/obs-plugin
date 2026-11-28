/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "multistream.hpp"

#include <QCoreApplication>

#include "../core/frame.hpp"
#include "confirm_dialog.hpp"

namespace overlay {

namespace {

const int PROCESSING_FAILED = 702; // obs-websocket: RequestProcessingFailed

Answer done(const std::string &data)
{
	Answer answer;

	answer.ready = true;
	answer.code = SUCCESS_CODE;
	answer.data = data;

	return answer;
}

Answer failure(int code, const char *comment)
{
	Answer answer;

	answer.ready = true;
	answer.code = code;
	answer.comment = comment;

	return answer;
}

} // namespace

/*
 * confirm — окно «Разрешить?» для новой цели; уже разрешённая отвечает событием сразу.
 *
 * Заметки:
 * - Ключ нужен только для отпечатка: окно получает хост и последние 4 знака, а итог — событие
 *   `OverlayMultistreamConfirmed`, ответ запроса не ждёт нажатия.
 */
Answer Multistream::confirm(const stream::Target &target)
{
	if (asking.exchange(true)) {
		return failure(stream::ASKING_ALREADY, "a confirmation window is open already");
	}

	std::string print = keys.fingerprint(stream::print_of(target));
	std::string id = target.id;

	if (print.empty()) {
		asking = false;

		return failure(PROCESSING_FAILED, "no install secret");
	}

	if (keys.allowed(print)) {
		asking = false;
		options.event(stream::CONFIRMED_EVENT, multistream::confirmed_data(id, true));

		return done("{\"asked\":true}");
	}

	ConfirmView view;

	view.name = stream::shown_name(target);
	view.host = stream::host_of(target.url);
	view.hint = stream::key_hint(target.key);
	view.vertical = target.canvas == stream::Canvas::Vertical;

	std::shared_ptr<std::atomic<bool>> living = alive;

	QMetaObject::invokeMethod(
		qApp,
		[this, view, print, id, living] {
			if (!*living) {
				return;
			}

			ask_confirm(view, [this, print, id, living](bool allowed) {
				if (!*living) {
					return;
				}

				if (allowed) {
					keys.allow(print);
				}

				asking = false;
				options.event(stream::CONFIRMED_EVENT, multistream::confirmed_data(id, allowed));
			});
		},
		Qt::QueuedConnection);

	return done("{\"asked\":true}");
}

/* forget — `OverlayMultistreamForget`: цель удалена или сменила ключ; идущая цель не гаснет, её гасит `Stop`. */
Answer Multistream::forget(const stream::Target &target)
{
	bool found = keys.forget(keys.fingerprint(stream::print_of(target)));

	return done(found ? "{\"forgotten\":true}" : "{\"forgotten\":false}");
}

} // namespace overlay
