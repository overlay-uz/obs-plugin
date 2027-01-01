# Releases

Release notes of the overlay.uz plugin for OBS Studio, one section per version. A tag `v<version>` of this
repository takes its `## <version>` section as the notes of its GitHub release; the version equals `version` in
`buildspec.json`.

## 0.8.0

What changed since 0.7.2.

- **A safe start.** If OBS closes twice in a row while it is starting, the plugin leaves only its dock on, so that OBS
  opens. The dock says what happened, your scenes and settings stay in place, and «Try again» turns the plugin back on.
- **Donations come even when a service does not let our server in.** Taps and iDonate do not always answer a server in
  another country. Then the plugin gives our server a way through your internet, only to these two services: it checks
  the name of the service at the start of every connection. The plugin cannot see what is inside: the connection is
  encrypted between our server and the service. While OBS is
  closed, donations of such a service do not reach the overlay.
- **OBS closes and changes scene collections without a crash.** OBS deletes its scenes one after another and sometimes
  read one that was already gone; the plugin now holds them until OBS is done. A window or a menu of the plugin that is
  open when OBS closes no longer takes OBS down with it. Without internet OBS no longer waits for the plugin to close.
- **Settings survive a busy file.** When an antivirus or a backup holds the plugin's settings file, the plugin waits and
  never writes over what it could not read: the link to your account and your stream keys stay.
- **The dock rings when overlay.uz is lost.** If our server disappears in the middle of a stream, you hear it, and the
  dock says what is wrong. A server that was away before you opened OBS stays silent.
- **Skip never touches the next card.** The second click of SKIP belongs to the card you saw: when that card leaves by
  itself, the button asks again.
- **Less work for your computer.** The microphone is measured only while the overlay or the dashboard listens to it.

In testing, and only in accounts where overlay.uz has opened them:

- **The stream starts in every scene collection.** With Twitch Dual Format on, OBS refused to start the stream in a
  scene collection without our vertical canvas. The plugin now takes the canvas out of the profile there and brings Dual
  Format back with it. If you turn Dual Format on later, the window says that it starts working after a restart of OBS.
- **Stop means stop.** A platform that was still connecting when you pressed «Stop Streaming» no longer stays on air
  alone, and starting again right away no longer freezes OBS.
- **Clips from OBS.** While you stream, the plugin keeps the last two minutes in memory. After the stream it cuts the
  strongest moments into `.mp4` files, in the folder `overlay.uz` inside your OBS recording folder, without encoding
  them again. Nothing is uploaded, and the plugin never deletes a finished clip.
- **The transition and the camera filter of your look.** A look can put its own scene transition and camera filter into
  OBS, and takes them away when you change it.
- **A background that rests under the game.** While the game covers the whole background of the overlay, the background
  stands still and leaves the processor to the game.

### Русский

Что изменилось с 0.7.2.

- **Безопасный запуск.** Если OBS дважды подряд закрылся при запуске, плагин оставляет включённым только свой док, чтобы
  OBS открылся. Док говорит, что случилось, сцены и настройки остаются на месте, а кнопка «Попробовать снова» включает
  плагин обратно.
- **Донаты приходят, даже если сервис не пускает наш сервер.** Taps и iDonate не всегда отвечают серверу в другой
  стране. Тогда плагин даёт нашему серверу дорогу через ваш интернет, только к этим двум сервисам: в начале каждого
  соединения он сверяет имя сервиса. Что внутри, плагин не видит: соединение зашифровано между сервером и сервисом. Пока OBS закрыт, донаты такого сервиса в
  оверлей не приходят.
- **OBS закрывается и меняет коллекции сцен без сбоя.** OBS убирает сцены одну за другой и порой читал ту, которой уже
  нет; теперь плагин держит их, пока OBS не закончит. Окно или меню плагина, открытое, когда OBS закрывают, больше не
  роняет OBS. Без интернета OBS больше не ждёт плагин, чтобы закрыться.
- **Настройки переживают занятый файл.** Когда файл настроек плагина держит антивирус или резервная копия, плагин ждёт и
  не пишет поверх того, чего не прочитал: привязка к аккаунту и ключи трансляций остаются.
- **Док звучит, когда overlay.uz пропал.** Если наш сервер исчезает посреди эфира, вы это услышите, а док скажет, что
  случилось. Сервер, которого не было ещё до запуска OBS, молчит.
