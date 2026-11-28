/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "vertical_requests.hpp"

#include <algorithm>

#include "frame.hpp"

namespace overlay::vertical {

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
	static const std::vector<std::string> names = {SETUP_REQUEST, DUAL_FORMAT_REQUEST};

	return names;
}

bool is_vertical_request(const std::string &type)
{
	const std::vector<std::string> &names = request_names();

	return std::find(names.begin(), names.end(), type) != names.end();
}

Answer handle_request(const VerticalRequest &request, const VerticalHandlers &handlers)
{
	if (request.type == SETUP_REQUEST) {
		SetupParsed parsed = parse_setup(request.data, request.origin);

		return parsed.refusal.empty() ? handlers.setup(parsed.setup) : refused(parsed.refusal);
	}

	DualParsed parsed = parse_dual(request.data);

	return parsed.refusal.empty() ? handlers.dual_format(parsed.on) : refused(parsed.refusal);
}

} // namespace overlay::vertical
