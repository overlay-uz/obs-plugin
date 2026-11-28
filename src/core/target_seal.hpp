/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <string>
#include <vector>

namespace overlay::target_seal {

/*
 * Отпечатки целей мультистрима, которые стример разрешил в окне плагина.
 *
 * Заметки:
 * - Отпечаток — HMAC-SHA-256 секрета установки над `адрес + "\n" + ключ + "\n" + холст`: без секрета
 *   (он под DPAPI) список ничего не говорит, а новый ключ, адрес или холст дают новое окно.
 * - Сравнение идёт за одно время на любой строке: по нему не угадать отпечаток знак за знаком.
 */

const size_t PRINTS_LIMIT = 8;  // старейший уходит первым
const size_t SECRET_BYTES = 32; // секрет установки

/* PrintOf — что скрепляет отпечаток: адрес, ключ и холст (`main` или `vertical`). */
struct PrintOf {
	std::string url;
	std::string key;
	std::string canvas;
};

/*
 * fingerprint — отпечаток цели: 64 шестнадцатеричных знака.
 *
 * Заметки:
 * - Холст в отпечатке: разрешённый ключ основного эфира не понесёт картинку вертикали, которую стример
 *   не видел в окне.
 */
std::string fingerprint(const std::string &secret, const PrintOf &target);

/* same_text — строки равны; время не зависит от того, где они расходятся. */
bool same_text(const std::string &left, const std::string &right);

/* Prints — разрешённые отпечатки, не больше `PRINTS_LIMIT`. */
class Prints {
public:
	explicit Prints(std::vector<std::string> saved = {});

	/* has — отпечаток разрешён. */
	bool has(const std::string &print) const;

	/* add — разрешить; известный становится самым новым, лишний старейший уходит. */
	void add(const std::string &print);

	/* remove — забыть отпечаток; ложь — его и не было. */
	bool remove(const std::string &print);

	/* clear — забыть все: устройство отвязано. */
	void clear() { prints.clear(); }

	/* list — от старейшего к новому: так они лежат в `config.json`. */
	const std::vector<std::string> &list() const { return prints; }

private:
	std::vector<std::string> prints;
};

} // namespace overlay::target_seal