- **SKIP не трогает следующую карточку.** Второй клик относится к той карточке, что вы видели: ушла она сама — кнопка
  спросит заново.
- **Меньше работы компьютеру.** Микрофон измеряется, только пока его слушает оверлей или панель.

На проверке, и только в аккаунтах, где overlay.uz их открыл:

- **Эфир начинается в любой коллекции сцен.** С двойным форматом Twitch OBS не начинал эфир в коллекции без нашего
  вертикального холста. Теперь плагин сам убирает его из профиля и возвращает двойной формат вместе с холстом. Включили
  двойной формат позже — окно скажет, что он заработает после перезапуска OBS.
- **Стоп — значит стоп.** Площадка, что ещё соединялась, когда вы нажали «Остановить трансляцию», больше не остаётся в
  эфире одна, а новый старт сразу следом не подвешивает OBS.
- **Клипы из OBS.** Пока идёт эфир, плагин держит в памяти последние две минуты. После эфира он вырезает сильнейшие
  моменты в файлы `.mp4`, в папку `overlay.uz` внутри вашей папки записей OBS, без повторного кодирования. Никуда ничего
  не загружается, а готовый клип плагин не удаляет никогда.
- **Переход и фильтр камеры от оформления.** Оформление может поставить в OBS свой переход между сценами и свой фильтр
  камеры и убирает их, когда вы его меняете.
- **Фон, что отдыхает под игрой.** Пока игра закрывает фон оверлея целиком, он стоит и оставляет процессор игре.

## 0.7.2

What changed since 0.6.8 (0.6.9, 0.7.0 and 0.7.1 were never published).

- **OBS starts again.** 0.7.0 asked OBS for its stream output while OBS was still loading, and OBS 33 closed at start.
  The plugin now waits until OBS has finished loading before it reads the stream's output or service.
- **The vertical in its own dock, in testing.** The dock «overlay.uz · Vertical» shows the finished frame of the
  vertical canvas, the one your 9:16 platforms and Twitch Dual Format receive, without drawing the scene a second time.
  On its first show it stands right of the preview as wide as the 9:16 picture. Right-click it to fit the width again
  or to draw where TikTok, Shorts and Reels cover the picture with their buttons. With no camera and no game in the
  vertical it says so, with a «Configure» button that opens the vertical layout in the dashboard.
- **An own picture for YouTube, in testing.** When you multistream to Twitch and YouTube, Twitch's rules hide
  everything from YouTube in your main picture. A YouTube 16:9 platform in «Multistream & Vertical» can now get its
  «Own picture»: a second render of your scene where the overlay also shows YouTube's chat and events, encoded on your
  graphics card at the main stream's bitrate. If OBS rescales your output, or the graphics card refuses, YouTube gets
  the shared picture as before. A new dock, «overlay.uz · YouTube», shows that picture.

Both docks appear only in accounts where overlay.uz has opened them; for everyone else nothing changes but the fix.

### Русский

Что изменилось с 0.6.8 (0.6.9, 0.7.0 и 0.7.1 не выходили).

- **OBS снова запускается.** 0.7.0 спрашивала у OBS выход эфира, пока OBS ещё загружался, и OBS 33 закрывался на
  старте. Теперь плагин читает выход и сервис эфира только после того, как OBS загрузился.
- **Вертикаль в своём доке — на проверке.** Док «overlay.uz · Вертикаль» показывает готовый кадр вертикального холста —
  тот, что получают площадки 9:16 и двойной формат Twitch, — без второй отрисовки сцены. При первом показе он встаёт
  справа от превью шириной под картинку 9:16. Правый клик по нему снова подгоняет ширину или рисует, где TikTok,
  Shorts и Reels закрывают картинку кнопками. Если в вертикали нет ни камеры, ни игры, док скажет об этом и даст кнопку
  «Настроить», которая откроет вертикальную раскладку в панели.
- **Своя картинка для YouTube — на проверке.** Когда вы ведёте эфир на Twitch и YouTube разом, правила Twitch прячут из
  основной картинки всё, что пришло с YouTube. Площадка YouTube 16:9 в окне «Мультистрим и вертикаль» теперь может
  получить «Свою картинку»: вторую отрисовку сцены, где оверлей показывает и чат с событиями YouTube, с кодированием на
  видеокарте и битрейтом основного эфира. Если OBS масштабирует выход или видеокарта отказала, YouTube получает общую
  картинку, как раньше. Новый док «overlay.uz · YouTube» показывает эту картинку.

