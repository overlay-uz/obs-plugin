# Releases

Release notes of the overlay.uz plugin for OBS Studio, one section per version. A tag `v<version>` of this
repository takes its `## <version>` section as the notes of its GitHub release; the version equals `version` in
`buildspec.json`.

## 0.6.0

- **Multistream.** Stream to YouTube and to your own RTMP(S) platform (Kick, VK, Telegram) as well, on the encoder
  of your main stream: no second encode. Each platform added in the dashboard asks once in a window of the plugin,
  with its host and the last four signs of the key, and goes out only after «Allow». The dock shows «Also live on:
  …». Targets stop by themselves when the stream ends or fails, the profile or scene collection changes, or OBS
  closes. Stream keys never reach the disk.
- **Vertical canvas.** «Put the vertical into OBS» in the dashboard makes one 9:16 canvas «Overlay · Вертикаль»
  with the overlay.uz pages and your camera and game from the scene that is on air; nothing hidden from the main
  stream gets into it. It goes to YouTube as a second target, and to Twitch through Dual Format of enhanced
  broadcasting, which the plugin turns on and back off only in the profile it changed.
- **Two docks instead of seven.** «overlay.uz» holds everything you press on air — status, screens, actions, themes,
  waiting donations, sound, FIREWALL and CS2, each only when it has something to do; «overlay.uz · Health» holds
  what you glance at — pages, OBS sources, stream health, the camera, the mic and the totals, one line each while all
  is well. The old Donations, Scene, Totals, FIREWALL and Sound docks are gone from the Docks menu.
- **Whitelist edition 7**: the new own requests, within their limits.
- **Licences.** Two files adapt code of obs-multi-rtmp and Aitum Vertical and are GPL-2.0-only, so the plugin as a
  whole is GPL-2.0; see `THIRD-PARTY-NOTICES.txt`.

### Русский

- **Мультистрим.** Эфир идёт ещё и на YouTube и на свою RTMP(S)-площадку (Kick, VK, Telegram) на кодировщике
  основного эфира — второй кодировки нет. Каждая площадка из панели один раз спрашивает в окне плагина, с её хостом
  и последними четырьмя знаками ключа, и уходит только после «Разрешить». Док пишет «Идёт также на: …». Цели гаснут
  сами, когда эфир кончается или падает, меняются профиль или коллекция сцен или закрывается OBS. Ключи трансляции
  на диск не попадают.
- **Вертикальный холст.** «Поставить вертикаль в OBS» в панели делает один холст 9:16 «Overlay · Вертикаль» со
  страницами overlay.uz и вашими камерой и игрой из сцены, что идёт в эфир: спрятанное от основного эфира в него не
  попадёт. На YouTube он уходит второй целью, в Twitch — двойным форматом улучшенного вещания, который плагин
  включает и выключает только в том профиле, где менял его сам.
- **Два дока вместо семи.** «overlay.uz» — всё, что нажимают в эфире: статус, экраны, действия, темы, ждущие
  донаты, звук, FIREWALL и CS2, каждое только когда оно по делу; «overlay.uz · Здоровье» — то, на что поглядывают:
  страницы, источники OBS, здоровье стрима, камера, микрофон и итоги, по строке, пока всё в порядке. Прежних доков
  «Донаты», «Сцена», «Итоги», FIREWALL и «Звук» в меню «Док-панели» больше нет.
- **Белый список, редакция 7**: новые свои запросы, в своих пределах.
- **Лицензии.** Два файла взяты по образцу obs-multi-rtmp и Aitum Vertical и остаются GPL-2.0-only, поэтому плагин
  целиком — GPL-2.0; см. `THIRD-PARTY-NOTICES.txt`.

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
