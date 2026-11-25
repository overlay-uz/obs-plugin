#!/usr/bin/env bash
# Тесты кода плагина без OBS (`src/core/`): белый список, кадры, задержка переподключения,
# уровень микрофона, настройки. Собирает их `g++` на любой машине и сразу гоняет.
#
# Заметки:
# - Нужны только заголовки nlohmann/json: путь к папке, где лежит `nlohmann/json.hpp`, — в
#   NLOHMANN_INCLUDE; без неё — системный (`apt install nlohmann-json3-dev`).
# - Сборка — в отдельную папку (`OUT`, по умолчанию временную), не в дерево репозитория.
# - Файлы сигналов дока (`data/sounds/`) тесты читают по пути из OVERLAY_SOUNDS_DIR: те самые, что
#   везёт плагин.
# - Тесты идут со стеком в 1 МиБ, как у потока Windows: рекурсия по глубине кадра сервера падает
#   здесь так же, как упала бы в OBS.
set -euo pipefail

HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
OUT=${OUT:-$(mktemp -d)}
INCLUDES=()

if [ -n "${NLOHMANN_INCLUDE:-}" ]; then
  INCLUDES+=(-I "$NLOHMANN_INCLUDE")
fi

g++ -std=c++17 -Wall -Wextra -Werror -O1 "${INCLUDES[@]}" -D OVERLAY_SOUNDS_DIR="\"$HERE/../../data/sounds\"" -D OVERLAY_OBS_DIR="\"$HERE/../obs\"" -o "$OUT/core-test" "$HERE"/*.cpp

(ulimit -s 1024 && "$OUT/core-test")
