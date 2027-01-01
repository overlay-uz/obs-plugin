/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "clip_mp4_tables.hpp"

#include "testing.hpp"

/* Таблицы целиком и их ложь проверяют `clip_mp4_test.cpp` и `clip_mp4_lies_test.cpp`; здесь — края одной таблицы. */

namespace {

using namespace overlay::clip::mp4;

/* tables_with — три кадра по 10 байтов в двух кусках: 2 и 1. */
std::string tables_with(const std::string &chunk_runs)
{
	return box("stsz", number(0) + number(10) + number(3)) +
	       box("stts", number(0) + number(1) + number(3) + number(512)) + box("stsc", number(0) + chunk_runs) +
	       box("stco", number(0) + number(2) + number(100) + number(200));
}

} // namespace

OVERLAY_TEST(ARunOfChunksLastsUntilTheNextOne)
{
	std::string bytes =
		tables_with(number(2) + number(1) + number(2) + number(1) + number(2) + number(1) + number(1));
	std::optional<Samples> samples = read_samples(*split(bytes), 210);

	CHECK(samples.has_value() && samples->size() == 3);
	CHECK(samples.has_value() && (*samples)[1].offset == 110 && (*samples)[2].offset == 200);
	CHECK(samples.has_value() && (*samples)[2].dts == 1024 && (*samples)[2].key);
}

OVERLAY_TEST(ASampleMayEndAtTheLastByteOfTheFileAndNotPastIt)
{
	std::string bytes =
		tables_with(number(2) + number(1) + number(2) + number(1) + number(2) + number(1) + number(1));

	CHECK(read_samples(*split(bytes), 210).has_value());
	CHECK(!read_samples(*split(bytes), 209).has_value());
}

OVERLAY_TEST(ChunksThatHoldFewerOrMoreSamplesThanTheTrackAreRefused)
{
	std::string fewer = tables_with(number(1) + number(1) + number(1) + number(1));
	std::string more = tables_with(number(1) + number(1) + number(2) + number(1));

	CHECK(!read_samples(*split(fewer), 1000).has_value());
	CHECK(!read_samples(*split(more), 1000).has_value());
}
