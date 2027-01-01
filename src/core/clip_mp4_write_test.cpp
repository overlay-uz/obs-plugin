/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "clip_mp4_write.hpp"

#include "clip_mp4_kit.hpp"
#include "testing.hpp"

namespace {

using namespace overlay::clip::mp4;

/* plan_with — клип из одного кадра, данных в нём `bytes`: сами данные заголовкам не нужны. */
Plan plan_with(const Track &track, uint64_t bytes)
{
	Plan plan;
	Part part;

	part.track = &track;
	part.samples = {Sample()};
	part.length = 100;
	part.chunks = {{1, bytes - 10}};
	plan.scale = 10'000;
	plan.bytes = bytes;
	plan.parts.push_back(part);

	return plan;
}

const std::string STBL = "moov/trak/mdia/minf/stbl/";

} // namespace

OVERLAY_TEST(AClipOverFourGigabytesHasWideOffsetsAndAWideMediaBox)
{
	const uint64_t bytes = 0x1'2345'6789;
	Track track;

	track.kind = "vide";
	track.scale = 10'000;
	track.look = std::string(60, '\0');
	track.language = std::string(2, '\0');

	std::string heads = heads_of(plan_with(track, bytes), box("ftyp", "isom"));
	size_t media = heads.size() - 16;
	size_t offsets = overlay::clip_kit::box_at(heads, STBL + "co64").at;

	CHECK(offsets > 0);
	CHECK(overlay::clip_kit::box_at(heads, STBL + "stco").size == 0);
	CHECK(number_at(heads, media, 4) == 1 && heads.substr(media + 4, 4) == "mdat");
	CHECK(number_at(heads, media + 8, 8) == bytes + 16);
	CHECK(number_at(heads, offsets + 16, 8) == heads.size() + bytes - 10);
}

OVERLAY_TEST(AnOrdinaryClipHasNarrowOffsetsThatPointAtItsData)
{
	Track track;

	track.kind = "vide";
	track.scale = 10'000;
	track.look = std::string(60, '\0');
	track.language = std::string(2, '\0');

	std::string heads = heads_of(plan_with(track, 5000), box("ftyp", "isom"));
	size_t offsets = overlay::clip_kit::box_at(heads, STBL + "stco").at;

	CHECK(number_at(heads, heads.size() - 8, 4) == 5008);
	CHECK(number_at(heads, offsets + 16, 4) == heads.size() + 4990);
}
