#!/usr/bin/env bash
# Та же сборка под Linux, что в задаче `linux` CI, в контейнере debian:13 (Qt 6.8, GCC 14): так
# разработчик проверяет Qt-код тем же Qt, что у релиза. Исходники плагина монтируются только на
# чтение, сборка идёт в копии внутри контейнера; собранная libobs лежит в DEPS_CACHE и живёт между
# запусками (первый запуск строит её около двух минут). Подробно: книга overlay.uz о плагине
# «Сборка под Linux».
set -euo pipefail

plugin="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cache="${DEPS_CACHE:-${HOME}/.cache/overlay-uz/plugin-linux-deps}"
name="plugin-linux-$(basename "$(cd "${plugin}/../.." && pwd)")"

mkdir -p "${cache}"

docker run --rm --memory=2g --name "${name}" \
  --env JOBS=2 --env DEPS_DIR=/deps \
  --volume "${plugin}:/plugin:ro" \
  --volume "${cache}:/deps" \
  debian:13 \
  bash -c 'bash /plugin/.github/scripts/install-linux-deps.sh >/dev/null && cp -r /plugin /work && cd /work && bash .github/scripts/build-ubuntu.sh'
