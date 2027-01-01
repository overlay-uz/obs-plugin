/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "clip_mp4_plan.hpp"

#include "testing.hpp"

namespace {

using namespace overlay::clip::mp4;

/* movie_with — шесть кадров по 1000 тактов при 10 000 в секунду, ключевые 0 и 3, показ сдвинут на `shift`. */
Movie movie_with(long long shift)
{
	Movie movie;

	movie.video.kind = "vide";
	movie.video.scale = 10'000;
	movie.video.end = 6000 + shift;

	for (int i = 0; i < 6; i++) {
		Sample sample;

		sample.dts = i * 1000;
		sample.shift = shift;
		sample.duration = 1000;
		sample.size = 10;
		sample.offset = 100 + uint64_t(i) * 10;
		sample.key = i % 3 == 0;
		movie.video.samples.push_back(sample);
	}

	return movie;
}

} // namespace

OVERLAY_TEST(APictureShownBeforeItsDecodingIsRaisedToZero)
{
	Plan plan = plan_of(movie_with(-200), {350, 200});

	CHECK(plan.reason.empty() && plan.parts.size() == 1);

	if (plan.parts.size() == 1) {
		CHECK(plan.parts[0].media == 0);
		CHECK(plan.parts[0].samples.size() == 3);
		CHECK(plan.parts[0].samples[0].shift == 0 && plan.parts[0].samples[0].dts == 3000);
	}
}

OVERLAY_TEST(NeighbouringSamplesAreCopiedInOnePiece)
{
	Movie movie = movie_with(0);
	Plan whole = plan_of(movie, {0, 600});

	movie.video.samples[4].offset += 5;
	movie.video.samples[5].offset += 5;

	Plan torn = plan_of(movie, {0, 600});

	CHECK(whole.ranges.size() == 1 && whole.ranges[0].offset == 100 && whole.ranges[0].size == 60);
	CHECK(torn.ranges.size() == 2 && torn.ranges[1].offset == 145 && torn.bytes == 60);
}

OVERLAY_TEST(ARawWhoseFirstFrameIsNotAKeyframeIsRefusedBeforeItsFirstKeyframe)
{
	Movie movie = movie_with(0);

	movie.video.samples[0].key = false;

	CHECK(plan_of(movie, {200, 300}).reason == "format");
	CHECK(plan_of(movie, {300, 300}).reason.empty());
}

OVERLAY_TEST(ACoarseClockOfThePictureGetsAFinerMovie)
{
	Movie movie = movie_with(0);

	movie.video.scale = 30;
	movie.video.end = 6;

	for (size_t i = 0; i < 6; i++) {
		movie.video.samples[i].dts = (long long)i;
		movie.video.samples[i].duration = 1;
	}

	Plan plan = plan_of(movie, {0, 1000});

	CHECK(plan.scale == 10'020);
	CHECK(plan.ms == 200);
	CHECK(plan.parts.size() == 1 && plan.parts[0].length == 2004);
}
