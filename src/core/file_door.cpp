/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "file_door.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <system_error>
#include <thread>
#include <utility>

namespace overlay {

namespace {

namespace fs = std::filesystem;

const std::chrono::milliseconds READ_PAUSE(50);
const char *const FRESH_SUFFIX = ".new"; // новый файл рядом с прежним, до переименования

} // namespace

FileText read_file(const std::string &path)
{
	fs::path file = fs::u8path(path);
	std::error_code error;

	if (fs::status(file, error).type() == fs::file_type::not_found) {
		return {FileState::Absent, ""};
	}

	std::uintmax_t size = fs::file_size(file, error);
	std::ifstream stream(file, std::ios::binary);

	if (error || !stream.is_open()) {
		return {FileState::Unread, ""};
	}

	std::string text(static_cast<size_t>(size), '\0');

	stream.read(text.data(), static_cast<std::streamsize>(size));

	return stream.good() ? FileText{FileState::Read, text} : FileText{FileState::Unread, ""};
}

std::string write_file(const std::string &path, const std::string &text)
{
	fs::path fresh = fs::u8path(path + FRESH_SUFFIX);
	std::ofstream stream(fresh, std::ios::binary | std::ios::trunc);
	std::error_code error;

	stream << text;
	stream.close();

	bool written = !stream.fail();

	if (written) {
		fs::rename(fresh, fs::u8path(path), error);
	}

	if (written && !error) {
		return "";
	}

	fs::remove(fresh, error);

	return written ? "replace" : "write";
}

void rest_between_reads()
{
	std::this_thread::sleep_for(READ_PAUSE);
}

std::function<bool()> rests_until(const std::atomic<bool> &stop, std::function<void()> rest)
{
	return [&stop, rest = std::move(rest)] {
		if (!stop) {
			rest();
		}

		return !stop;
	};
}

StartPauses::StartPauses(std::function<void()> given) : rest(std::move(given)) {}

bool StartPauses::wait()
{
	if (left == 0) {
		return false;
	}

	left--;
	rest();

	return true;
}

FileText read_patiently(const std::function<FileText()> &read, const std::function<bool()> &wait)
{
	FileText file = read();

	for (int i = 1; file.state == FileState::Unread && i < READ_TRIES && wait(); i++) {
		file = read();
	}

	return file;
}

} // namespace overlay
