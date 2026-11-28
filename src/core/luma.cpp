/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "luma.hpp"

#include <algorithm>

#include <nlohmann/json.hpp>

#include "frame.hpp"
#include "url.hpp"

namespace overlay {

namespace {

/* Cell — клетка сетки в пикселях кадра. */
struct Cell {
	int left;
	int top;
	int right;
	int bottom;
};

Cell cell_of(const Pixels &pixels, int column, int row)
{
	Cell cell;

	cell.left = column * pixels.width / LUMA_WIDTH;
	cell.top = row * pixels.height / LUMA_HEIGHT;
	cell.right = std::max((column + 1) * pixels.width / LUMA_WIDTH, cell.left + 1);
	cell.bottom = std::max((row + 1) * pixels.height / LUMA_HEIGHT, cell.top + 1);

	return cell;
}

char cell_luma(const Pixels &pixels, const Cell &cell)
{
	unsigned long long sum = 0;
	int count = 0;

	for (int y = cell.top; y < cell.bottom; y++) {
		const uint8_t *line = pixels.data + static_cast<ptrdiff_t>(y) * pixels.line_size;

		for (int x = cell.left; x < cell.right; x++) {
			const uint8_t *pixel = line + static_cast<ptrdiff_t>(x) * 4;

			sum += (299ULL * pixel[0] + 587ULL * pixel[1] + 114ULL * pixel[2]) / 1000ULL;
			count++;
		}
	}

	return static_cast<char>(sum / static_cast<unsigned long long>(count));
}

} // namespace

std::string luma_digest(const Pixels &pixels)
{
	std::string digest;

	if (pixels.data == nullptr || pixels.width <= 0 || pixels.height <= 0) {
		return digest;
	}

	digest.reserve(LUMA_BYTES);

	for (int row = 0; row < LUMA_HEIGHT; row++) {
		for (int column = 0; column < LUMA_WIDTH; column++) {
			digest += cell_luma(pixels, cell_of(pixels, column, row));
		}
	}

	return digest;
}

std::string luma_answer(const std::string &digest)
{
	nlohmann::json data = {
		{"width", LUMA_WIDTH},
		{"height", LUMA_HEIGHT},
		{"luma", base64_encode(digest)},
	};

	return data.dump();
}

bool is_camera_kind(const std::string &kind)
{
	for (const char *camera :
	     {"dshow_input", "v4l2_input", "av_capture_input", "macos-avcapture", "decklink-input", "ndi_source"}) {
		if (kind == camera) {
			return true;
		}
	}

	return false;
}

ShotVerdict shot_verdict(const ShotSource &source)
{
	ShotVerdict verdict;

	if (!source.found) {
		verdict.code = 600;
		verdict.comment = "no source with this uuid";
	} else if (!is_camera_kind(source.kind)) {
		verdict.code = LIMIT_CODE;
		verdict.comment = "only a video capture device can be shot";
	} else if (!source.showing || !source.has_picture) {
		verdict.code = 702;
		verdict.comment = "the camera is not showing a picture";
	}

	return verdict;
}

} // namespace overlay
