/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <atomic>
#include <functional>
#include <string>

namespace overlay::frontend {

/* Moment — событие интерфейса OBS, важное воротам: конец загрузки, выход или другое. */
enum class Moment { Loaded, Exiting, Other };

/*
 * ReadyGate — ворота выходов и сервиса интерфейса OBS: открыты от `FINISHED_LOADING` до `EXIT`; закрытые
 * не зовут работу и отдают запасное значение.
 *
 * Заметки:
 * - До конца загрузки у главного окна OBS нет обработчика выходов (`outputHandler`), и
 *   `obs_frontend_get_streaming_output` разыменовывает пустой указатель: OBS падает на старте.
 * - Смена профиля и коллекции ворот не закрывает: OBS заменяет обработчик в одном шаге потока
 *   интерфейса, пустым его там не видно.
 */
class ReadyGate {
public:
	/* take — событие интерфейса: конец загрузки открывает, выход закрывает навсегда. */
	void take(Moment moment);

	/* open — можно ли спрашивать выходы и сервис интерфейса; из любого потока. */
	bool open() const;

	/* ask — работа, если ворота открыты, иначе `closed` без неё. */
	template<typename Value> Value ask(const std::function<Value()> &work, Value closed) const
	{
		return open() && work ? work() : closed;
	}

private:
	std::atomic<bool> loaded{false};
	std::atomic<bool> exiting{false};
};

/* MainEncoder — кодировщик основного эфира: видеокарта, процессор или ещё неизвестен. */
enum class MainEncoder { Unknown, Hardware, Software };

/* EncoderAsk — где узнать кодировщик: у выхода эфира (только за воротами) и в профиле OBS. */
struct EncoderAsk {
	std::function<std::string()> output;  // id видеокодировщика основного выхода; нет — пусто
	std::function<std::string()> profile; // слово кодировщика из профиля; нет — пусто
};

/*
 * main_encoder — кодировщик основного эфира: выход спрашивается только за открытыми воротами, без него —
 * профиль, а пустой профиль — неизвестно.
 */
MainEncoder main_encoder(const ReadyGate &gate, const EncoderAsk &ask);

/* picture_allowed — может ли встать холст своей картинки YouTube: OBS загрузился, кодировщик — видеокарта. */
bool picture_allowed(const ReadyGate &gate, MainEncoder encoder);

} // namespace overlay::frontend
