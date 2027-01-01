/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "secret.hpp"

#ifdef _WIN32
#include <windows.h>
#include <wincrypt.h>
#endif

#include "../core/url.hpp"

namespace overlay {

#ifdef _WIN32

namespace {

DATA_BLOB blob_of(const std::string &bytes)
{
	DATA_BLOB blob;

	blob.cbData = static_cast<DWORD>(bytes.size());
	blob.pbData = reinterpret_cast<BYTE *>(const_cast<char *>(bytes.data()));

	return blob;
}

/* taken — результат DPAPI → строка; память отдаётся Windows. */
std::string taken(DATA_BLOB &result)
{
	std::string bytes(reinterpret_cast<const char *>(result.pbData), result.cbData);

	SecureZeroMemory(result.pbData, result.cbData);
	LocalFree(result.pbData);

	return bytes;
}

} // namespace

std::string seal(const std::string &plain)
{
	DATA_BLOB input = blob_of(plain);
	DATA_BLOB output = {};

	if (!CryptProtectData(&input, L"overlay-uz", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &output)) {
		return "";
	}

	return base64_encode(taken(output));
}

std::string unseal(const std::string &sealed)
{
	bool ok = false;
	std::string bytes = base64_decode(sealed, ok);

	if (!ok || bytes.empty()) {
		return "";
	}

	DATA_BLOB input = blob_of(bytes);
	DATA_BLOB output = {};

	if (!CryptUnprotectData(&input, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &output)) {
		return "";
	}

	return taken(output);
}

#else

std::string seal(const std::string &)
{
	return "";
}

std::string unseal(const std::string &sealed)
{
	bool ok = false;
	std::string plain = base64_decode(sealed, ok);

	return ok ? plain : "";
}

#endif

void wipe(std::string &text)
{
#ifdef _WIN32
	SecureZeroMemory(text.data(), text.size());
#else
	volatile char *bytes = text.data();

	for (size_t i = 0; i < text.size(); i++) {
		bytes[i] = '\0';
	}
#endif

	text.clear();
}

} // namespace overlay
