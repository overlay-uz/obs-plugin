# Releases

Release notes of the overlay.uz plugin for OBS Studio, one section per version. A tag `v<version>` of this
repository takes its `## <version>` section as the notes of its GitHub release; the version equals `version` in
`buildspec.json`.

## 0.5.2

Small fixes after the first public release.

- **Smooth camera frame.** The camera frame follows a camera you move in OBS smoothly again, without jerks.
- **Hidden camera, hidden frame.** A camera you hide with the eye in OBS hides its frame too. «NO SIGNAL» shows only
  when the camera is visible but sends no picture.
- **Clearer installer.** When OBS is open, the installer says plainly: close OBS Studio, then press OK.
- **Repository.** The repository now carries the Russian README and the release steps.

### Русский

Небольшие исправления после первого открытого выпуска.

- **Плавная рамка камеры.** Рамка снова плавно, без рывков, едет за камерой, которую вы двигаете в OBS.
- **Скрытая камера — скрытая рамка.** Камера, скрытая «глазом» в OBS, прячет и свою рамку. «NO SIGNAL» рамка пишет,
  только когда камера видна, но картинки нет.
- **Понятный установщик.** Если OBS открыт, установщик прямо просит закрыть OBS Studio и нажать «OK».
- **Репозиторий.** В репозитории теперь есть README на русском и шаги выпуска.

## 0.5.1

The first public release of the plugin for OBS Studio 32 and 33 on Windows x64.

- **Link OBS in one click.** Press «Link» in the plugin's dock, confirm in your browser, and the dock appears in
  OBS. The plugin only talks to overlay.uz and never sees your stream key.
- **Native docks.** Live, donations, scene and health docks drawn in OBS's own theme and language (Russian or
  English); totals, FIREWALL and sound docks are there to turn on.
- **Set up the scene.** «Put into OBS» in the dashboard places the overlay.uz background and overlay sources into
  the scene you pick, full canvas. Sources of the same name that are not ours are never touched.
- **Installer.** Installs into `%ProgramData%\obs-studio\plugins\overlay-uz\` in both of OBS's folder layouts, so
  updating OBS from 32 to 33 needs no reinstall. It waits while OBS is open, removes a copy installed by hand into
  the OBS folder and stops with its path if it cannot. Uninstall it from Windows «Apps». Uninstalling keeps the
  device link: unlink the device in the dashboard.
- **Safer by design.** The plugin runs only the OBS requests on its whitelist (edition 6), within their limits. A
  request that names a source both by name and by uuid is refused. The camera's signal check reads 144 brightness
  numbers of a camera (a video capture device, a Blackmagic card or an NDI stream) that OBS already shows, never a picture of another source.
- **Calmer when things go wrong.** The microphone meter stays off until the server names an input. A busy pairing
  desk says «try again in a minute» instead of «check your internet». Refused requests are counted in the OBS log
  once a minute instead of line by line. A second copy of the plugin refuses to load.
- **Licences.** GPL-2.0 or later; `LICENSE` and `THIRD-PARTY-NOTICES.txt` come with the zip and the installer.

### Русский

Первый открытый выпуск плагина для OBS Studio 32 и 33 под Windows x64.

- **Привязка в один клик.** Нажмите «Привязать» в доке плагина, подтвердите в браузере — и док появится в OBS.
  Плагин говорит только с overlay.uz и никогда не видит ключ трансляции.
- **Родные доки.** Доки эфира, донатов, сцены и здоровья — в теме и на языке OBS (русский или английский); доки
  итогов, FIREWALL и звука можно включить.
- **Сцена сама.** Кнопка «Поставить в OBS» в панели ставит фон и оверлей overlay.uz в выбранную сцену, во весь
  холст. Чужие источники с тем же именем плагин не трогает.
- **Установщик.** Ставит плагин в `%ProgramData%\obs-studio\plugins\overlay-uz\` в обоих видах папок OBS, так что
  обновление OBS с 32 на 33 не требует переустановки. Ждёт, пока OBS открыт, убирает копию, поставленную раньше
  руками в папку OBS, а если не может — называет её путь и останавливается. Удаляется через «Приложения» Windows;
  привязка устройства при этом остаётся, отвязать его можно в панели.
- **Безопасность.** Плагин выполняет только запросы OBS из своего белого списка (редакция 6) и в их пределах.
  Запрос, где источник назван и именем, и uuid, получает отказ. Проверка сигнала камеры читает 144 числа яркости
  камеры (устройства захвата видео, карты Blackmagic или потока NDI), которую OBS уже показывает, и никогда — картинку другого источника.
- **Спокойнее при сбоях.** Измеритель микрофона молчит, пока сервер не назовёт вход. Занятый стол привязки говорит
  «попробуйте через минуту», а не «проверьте интернет». Отказы запросам в журнале OBS считаются раз в минуту, а не
  строкой на каждый. Вторая копия плагина не загружается.
- **Лицензии.** GPL-2.0 или новее; `LICENSE` и `THIRD-PARTY-NOTICES.txt` лежат в zip и в установщике.
