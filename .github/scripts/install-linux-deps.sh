#!/usr/bin/env bash
# Системные пакеты сборки плагина под Linux на Debian 13 (Qt 6.8, GCC 14): их ставят и задача
# `linux` в .github/workflows/plugin.yml, и разработчик в контейнере debian:13 (см.
# книга overlay.uz о плагине «Сборка под Linux»). Запускается от root, без sudo.
set -euo pipefail

export DEBIAN_FRONTEND=noninteractive

apt-get update -qq
apt-get install -y -qq --no-install-recommends \
  build-essential cmake ninja-build pkg-config ca-certificates curl jq ccache git zstd \
  extra-cmake-modules uthash-dev nlohmann-json3-dev qt6-base-dev \
  libavcodec-dev libavdevice-dev libavfilter-dev libavformat-dev libavutil-dev \
  libswresample-dev libswscale-dev libx11-dev libx11-xcb-dev libxcb1-dev \
  libxcb-xinput-dev libxcb-randr0-dev libxcb-shm0-dev libxcb-xfixes0-dev \
  libxcb-composite0-dev libxcomposite-dev libxinerama-dev libgl1-mesa-dev libglvnd-dev \
  libcurl4-openssl-dev libjansson-dev uuid-dev zlib1g-dev libpulse-dev libasound2-dev \
  libsimde-dev libwayland-dev libpci-dev libudev-dev libva-dev libdrm-dev \
  libxkbcommon-dev libx264-dev libmbedtls-dev libfontconfig-dev libfreetype-dev \
  libsrt-openssl-dev librist-dev
