/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "sha256.hpp"

#include "testing.hpp"

namespace {

std::string bytes_of_hex(const std::string &text)
{
	std::string bytes;

	for (size_t i = 0; i + 1 < text.size(); i += 2) {
		bytes.push_back(static_cast<char>(std::stoi(text.substr(i, 2), nullptr, 16)));
	}

	return bytes;
}

} // namespace

OVERLAY_TEST(Sha256MatchesTheNistVectorOfAbc)
{
	std::string digest = overlay::hex(overlay::sha256("abc"));

	CHECK(digest == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
}

OVERLAY_TEST(Sha256MatchesTheNistVectorOfAnEmptyMessage)
{
	std::string digest = overlay::hex(overlay::sha256(""));

	CHECK(digest == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
}

OVERLAY_TEST(Sha256MatchesTheNistVectorOfTwoBlocks)
{
	std::string message = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";

	std::string digest = overlay::hex(overlay::sha256(message));

	CHECK(digest == "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
}

OVERLAY_TEST(Sha256MatchesTheNistVectorOfAMillionLetters)
{
	std::string message(1000000, 'a');

	std::string digest = overlay::hex(overlay::sha256(message));

	CHECK(digest == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
}

OVERLAY_TEST(HmacMatchesRfc4231CaseOne)
{
	std::string key(20, '\x0b');

	std::string code = overlay::hex(overlay::hmac_sha256(key, "Hi There"));

	CHECK(code == "b0344c61d8db38535ca8afceaf0bf12b881dc200c9833da726e9376c2e32cff7");
}

OVERLAY_TEST(HmacMatchesRfc4231CaseTwo)
{
	std::string code = overlay::hex(overlay::hmac_sha256("Jefe", "what do ya want for nothing?"));

	CHECK(code == "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843");
}

OVERLAY_TEST(HmacMatchesRfc4231CaseThree)
{
	std::string key(20, '\xaa');
	std::string message(50, '\xdd');

	std::string code = overlay::hex(overlay::hmac_sha256(key, message));

	CHECK(code == "773ea91e36800e46854db8ebd09181a72959098b3ef8c122d9635514ced565fe");
}

OVERLAY_TEST(HmacMatchesRfc4231CaseFour)
{
	std::string key = bytes_of_hex("0102030405060708090a0b0c0d0e0f10111213141516171819");
	std::string message(50, '\xcd');

	std::string code = overlay::hex(overlay::hmac_sha256(key, message));

	CHECK(code == "82558a389a443c0ea4cc819899f2083a85f0faa3e578f8077a2e3ff46729665b");
}

OVERLAY_TEST(HmacMatchesRfc4231CaseSixWithALongKey)
{
	std::string key(131, '\xaa');

	std::string code =
		overlay::hex(overlay::hmac_sha256(key, "Test Using Larger Than Block-Size Key - Hash Key First"));

	CHECK(code == "60e431591ee0b67f0d8a26aacbf5b77f8e0bc6213728c5140546040f0ee37f54");
}

OVERLAY_TEST(HmacMatchesRfc4231CaseSevenWithALongKeyAndMessage)
{
	std::string key(131, '\xaa');
	std::string message = "This is a test using a larger than block-size key and a larger than block-size data. "
			      "The key needs to be hashed before being used by the HMAC algorithm.";

	std::string code = overlay::hex(overlay::hmac_sha256(key, message));

	CHECK(code == "9b09ffa71b942fcb27635fbcd5b0e944bfdc63644f0713938a7f51535c3a35e2");
}
