/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "ready_gate.hpp"

#include "youtube_canvas.hpp"

namespace overlay::frontend {

void ReadyGate::take(Moment moment)
{
	if (moment == Moment::Loaded) {
		loaded = true;
	}

	if (moment == Moment::Exiting) {
		exiting = true;
	}
}

bool ReadyGate::open() const
{
	return loaded && !exiting;
}

MainEncoder main_encoder(const ReadyGate &gate, const EncoderAsk &ask)
{
	std::string id = gate.ask<std::string>(ask.output, "");

	if (!id.empty()) {
		return youtube::is_hardware(id) ? MainEncoder::Hardware : MainEncoder::Software;
	}

	std::string word = ask.profile ? ask.profile() : "";

	if (word.empty()) {
		return MainEncoder::Unknown;
	}

	return youtube::is_hardware_setting(word) ? MainEncoder::Hardware : MainEncoder::Software;
}

bool picture_allowed(const ReadyGate &gate, MainEncoder encoder)
{
	return gate.open() && encoder == MainEncoder::Hardware;
}

} // namespace overlay::frontend
