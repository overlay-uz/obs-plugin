#!/usr/bin/env bash
# Сборка плагина под Linux x86_64: libobs и obs-frontend-api из исходников OBS той версии, что
# названа в buildspec.json, затем сам плагин по пресету шаблона. Запускается из любой папки;
# системные пакеты ставит вызывающий (шаг задачи в .github/workflows/plugin.yml, список в
# книга overlay.uz о плагине «Сборка под Linux»).
#
# Заметки:
# - OBS собирается только как библиотека (без интерфейса, плагинов и скриптов): плагину нужны
#   заголовки и пакеты CMake, которые она ставит в .deps/obs-studio-<версия>-install.
# - Архив проверяется по sha256 из buildspec.json (ключ linux-x86_64).
# - BUILD_TARGET=<цель> собирает только её и не ставит и не проверяет модуль.
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
spec="${root}/buildspec.json"
preset="${PRESET:-ubuntu-ci-x86_64}"
jobs="${JOBS:-$(nproc)}"

version="$(jq -r '.dependencies["obs-studio"].version' "${spec}")"
base_url="$(jq -r '.dependencies["obs-studio"].baseUrl' "${spec}")"
expected_hash="$(jq -r '.dependencies["obs-studio"].hashes["linux-x86_64"]' "${spec}")"

deps="${DEPS_DIR:-${root}/.deps}"
prefix="${deps}/obs-studio-${version}-install"
archive="${deps}/obs-studio-${version}.tar.gz"
source_dir="${deps}/obs-studio-${version}"

build_obs() {
  mkdir -p "${deps}"

  if [[ ! -f "${archive}" ]]; then
    curl --fail --silent --show-error --location --output "${archive}" "${base_url}/${version}.tar.gz"
  fi

  echo "${expected_hash}  ${archive}" | sha256sum --check --strict -

  rm -rf "${source_dir}"
  mkdir -p "${source_dir}"
  tar --extract --gzip --strip-components=1 --directory "${source_dir}" --file "${archive}"

  cmake -S "${source_dir}" -B "${source_dir}/build" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX="${prefix}" \
    -DENABLE_PLUGINS=OFF \
    -DENABLE_UI=OFF \
    -DENABLE_FRONTEND=OFF \
    -DENABLE_SCRIPTING=OFF \
    -DENABLE_BROWSER=OFF \
    -DENABLE_WAYLAND=OFF \
    -DENABLE_PIPEWIRE=OFF \
    -Wno-dev

  cmake --build "${source_dir}/build" --parallel "${jobs}"
  cmake --install "${source_dir}/build"

  rm -rf "${source_dir}" "${archive}"
}

if [[ ! -f "${prefix}/lib/cmake/libobs/libobsConfig.cmake" ]]; then
  build_obs
fi

cd "${root}"

cmake --preset "${preset}" -DCMAKE_PREFIX_PATH="${prefix}"

# Одна цель вместо всей сборки (так картинки дока не ждут плагин целиком); модуль тогда не проверяется.
if [[ -n "${BUILD_TARGET:-}" ]]; then
  cmake --build --preset "${preset}" --parallel "${jobs}" --target "${BUILD_TARGET}"
  exit 0
fi

cmake --build --preset "${preset}" --parallel "${jobs}"
rm -rf "${root}/release/RelWithDebInfo"
cmake --install "build_${preset##*-}" --config RelWithDebInfo --prefix "${root}/release/RelWithDebInfo"

# Каждый символ libobs и obs-frontend-api, что зовёт плагин, есть в собранных библиотеках: иначе
# OBS не загрузил бы модуль.
mapfile -t modules < <(find "${root}/release/RelWithDebInfo" -name 'overlay-uz.so')

if [[ "${#modules[@]}" -ne 1 ]]; then
  echo "expected exactly one overlay-uz.so in release/RelWithDebInfo, found ${#modules[@]}" >&2
  exit 1
fi

module="${modules[0]}"
unresolved="$(LD_LIBRARY_PATH="${prefix}/lib" ldd -r "${module}" 2>&1 | grep 'undefined symbol' || true)"

if [[ -n "${unresolved}" ]]; then
  echo "${unresolved}" >&2
  echo "overlay-uz.so has undefined symbols" >&2
  exit 1
fi
