/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "clip_mp4_boxes.hpp"

namespace overlay::clip::mp4 {

uint64_t number_at(std::string_view bytes, size_t at, size_t width)
{
	uint64_t value = 0;

	if (at > bytes.size() || width > bytes.size() - at) {
		return 0;
	}

	for (size_t i = 0; i < width; i++) {
		value = value << 8 | static_cast<unsigned char>(bytes[at + i]);
	}

	return value;
}

std::optional<BoxHead> read_head(std::string_view bytes, uint64_t room)
{
	if (bytes.size() < BOX_HEAD || room < BOX_HEAD) {
		return std::nullopt;
	}

	BoxHead head;

	head.name = std::string(bytes.substr(4, 4));
	head.head = BOX_HEAD;
	head.size = number_at(bytes, 0, 4);

	if (head.size == 1) {
		head.head = WIDE_BOX_HEAD;
		head.size = number_at(bytes, BOX_HEAD, 8);
	}

	if (head.size < head.head || head.size > room) {
		return std::nullopt;
	}

	return head;
}

std::optional<Boxes> split(std::string_view bytes)
{
	Boxes boxes;
	size_t at = 0;

	while (at < bytes.size()) {
		std::string_view rest = bytes.substr(at);
		std::optional<BoxHead> head = read_head(rest, rest.size());

		if (!head.has_value() || boxes.size() == BOXES_CAP) {
			return std::nullopt;
		}

		size_t body = static_cast<size_t>(head->head);
		size_t size = static_cast<size_t>(head->size);

		boxes.push_back({rest.substr(4, 4), rest.substr(body, size - body)});
		at += size;
	}

	return boxes;
}

std::optional<std::string_view> body_of(const Boxes &boxes, std::string_view name)
{
	for (const Box &box : boxes) {
		if (box.name == name) {
			return box.body;
		}
	}

	return std::nullopt;
}

std::string number(uint64_t value, size_t width)
{
	std::string bytes(width, '\0');

	for (size_t i = width; i > 0; i--) {
		bytes[i - 1] = static_cast<char>(value & 0xFF);
		value >>= 8;
	}

	return bytes;
}

std::string box(std::string_view name, std::string_view body)
{
	std::string bytes = number(body.size() + BOX_HEAD);

	bytes += name;
	bytes += body;

	return bytes;
}

} // namespace overlay::clip::mp4
