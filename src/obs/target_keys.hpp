/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <mutex>
#include <string>

#include "../core/target_seal.hpp"
#include "store.hpp"

namespace overlay {

/*
 * TargetKeys — секрет установки и отпечатки целей, которые стример разрешил в окне плагина.
 *
 * Заметки:
 * - Секрет — 32 случайных байта, на диске только под DPAPI (`targetsSecret`); печать, которую
 *   нельзя открыть (другая машина или пользователь), даёт новый секрет и пустой список.
 * - Ключей площадок здесь нет: отпечаток считается из ключа и забывает его.
 */
class TargetKeys {
public:
	explicit TargetKeys(Store &store);

	/* fingerprint — отпечаток цели; секрета ещё нет — он рождается здесь. */
	std::string fingerprint(const target_seal::PrintOf &target);

	/* allowed — стример разрешил этот отпечаток. */
	bool allowed(const std::string &print);

	/* allow — разрешить и сохранить, если секрет удалось запечатать. */
	void allow(const std::string &print);

	/* forget — забыть отпечаток; ложь — его не было. */
	bool forget(const std::string &print);

	/* forget_all — забыть все отпечатки: устройство отвязано (4002). */
	void forget_all();

private:
	void ensure_secret();
	void save();

	Store &store;
	std::mutex mutex;
	bool loaded = false;
	std::string secret;
	std::string sealed;
	target_seal::Prints prints;
};

} // namespace overlay
