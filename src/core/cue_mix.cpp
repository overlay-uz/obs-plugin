/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "cue_mix.hpp"

#include <algorithm>

namespace overlay::cue {

namespace {

const uint64_t NS_PER_SECOND = 1000000000ULL;

} // namespace

void Mixer::start(std::shared_ptr<const std::vector<float>> samples, float volume)
{
	if (samples == nullptr || samples->empty() || volume <= 0.0F) {
		return;
	}

	if (voices.size() >= VOICE_LIMIT) {
		voices.erase(voices.begin());
	}

	Voice voice;

	voice.samples = std::move(samples);
	voice.volume = std::min(volume, 1.0F);
	voices.push_back(std::move(voice));
}

bool Mixer::idle() const
{
	return voices.empty();
}

std::vector<float> Mixer::next(size_t frames)
{
	std::vector<float> mix(frames, 0.0F);

	for (Voice &voice : voices) {
		size_t left = voice.samples->size() - voice.at;
		size_t taken = std::min(frames, left);

		for (size_t i = 0; i < taken; i++) {
			mix[i] += (*voice.samples)[voice.at + i] * voice.volume;
		}

		voice.at += taken;
	}

	voices.erase(std::remove_if(voices.begin(), voices.end(),
				    [](const Voice &voice) { return voice.at >= voice.samples->size(); }),
		     voices.end());

	for (float &sample : mix) {
		sample = std::clamp(sample, -1.0F, 1.0F);
	}

	return mix;
}

Pace::Pace(int given_rate) : rate(given_rate) {}

void Pace::begin(Clock::time_point now)
{
	start = now;
	frames_sent = 0;
}

size_t Pace::due(Clock::time_point now) const
{
	auto ahead = std::chrono::duration_cast<std::chrono::nanoseconds>(now - start + LEAD).count();
	auto owed = static_cast<uint64_t>(std::max<long long>(ahead, 0)) * static_cast<uint64_t>(rate) / NS_PER_SECOND;

	return owed > frames_sent ? static_cast<size_t>(owed - frames_sent) : 0;
}

void Pace::sent(size_t frames)
{
	frames_sent += frames;
}

uint64_t Pace::offset_ns() const
{
	return frames_sent * NS_PER_SECOND / static_cast<uint64_t>(rate);
}

} // namespace overlay::cue
