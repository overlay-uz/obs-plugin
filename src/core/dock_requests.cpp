/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "dock_requests.hpp"

#include <algorithm>

#include "frame.hpp"

namespace overlay::dock {

namespace {

const char *const VIEW_REQUEST = "OverlayDockView";
const char *const ACK_REQUEST = "OverlayDockAck";
const char *const CUE_REQUEST = "OverlayDockCue";

Answer answer_of(int code, const std::string &comment)
{
	Answer answer;

	answer.ready = true;
	answer.code = code;
	answer.comment = comment;
	answer.data = code == SUCCESS_CODE ? "{}" : "";

	return answer;
}

Answer run_view(const std::string &data, const DockHandlers &handlers)
{
	ViewRead read = parse_view(data);

	if (!read.problem.empty()) {
		return answer_of(LIMIT_CODE, read.problem);
	}

	handlers.view(read.view);

	return answer_of(SUCCESS_CODE, "");
}

Answer run_ack(const std::string &data, const DockHandlers &handlers)
{
	std::optional<Ack> ack = parse_ack(data);

	if (!ack.has_value()) {
		return answer_of(LIMIT_CODE, "the ack has no once or ok");
	}

	handlers.ack(*ack);

	return answer_of(SUCCESS_CODE, "");
}

Answer run_cue(const std::string &data, const DockHandlers &handlers)
{
	std::optional<Cue> cue = parse_cue(data);

	if (!cue.has_value()) {
		return answer_of(LIMIT_CODE, "the cue is not a dock cue");
	}

	handlers.cue(*cue);

	return answer_of(SUCCESS_CODE, "");
}

} // namespace

const std::vector<std::string> &request_names()
{
	static const std::vector<std::string> names = {VIEW_REQUEST, ACK_REQUEST, CUE_REQUEST};

	return names;
}

bool is_dock_request(const std::string &type)
{
	const std::vector<std::string> &names = request_names();

	return std::find(names.begin(), names.end(), type) != names.end();
}

Answer handle_request(const DockRequest &request, const DockHandlers &handlers)
{
	if (request.type == VIEW_REQUEST) {
		return run_view(request.data, handlers);
	}

	if (request.type == ACK_REQUEST) {
		return run_ack(request.data, handlers);
	}

	return run_cue(request.data, handlers);
}

} // namespace overlay::dock
