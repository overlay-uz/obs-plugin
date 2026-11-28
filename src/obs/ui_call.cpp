/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "ui_call.hpp"

#include <atomic>
#include <future>
#include <memory>

#include <QCoreApplication>
#include <QThread>

#include "../core/call_ticket.hpp"

namespace overlay {

namespace {

const int PROCESSING_FAILED = 702;                                     // obs-websocket: RequestProcessingFailed
const std::chrono::milliseconds SLICE = std::chrono::milliseconds(50); // как часто ждущий смотрит на выход OBS

std::atomic<bool> closed{false};

Answer late(const char *comment)
{
	Answer answer;

	answer.ready = true;
	answer.code = PROCESSING_FAILED;
	answer.comment = comment;

	return answer;
}

} // namespace

Answer ui_call(std::function<Answer()> work, std::chrono::milliseconds wait)
{
	if (QThread::currentThread() == qApp->thread()) {
		return work();
	}

	if (closed) {
		return late("OBS is exiting");
	}

	std::shared_ptr<std::promise<Answer>> promise = std::make_shared<std::promise<Answer>>();
	std::shared_ptr<CallTicket> ticket = std::make_shared<CallTicket>();
	std::future<Answer> future = promise->get_future();

	QMetaObject::invokeMethod(
		qApp,
		[promise, ticket, work] {
			if (ticket->begin()) {
				promise->set_value(work());
			}
		},
		Qt::QueuedConnection);

	std::chrono::steady_clock::time_point until = std::chrono::steady_clock::now() + wait;

	while (future.wait_for(SLICE) != std::future_status::ready) {
		bool give_up = closed || std::chrono::steady_clock::now() >= until;

		if (give_up && ticket->cancel()) {
			return late(closed ? "OBS is exiting" : "the OBS interface did not answer in time");
		}
	}

	return future.get();
}

void ui_close()
{
	closed = true;
}

} // namespace overlay
