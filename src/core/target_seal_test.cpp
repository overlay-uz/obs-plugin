/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "target_seal.hpp"

#include "sha256.hpp"
#include "testing.hpp"

namespace {

const char *const URL = "rtmps://a.rtmps.youtube.com:443/live2";

/* target_of — что скрепляет отпечаток: адрес, ключ и холст. */
overlay::target_seal::PrintOf target_of(const std::string &url, const std::string &key,
					const std::string &canvas = "main")
{
	overlay::target_seal::PrintOf target;

	target.url = url;
	target.key = key;
	target.canvas = canvas;

	return target;
}

/* sealed — отпечаток под секретом `secret`. */
std::string sealed(const std::string &url, const std::string &key, const std::string &canvas = "main")
{
	return overlay::target_seal::fingerprint("secret", target_of(url, key, canvas));
}

std::string print_of(int number)
{
	return sealed(URL, "key-" + std::to_string(number));
}

} // namespace

OVERLAY_TEST(FingerprintIsTheHmacOfTheUrlKeyAndCanvasUnderTheSecret)
{
	std::string expected = overlay::hex(overlay::hmac_sha256("secret", std::string(URL) + "\nabcd-1234\nmain"));

	std::string print = sealed(URL, "abcd-1234");

	CHECK(print == expected);
	CHECK(print.size() == 64);
}

OVERLAY_TEST(FingerprintChangesWithTheKeyTheUrlAndTheSecret)
{
	std::string print = sealed(URL, "key");

	CHECK(print != sealed(URL, "key2"));
	CHECK(print != sealed("rtmp://live.example/app", "key"));
	CHECK(print != overlay::target_seal::fingerprint("other", target_of(URL, "key")));
}

OVERLAY_TEST(FingerprintChangesWithTheCanvas)
{
	CHECK(sealed(URL, "key", "main") != sealed(URL, "key", "vertical"));
}

OVERLAY_TEST(FingerprintKeepsTheUrlAndKeyApartByTheNewline)
{
	std::string joined = sealed("rtmp://a/b", "ckey");

	CHECK(joined != sealed("rtmp://a/bc", "key"));
}

OVERLAY_TEST(PrintsKnowOnlyWhatWasAdded)
{
	overlay::target_seal::Prints prints;

	prints.add(print_of(1));

	CHECK(prints.has(print_of(1)));
	CHECK(!prints.has(print_of(2)));
	CHECK(!prints.has(print_of(1).substr(0, 63)));
	CHECK(!prints.has(""));
}

OVERLAY_TEST(PrintsDropTheOldestPastEight)
{
	overlay::target_seal::Prints prints;

	for (int i = 1; i <= 9; i++) {
		prints.add(print_of(i));
	}

	CHECK(prints.list().size() == 8);
	CHECK(!prints.has(print_of(1)));
	CHECK(prints.has(print_of(2)));
	CHECK(prints.has(print_of(9)));
}

OVERLAY_TEST(PrintsMoveAKnownPrintToTheNewestWithoutACopy)
{
	overlay::target_seal::Prints prints;

	for (int i = 1; i <= 8; i++) {
		prints.add(print_of(i));
	}

	prints.add(print_of(1));
	prints.add(print_of(9));

	CHECK(prints.list().size() == 8);
	CHECK(prints.has(print_of(1)));
	CHECK(!prints.has(print_of(2)));
}

OVERLAY_TEST(PrintsReadFromTheFileSkipWhatIsNotAPrint)
{
	overlay::target_seal::Prints prints({print_of(1), "not-a-print", std::string(64, 'Z')});

	CHECK(prints.list().size() == 1);
	CHECK(prints.has(print_of(1)));
}

OVERLAY_TEST(SameTextComparesWholeStrings)
{
	CHECK(overlay::target_seal::same_text("abc", "abc"));
	CHECK(!overlay::target_seal::same_text("abc", "abd"));
	CHECK(!overlay::target_seal::same_text("abc", "abcd"));
	CHECK(!overlay::target_seal::same_text("", "a"));
}

OVERLAY_TEST(PrintsForgetOneOrAll)
{
	overlay::target_seal::Prints prints;

	prints.add(print_of(1));
	prints.add(print_of(2));

	CHECK(prints.remove(print_of(1)));
	CHECK(!prints.remove(print_of(1)));
	CHECK(!prints.has(print_of(1)));
	CHECK(prints.has(print_of(2)));

	prints.clear();

	CHECK(prints.list().empty());
}
