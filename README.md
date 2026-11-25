# overlay.uz plugin for OBS

The OBS Studio plugin of [overlay.uz](https://overlay.uz), a hosted stream overlay. It adds the overlay.uz docks to
OBS, links OBS to your overlay.uz account and lets the overlay work with your scenes. The overlay itself runs on
overlay.uz: the plugin keeps no product secret, only its own device token.

What it does:

- adds the overlay.uz docks: before linking, a dock with a **Link** button; after it, native OBS docks (stream,
  donations, scene, health, totals, FIREWALL, sound) drawn in your OBS theme;
- keeps one WebSocket link to `app.overlay.uz` with its device token and comes back after a drop;
- runs only the obs-websocket requests on its whitelist, within their limits, and forwards a filtered set of events;
- hands the microphone level to the overlay page inside OBS, without a trip over the network.

## Install (Windows, OBS 32 and 33)

1. Close OBS.
2. Download `overlay-uz-<version>-windows-x64-installer.exe` from the latest
   [release](../../releases/latest) and run it. The installer is not signed yet: if Windows SmartScreen warns, choose
   **More info → Run anyway**.
3. The installer puts the plugin into `%ProgramData%\obs-studio\plugins\overlay-uz\` in the layout your OBS
   expects and removes an older copy unpacked by hand. Uninstall it from Windows **Apps**.

The zip next to the installer is the same plugin for a manual install: unpack it into
`C:\ProgramData\obs-studio\plugins\`.

## Link to your account

1. Open OBS. In the overlay.uz dock press **Link**: your browser opens overlay.uz.
2. Sign in if asked, check the OBS and plugin versions in the window and confirm.
3. The window closes and the docks appear in OBS. Unlink the device from the overlay.uz dashboard.

Confirm only a link you have just started from your own OBS.

## Build

The plugin is built from the official [obs-plugintemplate](https://github.com/obsproject/obs-plugintemplate) against
OBS 32.0.4 and the Qt 6 of obs-deps 2025-08-23 (`buildspec.json`), so one build loads in OBS 32 and 33.

- **Windows x64**: `.github/workflows/build.yml` builds it on a tag `v*` (or by hand), packs the zip, builds the
  installer with Inno Setup 6 (`installer/overlay-uz.iss`) and creates a draft release with the notes of `RELEASE.md`.
- **Linux**: a compile check only (no working Linux plugin yet): `bash .github/scripts/build-ubuntu.sh` in Debian 13
  with Qt 6.8, or `bash .github/scripts/docker-linux-build.sh` in a container.
- **Core tests** (the code without OBS): `bash src/core/test.sh` with g++ and nlohmann/json
  (`apt install nlohmann-json3-dev`, or `NLOHMANN_INCLUDE=/path/to/include`).
- **Format**: `clang-format-19 --dry-run --Werror src/*.cpp src/core/*.cpp src/core/*.hpp src/obs/*.cpp src/obs/*.hpp`.

This repository is a mirror: the plugin is developed with the rest of overlay.uz and each release lands here as one
commit with its tag. Code comments are in Russian.

## License

GPL-2.0, as obs-plugintemplate: see `LICENSE`.

## По-русски

Плагин overlay.uz для OBS 32 и 33: добавляет доки overlay.uz и связывает OBS с вашим аккаунтом на
[overlay.uz](https://overlay.uz).

1. Закройте OBS, скачайте установщик `overlay-uz-<версия>-windows-x64-installer.exe` из последнего
   [выпуска](../../releases/latest) и запустите. Установщик пока без подписи: если Windows предупредит, нажмите
   **Подробнее → Выполнить в любом случае**.
2. Откройте OBS и в доке overlay.uz нажмите **Привязать**, войдите в браузере и подтвердите. Подтверждайте, только
   если сами только что нажали «Привязать» в своём OBS.
3. Отвязать устройство можно в панели overlay.uz.

Сборка — в разделе «Build» выше, лицензия — GPL-2.0.
