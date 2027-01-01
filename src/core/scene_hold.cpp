/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "scene_hold.hpp"

namespace overlay::hold {

Step Plan::take(Moment moment)
{
	switch (moment) {
	case Moment::Loaded:
		loaded = true;

		return Step::Nothing;
	case Moment::Clearing:
		return loaded && !exiting ? Step::Take : Step::Nothing;
	case Moment::Cleared:
		return Step::GiveBack;
	case Moment::Exiting:
		exiting = true;

		return Step::GiveBack;
	case Moment::Other:
		break;
	}

	return Step::Nothing;
}

} // namespace overlay::hold