Оба дока появляются только в аккаунтах, где overlay.uz их открыл; у остальных меняется только исправление.

## 0.7.1

What changed since 0.6.8 (0.6.9 and 0.7.0 were never published).

- **OBS starts again.** 0.7.0 asked OBS for its stream output while OBS was still loading, and OBS 33 closed at start.
  The plugin now waits until OBS has finished loading before it reads the stream's output or service.
- **An own picture for YouTube, in testing.** When you multistream to Twitch and YouTube, Twitch's rules hide
  everything from YouTube in your main picture. A YouTube 16:9 platform in «Multistream & Vertical» can now get its
  «Own picture»: a second render of your scene where the overlay also shows YouTube's chat and events, encoded on your
  graphics card at the main stream's bitrate. If OBS rescales your output, or the graphics card refuses, YouTube gets
  the shared picture as before. A new dock, «overlay.uz · YouTube», shows that picture.
- **The vertical in its own dock, in testing.** The dock «overlay.uz · Vertical» shows the finished frame of the
  vertical canvas, the one your 9:16 platforms and Twitch Dual Format receive, without drawing the scene a second time.

Both docks appear only in accounts where overlay.uz has opened them; for everyone else nothing changes but the fix.

### Русский

Что изменилось с 0.6.8 (0.6.9 и 0.7.0 не выходили).

- **OBS снова запускается.** 0.7.0 спрашивала у OBS выход эфира, пока OBS ещё загружался, и OBS 33 закрывался на
  старте. Теперь плагин читает выход и сервис эфира только после того, как OBS загрузился.
- **Своя картинка для YouTube — на проверке.** Когда вы ведёте эфир на Twitch и YouTube разом, правила Twitch прячут из
  основной картинки всё, что пришло с YouTube. Площадка YouTube 16:9 в окне «Мультистрим и вертикаль» теперь может
  получить «Свою картинку»: вторую отрисовку сцены, где оверлей показывает и чат с событиями YouTube, с кодированием на
  видеокарте и битрейтом основного эфира. Если OBS масштабирует выход или видеокарта отказала, YouTube получает общую
  картинку, как раньше. Новый док «overlay.uz · YouTube» показывает эту картинку.
- **Вертикаль в своём доке — на проверке.** Док «overlay.uz · Вертикаль» показывает готовый кадр вертикального холста —
  тот, что получают площадки 9:16 и двойной формат Twitch, — без второй отрисовки сцены.

Оба дока появляются только в аккаунтах, где overlay.uz их открыл; у остальных меняется только исправление.

## 0.7.0

What changed since 0.6.8 (0.6.9 was never published).

- **An own picture for YouTube, in testing.** When you multistream to Twitch and YouTube, Twitch's rules hide
  everything from YouTube in your main picture. A YouTube 16:9 platform in «Multistream & Vertical» can now get its
  «Own picture»: a second render of your scene where the overlay also shows YouTube's chat and events, encoded on your
  graphics card at the main stream's bitrate. If OBS rescales your output, or the graphics card refuses, YouTube gets
  the shared picture as before. A new dock, «overlay.uz · YouTube», shows that picture.
- **The vertical in its own dock, in testing.** The dock «overlay.uz · Vertical» shows the finished frame of the
  vertical canvas, the one your 9:16 platforms and Twitch Dual Format receive, without drawing the scene a second time.

Both appear only in accounts where overlay.uz has opened them; for everyone else nothing changes.

### Русский

Что изменилось с 0.6.8 (0.6.9 не выходила).

- **Своя картинка для YouTube — на проверке.** Когда вы ведёте эфир на Twitch и YouTube разом, правила Twitch прячут из
  основной картинки всё, что пришло с YouTube. Площадка YouTube 16:9 в окне «Мультистрим и вертикаль» теперь может
  получить «Свою картинку»: вторую отрисовку сцены, где оверлей показывает и чат с событиями YouTube, с кодированием на
  видеокарте и битрейтом основного эфира. Если OBS масштабирует выход или видеокарта отказала, YouTube получает общую
  картинку, как раньше. Новый док «overlay.uz · YouTube» показывает эту картинку.
