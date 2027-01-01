/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "sha256.hpp"

#include <string>

#include "testing.hpp"

OVERLAY_TEST(TheEmptyTextHashesAsFipsSays)
{
	CHECK(overlay::sha256_hex("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
}

OVERLAY_TEST(ShortTextHashesAsFipsSays)
{
	CHECK(overlay::sha256_hex("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
}

OVERLAY_TEST(TextThatNeedsASecondPaddingBlockHashesAsFipsSays)
{
	std::string text = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";

	CHECK(overlay::sha256_hex(text) == "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
}

OVERLAY_TEST(AMillionLettersHashAsFipsSays)
{
	std::string text(1000000, 'a');

	CHECK(overlay::sha256_hex(text) == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
}

OVERLAY_TEST(ExactlyOneBlockHashesAsKnown)
{
	std::string text(64, 'a');

	CHECK(overlay::sha256_hex(text) == "ffe054fe7ae0cb6dc65c3af9b61d5209f439851db43d0ba5997337df154668eb");
}
