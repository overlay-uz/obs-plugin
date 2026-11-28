/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "target_keys.hpp"

#include <random>

#ifdef _WIN32
#include <windows.h>
#include <bcrypt.h>
#endif

#include <obs-module.h>
#include <plugin-support.h>

#include "secret.hpp"

namespace overlay {

namespace {

/* random_bytes — байты из генератора системы: в Windows `BCryptGenRandom`. */
std::string random_bytes(size_t count)
{
	std::string bytes(count, '\0');

#ifdef _WIN32
	NTSTATUS status = BCryptGenRandom(nullptr, reinterpret_cast<PUCHAR>(bytes.data()), static_cast<ULONG>(count),
					  BCRYPT_USE_SYSTEM_PREFERRED_RNG);

	if (status != 0) {
		return "";
	}
#else
	std::random_device device;

	for (char &byte : bytes) {
		byte = static_cast<char>(device() & 0xff);
	}
#endif

	return bytes;
}

} // namespace

TargetKeys::TargetKeys(Store &given_store) : store(given_store) {}

std::string TargetKeys::fingerprint(const target_seal::PrintOf &target)
{
	std::lock_guard<std::mutex> lock(mutex);

	ensure_secret();

	return secret.empty() ? "" : target_seal::fingerprint(secret, target);
}

bool TargetKeys::allowed(const std::string &print)
{
	std::lock_guard<std::mutex> lock(mutex);

	ensure_secret();

	return !print.empty() && prints.has(print);
}

void TargetKeys::allow(const std::string &print)
{
	std::lock_guard<std::mutex> lock(mutex);

	ensure_secret();

	if (print.empty()) {
		return;
	}

	prints.add(print);
	save();
}

bool TargetKeys::forget(const std::string &print)
{
	std::lock_guard<std::mutex> lock(mutex);

	ensure_secret();

	bool found = prints.remove(print);

	if (found) {
		save();
	}

	return found;
}

void TargetKeys::forget_all()
{
	std::lock_guard<std::mutex> lock(mutex);

	ensure_secret();
	prints.clear();
	save();
}

/* save — отпечатки на диск, только рядом со своим секретом. */
void TargetKeys::save()
{
	if (!sealed.empty()) {
		store.save_targets(sealed, prints.list());
	}
}

/*
 * ensure_secret — секрет из файла или новый.
 *
 * Заметки:
 * - Печать не вышла (Linux, сбой DPAPI) — секрет живёт до закрытия OBS, и отпечатки не пишутся: без
 *   секрета на диске они ничего бы не значили.
 */
void TargetKeys::ensure_secret()
{
	if (loaded) {
		return;
	}

	loaded = true;

	Config config = store.config();

	if (!config.targets_secret.empty()) {
		secret = unseal(config.targets_secret);
	}

	if (secret.size() == target_seal::SECRET_BYTES) {
		sealed = config.targets_secret;
		prints = target_seal::Prints(config.target_prints);

		return;
	}

	secret = random_bytes(target_seal::SECRET_BYTES);
	sealed = secret.empty() ? "" : seal(secret);

	if (sealed.empty()) {
		obs_log(LOG_WARNING, "the targets secret could not be sealed: confirmations live until OBS closes");

		return;
	}

	store.save_targets(sealed, {});
}

} // namespace overlay
