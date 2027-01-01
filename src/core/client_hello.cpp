/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "client_hello.hpp"

#include <algorithm>

namespace overlay::road {

namespace {

const size_t RECORD_HEAD = 5;          // вид, версия, длина
const size_t HANDSHAKE_HEAD = 4;       // вид и длина сообщения
const size_t RANDOM_BYTES = 32;        // случайные байты клиента
const size_t CIPHER_BYTES = 2;         // столько занимает шифр в списке
const size_t HANDSHAKE_RECORD = 22;    // запись рукопожатия
const size_t TLS_MAJOR = 3;            // старший байт версии у всех TLS
const size_t CLIENT_HELLO = 1;         // первое сообщение клиента
const size_t SERVER_NAME = 0;          // расширение с именем хоста
const size_t ENCRYPTED_HELLO = 0xfe0d; // `encrypted_client_hello`
const size_t HOST_NAME = 0;            // вид имени: хост

/*
 * Reader — чтение байт по порядку: чего нет, то не прочлось, и `good` это помнит.
 *
 * Заметки:
 * - После первой неудачи каждое чтение даёт ноль или пусто: хватает спросить `done` один раз, до того как верить.
 */
class Reader {
public:
	explicit Reader(std::string given) : bytes(std::move(given)) {}

	/* number — число из `width` байт, старший первым. */
	size_t number(size_t width)
	{
		std::string taken = take(width);
		size_t value = 0;

		for (char byte : taken) {
			value = value << 8 | static_cast<unsigned char>(byte);
		}

		return value;
	}

	/* take — следующие `size` байт. */
	std::string take(size_t size)
	{
		if (!good || size > bytes.size() - at) {
			good = false;

			return "";
		}

		at += size;

		return bytes.substr(at - size, size);
	}

	/* field — поле, чья длина стоит перед ним в `width` байтах. */
	std::string field(size_t width) { return take(number(width)); }

	/* done — прочтено всё, и всё нашлось. */
	bool done() const { return good && at == bytes.size(); }

	bool good = true;

private:
	const std::string bytes;
	size_t at = 0;
};

/* same_host — одно ли имя: регистр не в счёт, всё остальное — в счёт. */
bool same_host(const std::string &name, const std::string &host)
{
	return std::equal(name.begin(), name.end(), host.begin(), host.end(), [](char left, char right) {
		return (left >= 'A' && left <= 'Z' ? left - 'A' + 'a' : left) == right;
	});
}

/* names_host — `server_name`: одно имя, вида хоста, и это `host`. */
bool names_host(const std::string &extension, const std::string &host)
{
	Reader reader(extension);
	Reader list(reader.field(2));
	size_t kind = list.number(1);
	std::string name = list.field(2);

	return reader.done() && list.done() && kind == HOST_NAME && same_host(name, host);
}

/* opens_to — тело `ClientHello`: разобралось до конца и открыто назвало `host` один раз. */
bool opens_to(const std::string &body, const std::string &host)
{
	Reader hello(body);

	hello.take(2 + RANDOM_BYTES); // версия и случайные байты
	hello.field(1);               // номер сессии

	size_t ciphers = hello.field(2).size();

	hello.field(1); // сжатие

	Reader extensions(hello.field(2));
	size_t names = 0;
	bool ours = false;

	if (!hello.done() || ciphers % CIPHER_BYTES != 0) {
		return false;
	}

	while (extensions.good && !extensions.done()) {
		size_t kind = extensions.number(2);
		std::string extension = extensions.field(2);

		if (kind == ENCRYPTED_HELLO) {
			return false;
		}

		if (kind == SERVER_NAME) {
			names++;
			ours = names_host(extension, host);
		}
	}

	return extensions.done() && names == 1 && ours;
}

/* is_whole — сообщение `message` пришло целиком: длина стоит в его заголовке. */
bool is_whole(const std::string &message)
{
	return message.size() >= HANDSHAKE_HEAD &&
	       message.size() - HANDSHAKE_HEAD >= Reader(message.substr(1, 3)).number(3);
}

} // namespace

HelloVerdict judge_hello(const std::string &bytes, const std::string &host)
{
	const HelloVerdict unfinished = bytes.size() < HELLO_BYTES ? HelloVerdict::More : HelloVerdict::Wrong;
	Reader records(bytes.substr(0, HELLO_BYTES));
	std::string message;

	while (!is_whole(message)) {
		Reader head(records.take(RECORD_HEAD));

		if (!records.good) {
			return unfinished;
		}

		size_t kind = head.number(1);
		size_t major = head.number(1);

		head.take(1);

		size_t size = head.number(2);

		if (kind != HANDSHAKE_RECORD || major != TLS_MAJOR || size == 0) {
			return HelloVerdict::Wrong;
		}

		message += records.take(size);

		if (!records.good) {
			return unfinished;
		}
	}

	Reader hello(message);
	size_t kind = hello.number(1);
	std::string body = hello.field(3);
	bool ours = kind == CLIENT_HELLO && hello.done() && opens_to(body, host);

	return ours ? HelloVerdict::Right : HelloVerdict::Wrong;
}

} // namespace overlay::road
