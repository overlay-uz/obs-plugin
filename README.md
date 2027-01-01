# overlay.uz plugin for OBS

English · [Русский](README.ru.md)

## What is it?

This plugin connects your OBS to [overlay.uz](https://overlay.uz), a stream overlay that runs on our site. Once it is
linked, overlay.uz control panels appear right inside OBS as docks: the stream, donations, the scene, sound and more.
The overlay can also work with your scenes, so you set things up once on the site.

## What you need

- Windows.
- OBS 32 or 33.
- An overlay.uz account (by invitation for now).

## How to install

1. Download [`overlay-uz-windows-x64-installer.exe`](../../releases/latest/download/overlay-uz-windows-x64-installer.exe)
   from the [latest release](../../releases/latest).
2. Close OBS.
3. Run the installer and follow its steps.

The installer is not signed yet, so Windows SmartScreen may warn you. Choose **More info → Run anyway**. Each release
lists the SHA-256 of its files in `SHA256SUMS.txt`, so you can check the download first.

## How to link it to your account

1. Open OBS. Find the overlay.uz dock and press **Link**. Your browser opens overlay.uz.
2. Sign in if asked. Check the OBS and plugin versions in the window and confirm.
3. The window closes, and the overlay.uz docks appear in OBS.

Confirm only if you pressed **Link** in your own OBS just now. If someone sends you a link to confirm, do not.

## Something is wrong?

**The docks did not appear.** Open the **Docks** menu in OBS and turn on the overlay.uz docks. If they are not
listed, restart OBS. Still nothing: run the installer again.

**The plugin says there is no connection.** Check your internet. The plugin reconnects by itself after a drop. If
the dock asks to link again, the device was unlinked in the dashboard: press **Link** again.

**How do I update?** Close OBS, download the new installer from the latest release and run it. Your link stays.

**How do I uninstall?** Windows **Settings → Apps**, find overlay.uz and remove it. It asks whether to remove the
plugin's settings too (the link and the sealed platform keys); say **No** to keep the link for a reinstall.

**How do I unlink?** In the overlay.uz dashboard: **Connections → the OBS card → Unlink**. The docks in OBS go back to the **Link**
button.

## Is it safe?

- The plugin does only the actions in OBS that it is allowed to do. Everything else it refuses.
- It never reads your stream key and never sends a picture of any source. To place the camera, it reads only 144
  brightness numbers (a 16×9 grid) of the camera that is on air.
- It keeps no overlay.uz secrets on your computer. It keeps only its own key for your link, and you can revoke it
  in the dashboard.

## Code signing policy

Free code signing provided by [SignPath.io](https://about.signpath.io), certificate by [SignPath Foundation](https://signpath.org).

- Committers and reviewers: [Members team](https://github.com/orgs/overlay-uz/teams/members)
- Approvers: [Owners](https://github.com/orgs/overlay-uz/people?query=role%3Aowner)

Every release is built by GitHub Actions from a tagged commit of this repository, and each signing request is approved
by hand.

### Privacy

This plugin connects to overlay.uz only after you press **Link** in its dock, and stays connected once you confirm the
link in the overlay.uz dashboard; it streams to the platforms you add in its «Multistream & Vertical» window. It sends
overlay.uz the state of your OBS (scenes, sources, stream health) and of your streams (which platforms are live, their
address host and bitrate), never your stream keys; while overlay.uz shows them, also your microphone level and 144
brightness numbers of the camera that is on air, never a picture. With «Clips from OBS» turned on, it keeps the last
two minutes of your stream in memory and saves the best moments as files on this computer; overlay.uz learns only
their length, size, age and state, never the video or a file name. It does not transfer information to other networked
systems unless you ask it to. See the [overlay.uz privacy policy](https://overlay.uz/en/privacy/). To stop it, unlink
this OBS in the dashboard or uninstall the plugin.

## For developers

### How it is built

- `src/core`: the logic without OBS (the whitelist, limits, the event filter, the native dock's view), with a test
  next to each module, run with g++.
- `src/obs`: the part that talks to OBS: the docks in Qt, the link to the server through the libcurl OBS ships, the
  obs-websocket API.

The plugin comes from the official [obs-plugintemplate](https://github.com/obsproject/obs-plugintemplate) and builds
against OBS 32.0.4 and the Qt 6 of obs-deps 2025-08-23 (`buildspec.json`), so one build loads in OBS 32 and 33.

### Security model

- The plugin dials out to `app.overlay.uz` over one WebSocket with its device token. It opens no port.
- It runs only the obs-websocket requests on its whitelist, within their argument limits. A request outside the
  list answers 900, one outside its limits 903. `GetStreamServiceSettings` and `GetSourceScreenshot` are never on the
  list, so even a broken-into server gets neither the stream key nor a picture of a source.
- Only listed events leave OBS, filtered so that no other widget's settings go along.
- The rules live in `src/core` under tests.

### Build

- **Windows x64**: `.github/workflows/build.yml` builds on a tag `v*` (or by hand), packs the zip, builds the
  installer with Inno Setup 6 (`installer/overlay-uz.iss`) and creates a draft release with the notes of
  `RELEASE.md`, the installer, the zip and `SHA256SUMS.txt`. The zip is the same plugin for a manual install into
  `C:\ProgramData\obs-studio\plugins\`. The steps of a release: `RELEASING.md`.
- **Linux**: a compile check only, there is no working Linux plugin yet. `bash .github/scripts/build-ubuntu.sh` in
  Debian 13 with Qt 6.8, or `bash .github/scripts/docker-linux-build.sh` in a container.

### Tests and format

- Core tests: `bash src/core/test.sh` with g++ and nlohmann/json (`apt install nlohmann-json3-dev`, or
  `NLOHMANN_INCLUDE=/path/to/include`).
- Format: `clang-format-19 --dry-run --Werror src/*.cpp src/core/*.cpp src/core/*.hpp src/obs/*.cpp src/obs/*.hpp`.

### About this repository

This is a mirror. The plugin is developed together with the rest of overlay.uz, and each release lands here as one
commit with its tag. Issues are welcome. Pull requests are not accepted, because the code lives in the main project.

Code comments are in Russian.

### License

The sources are GPL-2.0 or later, as obs-plugintemplate and OBS: see `LICENSE`. Two files adapt code of GPL-2.0-only
works and are GPL-2.0-only themselves: `src/obs/multistream_output.cpp` (obs-multi-rtmp, Aitum Vertical) and
`src/obs/vertical_canvas.cpp` (Aitum Vertical). The plugin as a whole is therefore distributed under GPL-2.0.
Copyright © overlay.uz.

The source of every release is its tagged commit in this repository (`vX.Y.Z`): the commit the installer was built
from, also attached to the release as GitHub's source archives. Third-party code keeps its own licence (nlohmann/json,
MIT): its notices ship next to `LICENSE` in the zip, in the installer and with every release.
