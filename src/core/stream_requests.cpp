/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "stream_requests.hpp"

#include <algorithm>

#include "frame.hpp"

namespace overlay::stream {

namespace {

Answer refused(const std::string &comment)
{
	Answer answer;

	answer.ready = true;
	answer.code = LIMIT_CODE;
	answer.comment = comment;

	return answer;
}

} // namespace

const std::vector<std::string> &request_names()
{
	static const std::vector<std::string> names = {CONFIRM_REQUEST, START_REQUEST, STOP_REQUEST, FORGET_REQUEST};

	return names;
}

bool is_stream_request(const std::string &type)
{
	const std::vector<std::string> &names = request_names();

	return std::find(names.begin(), names.end(), type) != names.end();
}

Answer handle_request(const StreamRequest &request, const StreamHandlers &handlers)
{
	if (request.type == CONFIRM_REQUEST) {
		Confirm confirm = parse_confirm(request.data);

		return confirm.refusal.empty() ? handlers.confirm(confirm.target) : refused(confirm.refusal);
	}

	if (request.type == START_REQUEST) {
		Start start = parse_start(request.data);

		return start.refusal.empty() ? handlers.start(start.targets) : refused(start.refusal);
	}

	if (request.type == FORGET_REQUEST) {
		Confirm forget = parse_forget(request.data);

		return forget.refusal.empty() ? handlers.forget(forget.target) : refused(forget.refusal);
	}

	Stop stop = parse_stop(request.data);

	return stop.refusal.empty() ? handlers.stop(stop) : refused(stop.refusal);
}

} // namespace overlay::stream
