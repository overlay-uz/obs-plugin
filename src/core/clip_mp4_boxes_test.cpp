/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "clip_mp4_boxes.hpp"

#include "testing.hpp"

using namespace overlay::clip::mp4;

OVERLAY_TEST(ANumberPastTheEndOfItsBytesIsZero)
{
	CHECK(number_at("\x01\x02\x03\x04", 0, 4) == 0x01020304);
	CHECK(number_at("\x01\x02\x03\x04", 1, 4) == 0);
	CHECK(number_at("\x01\x02\x03\x04", 9, 1) == 0);
}

OVERLAY_TEST(AWideBoxHeadCarriesItsSizeInEightBytes)
{
	std::string head = number(1) + "mdat" + number(0x1'2000'0000, 8);
	std::optional<BoxHead> wide = read_head(head, 0x2'0000'0000);

	CHECK(wide.has_value() && wide->size == 0x1'2000'0000 && wide->head == 16 && wide->name == "mdat");
	CHECK(!read_head(head, 0x1'1FFF'FFFF).has_value());
	CHECK(!read_head(number(1) + "mdat" + number(15, 8), 100).has_value());
}

OVERLAY_TEST(BoxesFillTheirParentExactly)
{
	std::string two = box("free", "abc") + box("mvhd", "");
	std::optional<Boxes> boxes = split(two);

	CHECK(boxes.has_value() && boxes->size() == 2 && (*boxes)[0].body == "abc" && (*boxes)[1].name == "mvhd");
	CHECK(!split(two + std::string(7, '\0')).has_value());
	CHECK(!split(two.substr(0, two.size() - 1)).has_value());
	CHECK(split("").has_value());
}
