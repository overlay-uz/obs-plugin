/* SPDX-License-Identifier: GPL-2.0-or-later */

/*
 * Нажатия родного дока: кнопки, переключатели и ползунки → `PluginDockAction`, и строки под секцией,
 * когда сервер отказал, промолчал или комната встала заново. Остальное `NativeDocks` — в
 * `dock_native.cpp`.
 *
 * Подробно: книга overlay.uz о плагине «Родной док»
 */

#include "dock_native.hpp"

#include <obs-module.h>

#include "../core/frame.hpp"

namespace overlay {

namespace {

QString word(const char *key)
{
	return QString::fromUtf8(obs_module_text(key));
}

} // namespace

void NativeDocks::press(const dock::Button &button)
{
	Clock::time_point now = Clock::now();

	if (anchor == nullptr || !has_view || watch.standing(now) || actions.locked(button.id, now)) {
		return;
	}

	if (button.confirm && arming.press(button.id, now) != dock::Press::Fire) {
		refresh();
		schedule();

		return;
	}

	std::optional<std::vector<dock::NamedValue>> values = values_of(button);

	if (!values.has_value()) {
		return;
	}

	dock::Pressed pressed;

	pressed.element = button.id;
	pressed.arg = button.arg;
	pressed.values = *values;
	send(pressed);
}

void NativeDocks::toggle(const std::string &id, bool on, bool local)
{
	if (anchor == nullptr) {
		return;
	}

	if (local) {
		cues = on;
		options.save_cues(on);
		refresh();

		return;
	}

	if (!has_view || watch.standing(Clock::now()) || actions.locked(id, Clock::now())) {
		return;
	}

	dock::Pressed pressed;

	pressed.element = id;
	pressed.on = on;
	send(pressed);
}

void NativeDocks::send(const dock::Pressed &pressed)
{
	if (anchor == nullptr) {
		return;
	}

	std::string data = actions.send(pressed, view, Clock::now());

	options.send(event_frame("PluginDockAction", data));
	show_error(pressed.element, "");
	refresh();
	schedule();
}

/* values_of — значения полей `with`; поле вне пределов — строка под секцией и нажатия нет. */
std::optional<std::vector<dock::NamedValue>> NativeDocks::values_of(const dock::Button &button)
{
	std::vector<dock::NamedValue> values;
	std::vector<NumberBox *> boxes;

	for (const std::string &id : button.with) {
		std::optional<dock::Place> place = dock::place_of(view, id);
		ViewPanel *panel = place.has_value() ? panel_of(place->dock) : nullptr;
		NumberBox *box = panel != nullptr ? panel->number(id) : nullptr;

		if (box == nullptr) {
			continue;
		}

		dock::NumberText read = box->current();

		if (!read.fits) {
			show_error(button.id, word("Native.NumberRange"));

			return std::nullopt;
		}

		values.push_back({id, read.value});
		boxes.push_back(box);
	}

	for (NumberBox *box : boxes) {
		box->sent();
	}

	return values;
}

void NativeDocks::show_failure(const dock::Failure &failure)
{
	if (failure.new_life) {
		show_error(failure.element, word("Native.NewLife"));

		return;
	}

	show_error(failure.element, failure.error.empty() ? word("Native.NoAnswer") : plain(failure.error));
}

void NativeDocks::show_error(const std::string &element, const QString &text)
{
	std::optional<dock::Place> place = dock::place_of(view, element);
	ViewPanel *panel = place.has_value() ? panel_of(place->dock) : nullptr;

	if (panel != nullptr) {
		panel->show_error(place->section, text);
	}
}

} // namespace overlay
