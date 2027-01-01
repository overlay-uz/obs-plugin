/* SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include <atomic>
#include <chrono>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <QPointer>
#include <QTimer>

#include <obs-frontend-api.h>

#include "../core/clip_disk.hpp"
#include "../core/clip_plan.hpp"
#include "../core/clip_requests.hpp"
#include "../core/clip_shelf.hpp"
#include "../core/clip_state.hpp"
#include "../core/clip_thread.hpp"
#include "clip_buffer.hpp"
#include "store.hpp"

namespace overlay {

/* clips_now — миг двумя часами: монотонными и настенными. */
clip::Moment clips_now();

/*
 * Clips — «Клипы из OBS»: буфер эфира, полка сырых, резка в папку стримера и событие `OverlayClipsState`.
 *
 * Заметки:
 * - Решает поток интерфейса: `BufferPlan` — когда буфер идёт, `Shelf` — что лежит на полке. Диск трогает поток
 *   файлов, свободное место для ответа серверу меряет поток запросов.
 * - Пока флаг комнаты `obsClips` закрыт, нет ни выхода, ни потока файлов, ни папки.
 * - До чтения индекса события нет: оно всегда целое, и пустое сказало бы серверу, что все файлы пропали. Индекс есть,
 *   но не прочитался — то же самое: полка молчит, на диске всё цело, а чтение повторяется.
 */
class Clips {
public:
	Clips(Store &store, std::function<void(const std::string &data)> sink);
	~Clips();

	Clips(const Clips &) = delete;
	Clips &operator=(const Clips &) = delete;

	/* start — где лежат сырые; папки ещё нет, и её никто не заводит. */
	void start();

	/* handlers — пять запросов `OverlayClip…` для потока запросов. */
	clip::ClipHandlers handlers();

	/* take_flag — флаг комнаты `obsClips` от сервера или закрытый отвязкой; из любого потока. */
	void take_flag(bool open);

	/* on_frontend_event — загрузка OBS, эфир и выход. */
	void on_frontend_event(enum obs_frontend_event event);

	/* leave — OBS выходит: буфер погашен, файлы доделаны; можно звать повторно. */
	void leave();

private:
	void turn(bool open);
	void open_shelf();
	void shelf_read(const std::optional<clip::Index> &index);
	void open_shelf_later();
	void empty_shelf();

	Answer want(bool on);
	Answer save(const std::string &raw);
	Answer drop(const std::vector<std::string> &raws);
	Answer cut(const clip::CutAsk &ask);
	Answer open_folder();

	void act(clip::Step step);
	void start_buffer();
	void write_tail(long long free_bytes);
	void order(const std::string &raw);
	void saved(const std::string &raw);
	void settle(const std::string &raw, const clip::FileFacts &facts);
	void make(const clip::CutAsk &ask, const std::filesystem::path &folder, long long start_wall_ms);
	void clear_halves();
	void look_at_clips();
	void watch();

	void remove(const std::vector<std::string> &raws);
	void store_index();
	void warn(const std::string &line);
	void tell();
	void say();
	void apply();
	void later(std::function<void()> work);

	Store &store;
	const std::function<void(const std::string &data)> sink;
	std::filesystem::path raws_folder;

	clip::BufferPlan plan; // только поток интерфейса, как и всё ниже до `opened`
	clip::Shelf shelf;
	clip::ShelfReads reads;
	clip::Pace pace;
	std::string landed;   // сырой, чей файл дописан, а длина ещё не прочитана: его срок уже не судят
	bool looking = false; // взгляд на файлы клипов ещё идёт
	bool left = false;

	clip::UnsavedLines unsaved;      // только поток файлов
	std::atomic<bool> opened{false}; // флаг комнаты
	QPointer<QTimer> timer;          // срок хвоста и записи; идёт, только пока есть чего ждать
	std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>>(true);
	ClipBuffer buffer;
	clip::FileThread files;
};

} // namespace overlay
