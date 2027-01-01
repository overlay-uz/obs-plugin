cmake_minimum_required(VERSION 3.28...3.30)

include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/common/bootstrap.cmake" NO_POLICY_SCOPE)

project(${_name} VERSION ${_version})

include(compilerconfig)
include(defaults)
include(helpers)

add_library(${CMAKE_PROJECT_NAME} MODULE)

find_package(libobs REQUIRED)
target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE OBS::libobs)

# libcurl и nlohmann/json — из готовых зависимостей OBS (obs-deps): OBS везёт libcurl.dll сам.
find_package(CURL REQUIRED)
find_package(nlohmann_json REQUIRED)
target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE CURL::libcurl nlohmann_json::nlohmann_json)

# Ожидание сокета связи (WSAPoll) — из Winsock; печать токена — DPAPI из Crypt32; секрет установки — из
# BCryptGenRandom; windows.h (его тянет curl.h) — без макросов min и max.
if(OS_WINDOWS)
  target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE ws2_32 Crypt32 Bcrypt)
  target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
endif()

# Док — окна Qt во фронтенде OBS; moc не нужен: свои классы Qt без сигналов и слотов.
find_package(obs-frontend-api REQUIRED)
find_package(Qt6 REQUIRED COMPONENTS Widgets Gui Core)
target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE OBS::obs-frontend-api Qt6::Core Qt6::Gui Qt6::Widgets)

# Тесты src/core (*_test.cpp, testing.cpp, dock_testing.cpp) в сборку плагина не входят: их собирает src/core/test.sh;
# каждый другой модуль src/core и src/obs назван здесь (src/core/build_sources_test.cpp).
target_sources(
  ${CMAKE_PROJECT_NAME}
  PRIVATE
    src/plugin-main.cpp
    src/core/backoff.cpp
    src/core/call_ticket.cpp
    src/core/clip_disk.cpp
    src/core/clip_index.cpp
    src/core/clip_mp4.cpp
    src/core/clip_mp4_boxes.cpp
    src/core/clip_mp4_movie.cpp
    src/core/clip_mp4_plan.cpp
    src/core/clip_mp4_tables.cpp
    src/core/clip_mp4_write.cpp
    src/core/clip_name.cpp
    src/core/clip_plan.cpp
    src/core/clip_requests.cpp
    src/core/clip_shelf.cpp
    src/core/clip_state.cpp
    src/core/clip_thread.cpp
    src/core/config.cpp
    src/core/config_file.cpp
    src/core/cover.cpp
    src/core/cover_shape.cpp
    src/core/cover_state.cpp
    src/core/cue_mix.cpp
    src/core/cue_monitor.cpp
    src/core/cue_wav.cpp
    src/core/dispatch.cpp
    src/core/dock_actions.cpp
    src/core/dock_alarm.cpp
    src/core/dock_arm.cpp
    src/core/dock_diff.cpp
    src/core/dock_fit.cpp
    src/core/dock_ids.cpp
    src/core/dock_input.cpp
    src/core/dock_look.cpp
    src/core/dock_own.cpp
    src/core/dock_read.cpp
    src/core/dock_requests.cpp
    src/core/dock_style.cpp
    src/core/dock_time.cpp
    src/core/dock_view.cpp
    src/core/events.cpp
    src/core/feed_walk.cpp
    src/core/file_door.cpp
    src/core/frame.cpp
    src/core/hello_gate.cpp
    src/core/level.cpp
    src/core/limits.cpp
    src/core/local_main.cpp
    src/core/local_targets.cpp
    src/core/look_converge.cpp
    src/core/look_download.cpp
    src/core/look_parts.cpp
    src/core/luma.cpp
    src/core/multistream_plan.cpp
    src/core/overlay.cpp
    src/core/preview_fit.cpp
    src/core/queue.cpp
    src/core/ready_gate.cpp
    src/core/refusals.cpp
    src/core/client_hello.cpp
    src/core/roads.cpp
    src/core/room_flags.cpp
    src/core/room_links.cpp
    src/core/run_mark.cpp
    src/core/run_mark_file.cpp
    src/core/safe_dock.cpp
    src/core/safe_zones.cpp
    src/core/scene_hold.cpp
    src/core/setup.cpp
    src/core/sha256.cpp
    src/core/socket_wait.cpp
    src/core/stream_target.cpp
    src/core/target_holds.cpp
    src/core/url.cpp
    src/core/targets_clean.cpp
    src/core/vertical.cpp
    src/core/vertical_requests.cpp
    src/core/whitelist.cpp
    src/core/youtube_canvas.cpp
    src/obs/app.cpp
    src/obs/app_own.cpp
    src/obs/canvas_dock.cpp
    src/obs/canvas_dock_menu.cpp
    src/obs/clip_buffer.cpp
    src/obs/clips.cpp
    src/obs/clips_requests.cpp
    src/obs/clips_shelf.cpp
    src/obs/controls_button.cpp
    src/obs/cover_facts.cpp
    src/obs/cover_watch.cpp
    src/obs/cues.cpp
    src/obs/dock.cpp
    src/obs/dock_elements.cpp
    src/obs/dock_fit_layout.cpp
    src/obs/dock_lists.cpp
    src/obs/dock_native.cpp
    src/obs/dock_native_press.cpp
    src/obs/dock_panel.cpp
    src/obs/dock_switch.cpp
    src/obs/dual_format.cpp
    src/obs/facts.cpp
    src/obs/fold_arrow.cpp
    src/obs/frontend_gate.cpp
    src/obs/link.cpp
    src/obs/look_files.cpp
    src/obs/look_filter.cpp
    src/obs/look_parts.cpp
    src/obs/meter.cpp
    src/obs/moves.cpp
    src/obs/multistream.cpp
    src/obs/multistream_edit.cpp
    src/obs/multistream_late.cpp
    src/obs/multistream_output.cpp
    src/obs/multistream_picture.cpp
    src/obs/on_air.cpp
    src/obs/pairing.cpp
    src/obs/preview_display.cpp
    src/obs/preview_zones.cpp
    src/obs/program_facts.cpp
    src/obs/roads.cpp
    src/obs/run_mark.cpp
    src/obs/safe_start.cpp
    src/obs/scene_hold.cpp
    src/obs/secret.cpp
    src/obs/setup_scene.cpp
    src/obs/shot.cpp
    src/obs/socket.cpp
    src/obs/store.cpp
    src/obs/streams.cpp
    src/obs/streams_picture.cpp
    src/obs/streams_status.cpp
    src/obs/streams_words.cpp
    src/obs/target_form.cpp
    src/obs/targets_window.cpp
    src/obs/ui_call.cpp
    src/obs/vertical_canvas.cpp
    src/obs/vertical_scene.cpp
    src/obs/websocket.cpp
    src/obs/worker.cpp
    src/obs/youtube_canvas.cpp
    src/obs/youtube_twin.cpp
)

set_target_properties_plugin(${CMAKE_PROJECT_NAME} PROPERTIES OUTPUT_NAME ${_name})

option(OVERLAY_PLAIN_SERVER "Take a ws:// server on any host from config.json (development only)" OFF)

if(OVERLAY_PLAIN_SERVER)
  target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE OVERLAY_PLAIN_SERVER)
endif()