- **Вертикаль в своём доке — на проверке.** Док «overlay.uz · Вертикаль» показывает готовый кадр вертикального холста —
  тот, что получают площадки 9:16 и двойной формат Twitch, — без второй отрисовки сцены.

Обе возможности появляются только в аккаунтах, где overlay.uz их открыл; у остальных ничего не меняется.

## 0.6.9

What changed since 0.6.8.

- **The vertical in its own dock, in testing.** A new dock, «overlay.uz · Vertical», shows the finished frame of the
  vertical canvas, the one your 9:16 platforms and Twitch Dual Format receive, without drawing the scene a second time.
  It appears only in accounts where overlay.uz has opened it; for everyone else nothing changes.

### Русский

Что изменилось с 0.6.8.

- **Вертикаль в своём доке — на проверке.** Новый док «overlay.uz · Вертикаль» показывает готовый кадр вертикального
  холста — тот, что получают площадки 9:16 и двойной формат Twitch, — без второй отрисовки сцены. Он появляется только
  в аккаунтах, где overlay.uz его открыл; у остальных ничего не меняется.

## 0.6.8

What changed since 0.6.5 (0.6.6 and 0.6.7 were never published).

- **YouTube and Twitch only when connected.** A YouTube or Twitch platform in «Multistream & Vertical» can be added
  and turned on only once that platform is connected to your account in the overlay.uz dashboard: otherwise its chat,
  Super Chats and subscriptions would never reach your overlay. An own RTMP address that points to a YouTube or Twitch
  ingest server counts as that platform; any other address (Kick, VK, Telegram…) stays free. A platform that loses its
  connection does not start with the stream, and the window says why, with a «Connect in the dashboard» button.
- **«Configure» in the dock.** The «overlay.uz» dock has a «Configure» button that opens the «Dock in OBS» card of the
  dashboard in your browser: the dock's elements are chosen there.
- **Twitch keeps its server.** A Twitch target saved in «Multistream & Vertical» now keeps the server you chose,
  «Auto» or a Twitch ingest: it starts and turns on right away, without restarting OBS.
- **A clearer «Add» window.** A platform's window shows only its own rows: the server address only for your own
  RTMP platform, with a line on where to find it and that the key goes in its own field; the server list only for
  Twitch; YouTube needs nothing but its key. No label stands without its field any more.
- **A clearer uninstall.** The question about removing the plugin's settings names their folder; if the folder is not
  found, the uninstaller says where the settings usually live. Both remind that the link to your account is removed
  with «Unlink» in the dashboard (Connections → OBS).

### Русский

Что изменилось с 0.6.5 (0.6.6 и 0.6.7 не выходили).

- **YouTube и Twitch — только подключённые.** Площадку YouTube или Twitch в окне «Мультистрим и вертикаль» можно
  добавить и включить, только когда эта площадка подключена к вашему аккаунту в панели overlay.uz: иначе её чат, Super
  Chat и подписки не дошли бы до оверлея. Свой адрес RTMP на сервер приёма YouTube или Twitch считается той же
  площадкой; любой другой адрес (Kick, VK, Telegram…) свободен. Площадка, что потеряла подключение, не стартует с
  эфиром, а окно пишет почему и даёт кнопку «Подключить в панели».
- **«Настроить» в доке.** В доке «overlay.uz» есть кнопка «Настроить»: она открывает в браузере карточку «Док в OBS»
  панели — элементы дока выбираются там.
- **Twitch помнит свой сервер.** Цель Twitch, сохранённая в окне «Мультистрим и вертикаль», теперь хранит выбранный
  сервер — «Авто» или сервер приёма Twitch: она стартует и включается сразу, без перезапуска OBS.
- **Понятнее окно «Добавить».** Окно площадки показывает только её строки: адрес сервера — только у своей площадки
  RTMP, со строкой о том, где его взять и что ключ идёт в своё поле; список серверов — только у Twitch; YouTube нужен
  только ключ. Подписей без поля больше нет.
- **Понятнее удаление.** Вопрос об удалении настроек плагина называет их папку; если папки нет, программа удаления
  пишет, где настройки обычно лежат. Оба окна напоминают, что привязка к аккаунту снимается кнопкой «Отвязать» в
  панели (Подключения → OBS).

