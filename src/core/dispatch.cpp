/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "dispatch.hpp"

#include "frame.hpp"
#include "limits.hpp"
#include "overlay.hpp"
#include "whitelist.hpp"

namespace overlay {

namespace {

/* refuse — отказ плагина: ответ с кодом и словами, без данных. */
Handled refuse(const Request &request, int code, const std::string &comment)
{
	Status status;

	status.code = code;
	status.comment = comment;

	Handled handled;

	handled.reply = response_frame(request.id, status, "");
	handled.type = request.type;
	handled.code = code;
	handled.refused = true;

	return handled;
}

/* answered — ответ obs-websocket или своего запроса → кадр. */
Handled answered(const Request &request, const Answer &answer, const std::string &data)
{
	if (!answer.ready) {
		return refuse(request, NOT_READY_CODE, "obs-websocket is missing or OBS is still loading");
	}

	Status status;

	status.result = answer.code == SUCCESS_CODE;
	status.code = answer.code;
	status.comment = answer.comment;

	Handled handled;

	handled.reply = response_frame(request.id, status, data);
	handled.type = request.type;
	handled.code = answer.code;
	handled.refused = answer.code == LIMIT_CODE;

	return handled;
}

/* run_own — свой запрос плагина: лимит до, затем сам плагин. */
Handled run_own(const Request &request, const Handlers &handlers)
{
	if (handlers.limits != nullptr) {
		std::string refusal = handlers.limits->before(request, Clock::now());

		if (!refusal.empty()) {
			return refuse(request, LIMIT_CODE, refusal);
		}
	}

	Answer answer = handlers.own(request.type, request.data);

	return answered(request, answer, answer.data);
}

/* run_whitelisted — запрос из белого списка: лимит до, OBS, лимит после. */
Handled run_whitelisted(const Request &request, const Handlers &handlers)
{
	if (handlers.limits != nullptr) {
		std::string refusal = handlers.limits->before(request, Clock::now());

		if (!refusal.empty()) {
			return refuse(request, LIMIT_CODE, refusal);
		}
	}

	Answer answer = handlers.run(request.type, request.data);

	if (handlers.limits == nullptr || !answer.ready || answer.code != SUCCESS_CODE) {
		return answered(request, answer, answer.data);
	}

	Cut cut = handlers.limits->after(request.type, answer.data);

	if (!cut.refusal.empty()) {
		return refuse(request, LIMIT_CODE, cut.refusal);
	}

	return answered(request, answer, cut.data);
}

} // namespace

std::string frame_type(const std::string &text)
{
	return parse_request(text).request.type;
}

Handled handle_frame(const std::string &text, const Handlers &handlers)
{
	Parsed parsed = parse_request(text);

	if (!parsed.error.empty() && parsed.request.id.empty()) {
		Handled dropped;

		dropped.code = BAD_FRAME_CODE;

		return dropped;
	}

	if (!parsed.error.empty()) {
		return refuse(parsed.request, BAD_FRAME_CODE, parsed.error);
	}

	if (is_own(parsed.request.type) && handlers.own) {
		return run_own(parsed.request, handlers);
	}

	if (!is_allowed(parsed.request.type)) {
		return refuse(parsed.request, REFUSED_CODE, "request is not on the plugin's whitelist");
	}

	return run_whitelisted(parsed.request, handlers);
}

std::string printable(const std::string &text, size_t limit)
{
	std::string shown = text.substr(0, limit);

	for (char &symbol : shown) {
		unsigned char code = static_cast<unsigned char>(symbol);

		if (code < 0x20 || code == 0x7f || code >= 0x80) {
			symbol = '?';
		}
	}

	return shown;
}

} // namespace overlay
