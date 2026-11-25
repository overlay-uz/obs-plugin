/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "websocket.hpp"

#include <assert.h>

#include <atomic>
#include <cstring>
#include <mutex>

#include "../vendor/obs-websocket-api.h"

namespace overlay {

namespace {

std::mutex sink_mutex;
EventSink sink;
std::atomic<bool> listening{false};
std::atomic<bool> exit_started{false};

/*
 * on_event — событие obs-websocket: в получатель как есть.
 *
 * Заметки:
 * - Зовётся из потоков OBS под замком obs-websocket: получатель только кладёт кадр в очередь.
 * - Снять подписку отсюда нельзя — тот же замок, взятый на запись, повесил бы OBS. Поэтому
 *   `ExitStarted` лишь поднимает флаг.
 */
void on_event(uint64_t, const char *type, const char *data, void *)
{
	if (type == nullptr) {
		return;
	}

	if (std::strcmp(type, "ExitStarted") == 0) {
		exit_started = true;
	}

	std::lock_guard<std::mutex> lock(sink_mutex);

	if (sink) {
		sink(type, data == nullptr ? "" : data);
	}
}

/* call — запрос obs-websocket с данными `data` (может быть NULL) → ответ; NULL — ответа нет. */
obs_websocket_request_response *call(const char *type, obs_data_t *data)
{
	if (exit_started) {
		return nullptr;
	}

	return obs_websocket_call_request(type, data);
}

} // namespace

Answer run_request(const std::string &type, const std::string &data)
{
	Answer answer;
	obs_data_t *request_data = data.empty() ? nullptr : obs_data_create_from_json(data.c_str());
	obs_websocket_request_response *response = call(type.c_str(), request_data);

	obs_data_release(request_data);

	if (response == nullptr) {
		return answer;
	}

	answer.ready = true;
	answer.code = static_cast<int>(response->status_code);
	answer.comment = response->comment == nullptr ? "" : response->comment;
	answer.data = response->response_data == nullptr ? "" : response->response_data;

	obs_websocket_request_response_free(response);

	return answer;
}

bool listen_events(EventSink events)
{
	{
		std::lock_guard<std::mutex> lock(sink_mutex);

		sink = std::move(events);
	}

	listening = obs_websocket_register_event_callback(on_event, nullptr);

	return listening;
}

void stop_listening()
{
	if (listening && !exit_started) {
		obs_websocket_unregister_event_callback(on_event, nullptr);
	}

	listening = false;

	std::lock_guard<std::mutex> lock(sink_mutex);

	sink = nullptr;
}

bool exiting()
{
	return exit_started;
}

unsigned int api_version()
{
	return obs_websocket_get_api_version();
}

int emit_to_pages(const char *name, obs_data_t *data)
{
	obs_data_t *event = obs_data_create();
	obs_data_t *request = obs_data_create();

	obs_data_set_string(event, "event_name", name);
	obs_data_set_obj(event, "event_data", data);
	obs_data_set_string(request, "vendorName", "obs-browser");
	obs_data_set_string(request, "requestType", "emit_event");
	obs_data_set_obj(request, "requestData", event);

	obs_websocket_request_response *response = call("CallVendorRequest", request);

	obs_data_release(request);
	obs_data_release(event);

	if (response == nullptr) {
		return 0;
	}

	int code = static_cast<int>(response->status_code);

	obs_websocket_request_response_free(response);

	return code;
}

} // namespace overlay