## 0.6.7

What changed since 0.6.5 (0.6.6 was never published).

- **YouTube and Twitch only when connected.** A YouTube or Twitch platform in «Multistream & Vertical» can be added
  and turned on only once that platform is connected to your account in the overlay.uz dashboard: otherwise its chat,
  Super Chats and subscriptions would never reach your overlay. An own RTMP address that points to a YouTube or Twitch
  ingest server counts as that platform; any other address (Kick, VK, Telegram…) stays free. A platform that loses its
  connection does not start with the stream, and the window says why, with a «Connect in the dashboard» button.
- **«Configure» in the dock.** The «overlay.uz» dock has a «Configure» button that opens the «Dock in OBS» card of the
  dashboard in your browser: the dock's elements are chosen there.
- **Twitch keeps its server.** A Twitch target saved in «Multistream & Vertical» now keeps the server you chose,
  «Auto» or a Twitch ingest: it starts and turns on right away, without restarting OBS.
- **A clearer uninstall.** The question about removing the plugin's settings names their folder; if the folder is not
  found, the uninstaller says where the settings usually live. Both remind that the link to your account is removed
  with «Unlink» in the dashboard (Connections → OBS).

### Русский

Что изменилось с 0.6.5 (0.6.6 не выходила).

- **YouTube и Twitch — только подключённые.** Площадку YouTube или Twitch в окне «Мультистрим и вертикаль» можно
  добавить и включить, только когда эта площадка подключена к вашему аккаунту в панели overlay.uz: иначе её чат, Super
  Chat и подписки не дошли бы до оверлея. Свой адрес RTMP на сервер приёма YouTube или Twitch считается той же
  площадкой; любой другой адрес (Kick, VK, Telegram…) свободен. Площадка, что потеряла подключение, не стартует с
  эфиром, а окно пишет почему и даёт кнопку «Подключить в панели».
- **«Настроить» в доке.** В доке «overlay.uz» есть кнопка «Настроить»: она открывает в браузере карточку «Док в OBS»
  панели — элементы дока выбираются там.
- **Twitch помнит свой сервер.** Цель Twitch, сохранённая в окне «Мультистрим и вертикаль», теперь хранит выбранный
  сервер — «Авто» или сервер приёма Twitch: она стартует и включается сразу, без перезапуска OBS.
- **Понятнее удаление.** Вопрос об удалении настроек плагина называет их папку; если папки нет, программа удаления
  пишет, где настройки обычно лежат. Оба окна напоминают, что привязка к аккаунту снимается кнопкой «Отвязать» в
  панели (Подключения → OBS).

## 0.6.5

What changed since 0.6.4.

- **Multistream & Vertical, by one name.** The button in OBS's «Controls» dock now reads «Multistream & Vertical»,
  like its neighbours «Studio Mode» and «Settings»; the window is «overlay.uz · Multistream & Vertical» and the Tools
  menu item «overlay.uz: Multistream & Vertical» — the same name as the section in the Health dock.
- **One background for both docks.** The «overlay.uz · Health» dock now sits on the same theme background as the
  «overlay.uz» dock, like OBS's own docks.

### Русский

Что изменилось с 0.6.4.

- **Мультистрим и вертикаль — одним именем.** Кнопка в доке OBS «Управление» теперь называется «Мультистрим и
  вертикаль», как её соседи «Режим студии» и «Настройки»; окно — «overlay.uz · Мультистрим и вертикаль», пункт меню
  «Сервис» — «overlay.uz: мультистрим и вертикаль»: так же, как раздел в доке «Здоровье».
- **Один фон у обоих доков.** Док «overlay.uz · Здоровье» лежит на том же фоне темы, что и док «overlay.uz», как доки
  самого OBS.

## 0.6.4

Everything since 0.5.2 (0.6.0, 0.6.1, 0.6.2 and 0.6.3 were not published).

