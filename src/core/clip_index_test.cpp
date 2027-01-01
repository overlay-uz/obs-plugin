/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "clip_index.hpp"

#include <string>

#include "testing.hpp"

/* `index.json` полки: что пишется, то и читается, а битый файл — пустая полка, не падение. */

namespace {

overlay::clip::Index sample()
{
	overlay::clip::Index index;

	index.raws = {{"tail-1766480000", 1766480000000, 119000, 88000000, true}, {"r-1", 1766479000000, 0, 0, false}};
	index.clips = {{"c-1", "D:/Видео/overlay.uz/ACE.mp4", 28000, 21000000, false},
		       {"c-0", "D:/old.mp4", 5000, 9, true}};

	return index;
}

bool is_empty(const std::string &text)
{
	overlay::clip::Index index = overlay::clip::parse_index(text);

	return index.raws.empty() && index.clips.empty();
}

} // namespace

OVERLAY_TEST(TheIndexReadsBackWhatItWrote)
{
	overlay::clip::Index read = overlay::clip::parse_index(overlay::clip::index_text(sample()));

	CHECK(read.raws.size() == 2);
	CHECK(read.clips.size() == 2);

	if (read.raws.size() != 2 || read.clips.size() != 2) {
		return;
	}

	CHECK(read.raws[0].id == "tail-1766480000");
	CHECK(read.raws[0].end_wall_ms == 1766480000000);
	CHECK(read.raws[0].ms == 119000);
	CHECK(read.raws[0].bytes == 88000000);
	CHECK(read.raws[0].ready);
	CHECK(!read.raws[1].ready);
	CHECK(read.clips[0].path == "D:/Видео/overlay.uz/ACE.mp4");
	CHECK(!read.clips[0].gone);
	CHECK(read.clips[1].gone);
}

OVERLAY_TEST(ABrokenIndexIsAnEmptyOne)
{
	std::string text = overlay::clip::index_text(sample());
	std::string bad_id = text;
	size_t at = bad_id.find("r-1");

	CHECK(at != std::string::npos);

	if (at != std::string::npos) {
		bad_id.replace(at, 3, "../");
	}

	CHECK(!is_empty(text));
	CHECK(is_empty(""));
	CHECK(is_empty("{"));
	CHECK(is_empty("[]"));
	CHECK(is_empty(text.substr(0, text.size() / 2)));
	CHECK(is_empty(R"({"raws":7,"clips":[]})"));
	CHECK(is_empty(R"({"raws":[{"id":"r-1"}],"clips":[]})"));
	CHECK(is_empty(bad_id));
}

OVERLAY_TEST(OnlyFilesOfOurPatternAreOurs)
{
	CHECK(overlay::clip::raw_file("tail-7") == "raw-tail-7.mp4");
	CHECK(overlay::clip::raw_id("raw-tail-7.mp4") == "tail-7");
	CHECK(overlay::clip::raw_id("raw-.mp4").empty());
	CHECK(overlay::clip::raw_id("raw-R.mp4").empty());
	CHECK(overlay::clip::raw_id("raw-1.mkv").empty());
	CHECK(overlay::clip::raw_id("my raw-1.mp4").empty());
	CHECK(overlay::clip::raw_id("raw-1.mp4.part").empty());
	CHECK(overlay::clip::raw_id("raw-" + std::string(41, 'a') + ".mp4").empty());
	CHECK(overlay::clip::raw_id("index.json").empty());
}
