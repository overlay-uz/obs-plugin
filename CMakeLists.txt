cmake_minimum_required(VERSION 3.28...3.30)

include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/common/bootstrap.cmake" NO_POLICY_SCOPE)

project(${_name} VERSION ${_version})

option(ENABLE_FRONTEND_API "Use obs-frontend-api for UI functionality" OFF)
option(ENABLE_QT "Use Qt functionality" OFF)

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

# select() связи ждёт сокет — он из Winsock; печать токена — DPAPI из Crypt32; windows.h (его тянет
# curl.h) — без макросов min и max.
if(OS_WINDOWS)
  target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE ws2_32 Crypt32)
  target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
endif()

if(ENABLE_FRONTEND_API)
  find_package(obs-frontend-api REQUIRED)
  target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE OBS::obs-frontend-api)
endif()

if(ENABLE_QT)
  find_package(Qt6 REQUIRED COMPONENTS Widgets Gui Core)
  target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets)
  target_compile_options(
    ${CMAKE_PROJECT_NAME}
    PRIVATE $<$<C_COMPILER_ID:Clang,AppleClang>:-Wno-quoted-include-in-framework-header -Wno-comma>
  )
  set_target_properties(
    ${CMAKE_PROJECT_NAME}
    PROPERTIES AUTOMOC ON AUTOUIC ON AUTORCC ON
  )
endif()

# Тесты src/core (*_test.cpp, testing.cpp, dock_testing.cpp) в сборку плагина не входят: их собирает src/core/test.sh.
target_sources(
  ${CMAKE_PROJECT_NAME}
  PRIVATE
    src/plugin-main.cpp
    src/core/backoff.cpp
    src/core/config.cpp
    src/core/cue_mix.cpp
    src/core/cue_wav.cpp
    src/core/dispatch.cpp
    src/core/dock_actions.cpp
    src/core/dock_arm.cpp
    src/core/dock_diff.cpp
    src/core/dock_fit.cpp
    src/core/dock_ids.cpp
    src/core/dock_input.cpp
    src/core/dock_look.cpp
    src/core/dock_read.cpp
    src/core/dock_requests.cpp
    src/core/dock_time.cpp
    src/core/dock_view.cpp
    src/core/events.cpp
    src/core/frame.cpp
    src/core/level.cpp
    src/core/limits.cpp
    src/core/luma.cpp
    src/core/overlay.cpp
    src/core/queue.cpp
    src/core/socket_wait.cpp
    src/core/url.cpp
    src/core/whitelist.cpp
    src/obs/app.cpp
    src/obs/cues.cpp
    src/obs/dock.cpp
    src/obs/dock_elements.cpp
    src/obs/dock_fit_layout.cpp
    src/obs/dock_lists.cpp
    src/obs/dock_native.cpp
    src/obs/dock_native_press.cpp
    src/obs/dock_panel.cpp
    src/obs/facts.cpp
    src/obs/link.cpp
    src/obs/meter.cpp
    src/obs/moves.cpp
    src/obs/pairing.cpp
    src/obs/secret.cpp
    src/obs/shot.cpp
    src/obs/socket.cpp
    src/obs/store.cpp
    src/obs/websocket.cpp
    src/obs/worker.cpp
)

set_target_properties_plugin(${CMAKE_PROJECT_NAME} PROPERTIES OUTPUT_NAME ${_name})

# Картинки дока: окна Qt без OBS рисуют виды теми же виджетами плагина в PNG (src/pictures, сборка и запуск —
# .github/scripts/docker-dock-pictures.sh). Это не часть плагина: в zip она не попадает.
option(OVERLAY_PLAIN_SERVER "Take a ws:// server on any host from config.json (development only)" OFF)

if(OVERLAY_PLAIN_SERVER)
  target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE OVERLAY_PLAIN_SERVER)
endif()

option(BUILD_DOCK_PICTURES "Build the offscreen program that draws the native dock into PNG files" OFF)

if(BUILD_DOCK_PICTURES)
  if(NOT ENABLE_QT)
    message(FATAL_ERROR "BUILD_DOCK_PICTURES needs ENABLE_QT")
  endif()

  add_executable(dock-pictures)
  target_link_libraries(dock-pictures PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets nlohmann_json::nlohmann_json)
  target_sources(
    dock-pictures
    PRIVATE
      src/pictures/dock_pictures.cpp
      src/pictures/index_page.cpp
      src/pictures/yami.cpp
      src/core/backoff.cpp
      src/core/dock_diff.cpp
      src/core/dock_fit.cpp
      src/core/dock_ids.cpp
      src/core/dock_input.cpp
      src/core/dock_look.cpp
      src/core/dock_read.cpp
      src/core/dock_time.cpp
      src/core/dock_view.cpp
      src/core/frame.cpp
      src/core/level.cpp
      src/core/theme_text.cpp
      src/obs/dock_elements.cpp
      src/obs/dock_fit_layout.cpp
      src/obs/dock_lists.cpp
      src/obs/dock_panel.cpp
  )
endif()