- **Multistream from OBS.** Stream to YouTube and to your own RTMP(S) platform (Kick, VK, Telegram) as well, on the
  encoder of your main stream: no second encode. Enter the platforms and their stream keys once in the plugin's own
  window «overlay.uz · Platforms»: the **overlay.uz: platforms…** button in OBS's own «Controls» dock, right under
  «Settings», or Tools → «overlay.uz: platforms». The keys are sealed for your Windows user on this PC and never pass
  through overlay.uz, which only sees which platforms are live. Enabled platforms start when OBS goes live and stop
  when it stops, by themselves; while OBS is live the window only shows them: stop the stream to add or change a
  platform. If your main stream goes to YouTube, Twitch is offered as a second platform, with the same server list as
  OBS's own Stream settings (Auto and the regions); it takes H.264 only, since it shares the main encoder. A platform
  that is your main stream is shown greyed and never started twice. The window opens wide enough for each platform's
  line, with its state and bitrate on a second line, and it can be resized.
- **«Multistream & Vertical» in the Health dock.** While live, the «overlay.uz · Health» dock shows one line per
  output under «Stream health» — the main stream first, then each platform with its picture and measured bitrate,
  problems in the warning colour; off air the section is gone. The plugin draws it from its own outputs, so the
  server can't hide where your video goes.
- **Vertical canvas.** Your first 9:16 platform or Dual Format makes one 9:16 canvas «Overlay · Вертикаль» with the
  overlay.uz pages and your camera and game from the scene that is on air; nothing hidden from the main stream gets
  into it. It goes to YouTube as a 9:16 platform in the same window (YouTube shows it only together with the
  horizontal stream of the same broadcast: add its «default» key too; the window reminds you), and to Twitch through
  Dual Format, a switch in the same window that changes only while OBS is not live. After an OBS restart the canvas
  gets its video back and shows its picture by itself, with no dashboard action and even with no connection to
  overlay.uz, so the 9:16 platform never goes out black. The canvas comes up only when you use 9:16 (a 9:16 platform
  or Dual Format), and the first one sets it up by itself with no setup button; without them it costs nothing. Its
  two browser sources stay out of the Audio Mixer.
- **Two docks instead of seven.** «overlay.uz» holds everything you press on air — status, screens, actions, waiting
  donations, themes, sound, FIREWALL and CS2, each only when it has something to do; «overlay.uz · Health» holds what
  you glance at — pages, OBS sources, stream health, multistream, the camera, the mic and the totals, one line each
  while all is well. The old Donations, Scene, Totals, FIREWALL and Sound docks are gone from the Docks menu.
- **A new look for both docks.** They look like the overlay.uz dock: one background, section titles in capitals with
  thin dividers, a red «LIVE 1:42:12» badge, a coloured dot before each service, buttons two to a row, round switches
  that slide, donation cards with the amount in gold, compact number fields and larger, flat fold arrows. The colours
  follow your OBS theme, dark or light.
- **Waiting donations on top.** «Waiting donations» stands right under «Actions». It shows three cards in queue
  order; a «N more» line unfolds the rest, so even dozens of waiting donations never push the dock away.
- **Only where it's switched on.** Multistream and Dual Format appear only for accounts where overlay.uz has turned
  them on; until then the button, the section and the menu item stay out of the way.
- **What the plugin sends, said up front.** The installer opens with a page on what the plugin sends and where
  (overlay.uz only after you link this OBS; your stream to the platforms you add), that stream keys never leave your
  PC, the privacy policy and how to stop it. The repository's README has a «Code signing policy» section with the
  same privacy note.
- **Uninstall asks about the settings.** After removing the plugin, the uninstaller asks whether to remove its
  settings too — the link to overlay.uz and the sealed platform keys. The default is No, so a reinstall keeps the
  link; a silent uninstall keeps them without asking.
- **Whitelist edition 8**, within its limits.
- **Licences.** Two files adapt code of obs-multi-rtmp and Aitum Vertical and are GPL-2.0-only, so the plugin as a
  whole is GPL-2.0; see `THIRD-PARTY-NOTICES.txt`.

### Русский

Всё с 0.5.2 (0.6.0, 0.6.1, 0.6.2 и 0.6.3 не выходили).

