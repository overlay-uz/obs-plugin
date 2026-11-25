/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "cue_mix.hpp"

#include "testing.hpp"

namespace {

using Samples = std::shared_ptr<const std::vector<float>>;

Samples flat(size_t count, float level)
{
	return std::make_shared<const std::vector<float>>(count, level);
}

} // namespace

OVERLAY_TEST(CuePlaysAtItsVolumeAndLeavesWhenDone)
{
	overlay::cue::Mixer mixer;

	mixer.start(flat(3, 0.8F), 0.5F);

	std::vector<float> first = mixer.next(2);
	std::vector<float> second = mixer.next(2);

	CHECK(first[0] == 0.4F && first[1] == 0.4F);
	CHECK(second[0] == 0.4F && second[1] == 0.0F);
	CHECK(mixer.idle());
}

OVERLAY_TEST(SecondCueLaysOverTheFirst)
{
	overlay::cue::Mixer mixer;

	mixer.start(flat(4, 0.25F), 1.0F);
	mixer.next(2);
	mixer.start(flat(4, 0.25F), 1.0F);

	std::vector<float> mix = mixer.next(4);

	CHECK(mix[0] == 0.5F && mix[1] == 0.5F);
	CHECK(mix[2] == 0.25F && mix[3] == 0.25F);
}

OVERLAY_TEST(LoudSumIsClampedToFullScale)
{
	overlay::cue::Mixer mixer;

	mixer.start(flat(1, 0.9F), 1.0F);
	mixer.start(flat(1, 0.9F), 1.0F);
	mixer.start(flat(1, -0.9F), 1.0F);
	mixer.start(flat(1, -0.9F), 1.0F);
	mixer.start(flat(1, -0.9F), 1.0F);

	CHECK(mixer.next(1)[0] == -1.0F);
}

OVERLAY_TEST(FifthCuePushesOutTheOldest)
{
	overlay::cue::Mixer mixer;

	mixer.start(flat(1, 0.5F), 1.0F);

	for (int i = 0; i < 4; i++) {
		mixer.start(flat(1, 0.1F), 1.0F);
	}

	float sample = mixer.next(1)[0];

	CHECK(sample > 0.39F && sample < 0.41F);
}

OVERLAY_TEST(SilentOrEmptyCueNeverStarts)
{
	overlay::cue::Mixer mixer;

	mixer.start(flat(4, 0.5F), 0.0F);
	mixer.start(flat(0, 0.5F), 1.0F);
	mixer.start(nullptr, 1.0F);

	CHECK(mixer.idle());
}

OVERLAY_TEST(PaceKeepsOnlyTheLeadAhead)
{
	overlay::cue::Pace pace(48000);
	overlay::Clock::time_point start;

	pace.begin(start);

	CHECK(pace.due(start) == 2880);

	pace.sent(2880);

	CHECK(pace.due(start) == 0);
	CHECK(pace.due(start + overlay::Milliseconds(10)) == 480);
	CHECK(pace.offset_ns() == 60000000ULL);
}

OVERLAY_TEST(PaceStartsAgainAfterSilence)
{
	overlay::cue::Pace pace(48000);
	overlay::Clock::time_point start;

	pace.begin(start);
	pace.sent(2880);
	pace.begin(start + overlay::Milliseconds(5000));

	CHECK(pace.due(start + overlay::Milliseconds(5000)) == 2880);
	CHECK(pace.offset_ns() == 0);
}
