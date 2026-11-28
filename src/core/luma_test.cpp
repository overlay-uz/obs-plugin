/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "luma.hpp"

#include <nlohmann/json.hpp>
#include <vector>

#include "frame.hpp"
#include "testing.hpp"
#include "url.hpp"

namespace {

/* Picture — кадр RGBA для теста: все пиксели одного цвета, можно менять по одному. */
struct Picture {
	int width;
	int height;
	std::vector<uint8_t> bytes;

	Picture(int given_width, int given_height, uint8_t gray)
		: width(given_width),
		  height(given_height),
		  bytes(static_cast<size_t>(given_width) * static_cast<size_t>(given_height) * 4, gray)
	{
	}

	overlay::Pixels pixels() const
	{
		overlay::Pixels given;

		given.data = bytes.data();
		given.width = width;
		given.height = height;
		given.line_size = width * 4;

		return given;
	}

	void paint(int x, int y, uint8_t gray)
	{
		size_t offset = (static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(x)) * 4;

		bytes[offset] = gray;
		bytes[offset + 1] = gray;
		bytes[offset + 2] = gray;
	}
};

} // namespace

OVERLAY_TEST(DigestIsOneHundredFortyFourBytes)
{
	CHECK(overlay::luma_digest(Picture(64, 36, 100).pixels()).size() == overlay::LUMA_BYTES);
}

OVERLAY_TEST(FlatGrayKeepsItsValue)
{
	std::string digest = overlay::luma_digest(Picture(64, 36, 100).pixels());

	for (char value : digest) {
		CHECK(static_cast<uint8_t>(value) == 100);
	}
}

OVERLAY_TEST(LumaWeightsFollowRec601)
{
	Picture picture(64, 36, 0);

	for (size_t i = 0; i < picture.bytes.size(); i += 4) {
		picture.bytes[i + 1] = 255;
	}

	std::string digest = overlay::luma_digest(picture.pixels());

	CHECK(static_cast<uint8_t>(digest[0]) == 149);
}

OVERLAY_TEST(AlphaDoesNotChangeTheDigest)
{
	Picture picture(64, 36, 100);

	for (size_t i = 3; i < picture.bytes.size(); i += 4) {
		picture.bytes[i] = 0;
	}

	CHECK(static_cast<uint8_t>(overlay::luma_digest(picture.pixels())[0]) == 100);
}

OVERLAY_TEST(CellAveragesItsOwnPixelsAndTheOrderIsRowsFromTheTop)
{
	Picture picture(64, 36, 0);

	for (int y = 4; y < 8; y++) {
		for (int x = 8; x < 12; x++) {
			picture.paint(x, y, 200);
		}
	}

	picture.paint(0, 0, 160);

	std::string digest = overlay::luma_digest(picture.pixels());

	CHECK(static_cast<uint8_t>(digest[0]) == 10);
	CHECK(static_cast<uint8_t>(digest[overlay::LUMA_WIDTH + 2]) == 200);
	CHECK(static_cast<uint8_t>(digest[1]) == 0);
	CHECK(static_cast<uint8_t>(digest[overlay::LUMA_WIDTH]) == 0);
}

OVERLAY_TEST(LineSizeWithPaddingIsRespected)
{
	Picture picture(32, 18, 50);
	overlay::Pixels given = picture.pixels();
	std::vector<uint8_t> padded(static_cast<size_t>(18) * (32 * 4 + 8), 255);

	for (int y = 0; y < 18; y++) {
		std::copy_n(picture.bytes.data() + y * 32 * 4, 32 * 4, padded.data() + y * (32 * 4 + 8));
	}

	given.data = padded.data();
	given.line_size = 32 * 4 + 8;

	CHECK(static_cast<uint8_t>(overlay::luma_digest(given)[143]) == 50);
}

OVERLAY_TEST(FrameSmallerThanTheGridStillAnswers)
{
	CHECK(overlay::luma_digest(Picture(4, 2, 77).pixels()).size() == overlay::LUMA_BYTES);
}

OVERLAY_TEST(NoFrameIsNoDigest)
{
	overlay::Pixels nothing;

	CHECK(overlay::luma_digest(nothing).empty());
}

OVERLAY_TEST(AnswerCarriesTheSizeAndBase64)
{
	std::string digest(overlay::LUMA_BYTES, 'A');
	nlohmann::json answer = nlohmann::json::parse(overlay::luma_answer(digest));
	bool ok = false;

	CHECK(answer["width"] == 16);
	CHECK(answer["height"] == 9);
	CHECK(overlay::base64_decode(answer["luma"].get<std::string>(), ok) == digest);
	CHECK(ok);
}

namespace {

overlay::ShotSource showing_camera()
{
	overlay::ShotSource source;

	source.found = true;
	source.kind = "dshow_input";
	source.showing = true;
	source.has_picture = true;

	return source;
}

} // namespace

OVERLAY_TEST(AShowingCameraIsShot)
{
	CHECK(overlay::shot_verdict(showing_camera()).code == 0);
}

OVERLAY_TEST(EveryCameraKindIsShot)
{
	for (const char *kind :
	     {"dshow_input", "v4l2_input", "av_capture_input", "macos-avcapture", "decklink-input", "ndi_source"}) {
		overlay::ShotSource source = showing_camera();

		source.kind = kind;

		CHECK(overlay::shot_verdict(source).code == 0);
	}
}

OVERLAY_TEST(AHiddenNdiOrDecklinkCameraIsNotWoken)
{
	for (const char *kind : {"decklink-input", "ndi_source"}) {
		overlay::ShotSource source = showing_camera();

		source.kind = kind;
		source.showing = false;

		CHECK(overlay::shot_verdict(source).code == 702);
	}
}

OVERLAY_TEST(ASourceThatIsNoCameraIsRefused)
{
	for (const char *kind :
	     {"browser_source", "window_capture", "monitor_capture", "game_capture", "scene", "group", ""}) {
		overlay::ShotSource source = showing_camera();

		source.kind = kind;

		CHECK(overlay::shot_verdict(source).code == overlay::LIMIT_CODE);
	}
}

OVERLAY_TEST(AHiddenCameraIsNotWokenForAShot)
{
	overlay::ShotSource hidden = showing_camera();
	overlay::ShotSource blank = showing_camera();
	overlay::ShotSource missing;

	hidden.showing = false;
	blank.has_picture = false;

	CHECK(overlay::shot_verdict(hidden).code == 702);
	CHECK(overlay::shot_verdict(blank).code == 702);
	CHECK(overlay::shot_verdict(missing).code == 600);
}
