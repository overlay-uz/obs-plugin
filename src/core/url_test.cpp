/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "url.hpp"

#include "testing.hpp"

namespace {

overlay::AppOrigin production()
{
	return overlay::app_origin("wss://app.overlay.uz/ws");
}

} // namespace

OVERLAY_TEST(OriginTakesTheServerHostAndAsksHttps)
{
	overlay::AppOrigin origin = production();

	CHECK(origin.host == "app.overlay.uz");
	CHECK(origin.secure);
}

OVERLAY_TEST(OriginOfAPlainSocketAllowsHttp)
{
	overlay::AppOrigin origin = overlay::app_origin("ws://127.0.0.1:5191/ws");

	CHECK(origin.host == "127.0.0.1");
	CHECK(!origin.secure);
	CHECK(overlay::is_ours("http://127.0.0.1:5180/dock?key=k", origin));
}

OVERLAY_TEST(OurPageIsRecognizedInAnyCaseOfItsHost)
{
	CHECK(overlay::is_ours("https://app.overlay.uz/dock?key=k", production()));
	CHECK(overlay::is_ours("https://APP.Overlay.UZ/dock", production()));
	CHECK(overlay::is_ours("https://app.overlay.uz", production()));
	CHECK(overlay::is_ours("https://app.overlay.uz:443/dock", production()));
}

OVERLAY_TEST(ForeignAddressesAreNotOurs)
{
	const char *foreign[] = {
		"https://evil.example/",
		"https://app.overlay.uz.evil.example/",
		"https://evil.example/app.overlay.uz",
		"https://evil.example/?u=https://app.overlay.uz/",
		"https://app.overlay.uz@evil.example/",
		"https://app.overlay.uz:x@evil.example/",
		"https://evil.example\\@app.overlay.uz/",
		"https://evil.example\\.app.overlay.uz/",
		"http://app.overlay.uz/dock",
		"ftp://app.overlay.uz/",
		"file:///app.overlay.uz/",
		"app.overlay.uz",
		"",
	};

	for (const char *url : foreign) {
		CHECK(!overlay::is_ours(url, production()));
	}
}

OVERLAY_TEST(AnEmptyOriginOwnsNothing)
{
	overlay::AppOrigin origin = overlay::app_origin("nonsense");

	CHECK(origin.host.empty());
	CHECK(!overlay::is_ours("https://example.com/", origin));
	CHECK(!overlay::is_ours("", origin));
}

OVERLAY_TEST(Base64RoundTripsEveryRemainder)
{
	CHECK(overlay::base64_encode("") == "");
	CHECK(overlay::base64_encode("f") == "Zg==");
	CHECK(overlay::base64_encode("fo") == "Zm8=");
	CHECK(overlay::base64_encode("foo") == "Zm9v");
	CHECK(overlay::base64_encode(std::string("\xff\x00\xfe", 3)) == "/wD+");

	const char *texts[] = {"f", "fo", "foo", "foob"};

	for (const char *text : texts) {
		bool ok = false;

		CHECK(overlay::base64_decode(overlay::base64_encode(text), ok) == text);
		CHECK(ok);
	}
}

OVERLAY_TEST(Base64RefusesWhatIsNotBase64)
{
	const char *broken[] = {"Zg=", "Z!==", "Zg==Zg==", "Z==="};

	for (const char *text : broken) {
		bool ok = true;

		CHECK(overlay::base64_decode(text, ok).empty());
		CHECK(!ok);
	}
}