- **Мультистрим из OBS.** Эфир идёт ещё и на YouTube и на свою RTMP(S)-площадку (Kick, VK, Telegram) на кодировщике
  основного эфира — второй кодировки нет. Площадки и их ключи трансляции вводятся один раз в окне плагина
  «overlay.uz · Площадки»: кнопка **overlay.uz: площадки…** в доке OBS «Управление», прямо под «Настройками», или
  «Сервис» → «overlay.uz: площадки». Ключи запечатаны для вашего пользователя Windows на этом ПК и не идут через
  overlay.uz, который видит только, какие площадки в эфире. Включённые площадки сами стартуют, когда OBS выходит в
  эфир, и гаснут вместе с ним; во время эфира окно только показывает их: чтобы добавить или изменить площадку,
  остановите эфир. Если основной эфир идёт на YouTube, второй площадкой предлагается Twitch, со списком серверов как
  в настройках потока OBS («Авто» и регионы); он берёт только H.264, потому что кодировщик общий с основным.
  Площадка основного эфира в окне серая и второй раз не стартует. Окно открывается достаточно широким для строки
  каждой площадки, её состояние и битрейт — второй строкой, а размер окна можно менять.
- **«Мультистрим и вертикаль» в доке «Здоровье».** В эфире док «overlay.uz · Здоровье» под «Здоровьем стрима»
  показывает по строке на выход: основной первым, затем каждая площадка с картинкой и измеренным битрейтом, беды —
  цветом предупреждения; вне эфира раздела нет. Его рисует сам плагин из своих выходов, поэтому сервер не может
  спрятать, куда уходит видео.
- **Вертикальный холст.** Первая площадка 9:16 или двойной формат делает один холст 9:16 «Overlay · Вертикаль» со
  страницами overlay.uz и вашими камерой и игрой из сцены, что идёт в эфир: спрятанное от основного эфира в него не
  попадёт. На YouTube он уходит площадкой 9:16 в том же окне (YouTube показывает его только вместе с горизонтальной
  трансляцией той же трансляции: добавьте и её ключ «default», окно напомнит), в Twitch — двойным форматом, флажком в
  том же окне, который меняется только вне эфира. После перезапуска OBS холст сам возвращает себе видео, и площадка
  9:16 выходит в эфир без действий в панели и даже без связи с overlay.uz — не чёрной. Холст поднимается, только
  когда 9:16 нужна (площадка 9:16 или двойной формат), первая сама ставит его, без кнопки настройки; без них он
  ничего не стоит. Два его браузерных источника не мешают в микшере звука.
- **Два дока вместо семи.** «overlay.uz» — всё, что нажимают в эфире: статус, экраны, действия, ждущие донаты,
  темы, звук, FIREWALL и CS2, каждое только когда оно по делу; «overlay.uz · Здоровье» — то, на что поглядывают:
  страницы, источники OBS, здоровье стрима, мультистрим, камера, микрофон и итоги, по строке, пока всё в порядке.
  Прежних доков «Донаты», «Сцена», «Итоги», FIREWALL и «Звук» в меню «Док-панели» больше нет.
- **Новый вид обоих доков.** Они выглядят как док overlay.uz: один фон, подписи разделов капсом с тонкими линиями,
  красный значок «LIVE 1:42:12», цветная точка у каждой службы, кнопки по две в ряд, круглые переключатели с плавным
  ходом, карточки донатов с суммой золотом, короткие поля чисел и крупнее плоские стрелки сворачивания. Цвета следуют
  теме OBS, тёмной или светлой.
- **Ждущие донаты наверху.** «Ждут решения» стоит сразу под «Действиями». Видны три карточки по очереди, остальные
  раскрывает строка «ещё N», и даже десятки ждущих не уводят док вниз.
- **Только там, где включено.** Мультистрим и двойной формат видны только аккаунтам, где overlay.uz их включил; до
  тех пор кнопка, раздел и пункт меню не мешают.
- **Что передаёт плагин — сразу.** Установщик открывается страницей о том, что плагин передаёт и куда (в overlay.uz —
  только после привязки этого OBS; эфир — на площадки, которые вы добавили), что ключи трансляции не покидают ПК,
  ссылкой на политику конфиденциальности и о том, как это остановить. В README репозитория — раздел «Политика подписи
  кода» с тем же текстом о конфиденциальности.
- **Удаление спрашивает о настройках.** Убрав плагин, программа удаления спрашивает, убрать ли и его настройки —
  привязку к overlay.uz и зашифрованные ключи площадок. По умолчанию «Нет», и переустановка сохраняет привязку; тихое
  удаление оставляет их, не спрашивая.
- **Белый список, редакция 8**, в своих пределах.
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
