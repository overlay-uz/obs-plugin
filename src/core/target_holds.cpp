/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "target_holds.hpp"

namespace overlay {

void put_holds(const local::StoredTarget &target, const HoldFacts &facts, local::Live &live)
{
	live.main_stream = local::is_main_target(target, facts.main);
	live.unlinked = missing_link(target.platform, target.url, facts.links).has_value();
	live.locked = !tier_allows(facts.flags, stream::counted_platform(target.platform, target.url));
}

Hold start_hold(const local::StoredTarget &target, const HoldFacts &facts, StartWay way)
{
	local::Live holds;

	put_holds(target, facts, holds);

	if (holds.main_stream) {
		return Hold::MainStream;
	}

	if (holds.unlinked) {
		return Hold::Unlinked;
	}

	return holds.locked && way == StartWay::OnAir ? Hold::Tier : Hold::None;
}

const char *hold_word(Hold hold)
{
	switch (hold) {
	case Hold::Unlinked:
		return "its platform is not linked";
	case Hold::Tier:
		return "its platform is outside the room's plan";
	case Hold::None:
	case Hold::MainStream:
		break;
	}

	return "";
}

SaveAnswer save_answer(const local::TargetForm &form, const HoldFacts &facts)
{
	SaveAnswer answer;
	stream::Platform counted = stream::counted_platform(form.platform, form.url);

	if (!form.enabled) {
		return answer;
	}

	if (missing_link(form.platform, form.url, facts.links).has_value()) {
		answer.refusal = "Targets.NeedsLink";
	} else if (!tier_allows(facts.flags, counted)) {
		answer.note = "Targets.InPro";
	}

	return answer;
}

} // namespace overlay
