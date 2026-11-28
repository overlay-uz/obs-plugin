/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "cue_monitor.hpp"

namespace overlay::cue {

MonitorCall pick_monitor(const void *enabled_symbol)
{
	return enabled_symbol == nullptr ? MonitorCall::Type : MonitorCall::Enabled;
}

} // namespace overlay::cue
