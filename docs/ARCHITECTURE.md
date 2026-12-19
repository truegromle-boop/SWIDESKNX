# DeskNX: архитектура (v1.8.11)

Документ описывает фактическое устройство проекта в версии 1.8.11 и честно
отмечает, что ещё остаётся техническим долгом (см. `docs/MASTER_PLAN.md`).

## 1. Слои

```
main.cpp (libnx: framebuffer, 60 Hz pacing, present)
   │
   ├── Platform (source/platform.h) ── абстрактный контракт
   │      ├── SwitchPlatform (source/platform_switch.cpp) — libnx/curl/SD
   │      └── HostPlatform (tools/host_platform.{h,cpp}) — симуляция для host-тестов
   │
   └── App (source/app.h, app.cpp, app_nav.cpp, tools_ui.cpp, sgdb_ui.cpp, profiles_ui.cpp)
          ├── модель/конфиг: model.h, config.cpp (nlohmann::json, схема v2), resource_limits.h (бюджеты)
          ├── состояние UI, навигация контроллером/тачем, переходы (motion.cpp)
          ├── рендер: render_common/desktop/library/settings/overlays.cpp, tools_render.cpp
          │      ├── Canvas (gfx.cpp/h) — программный RGBA-рендерер 1280×720
          │      ├── TextRenderer (text.cpp/h) — stb_truetype, Inter + custom .ttf, uiScale
          │      ├── ui_draw.h — SDF-скругления, градиенты, тени, дуги
          │      ├── ui_layout.h — единые RectF для топбара, дока, библиотеки, настроек
          │      └── theme.h/theme.cpp — палитры, обои, акценты, WCAG-выбор onAccent
          └── SteamGridDB: sgdb_ui.cpp (UI) + worker в platform_switch.cpp
                 + include/desknx/SteamGridDbClient.hpp + steamgriddb_client.cpp (HTTP)
                 + include/desknx/SteamGridDbParse.hpp + source/sgdb_parse.cpp (JSON)
```

- **UI-поток один.** `App::frame()` вызывается из `main.cpp` с шагом 60 Гц; тяжёлые
  операции (скан, декодирование иконок, сеть) разбиты на шаги или вынесены.
- **`main.cpp`** владеет окном/фреймбуфером, замерами производительности
  (`main: perf ...`), презентацией кадра и корректным завершением. В лог пишутся
  версия и build id (`main: start version=... build=...`).
- **`Platform`** изолирует всё платформенное: сервисы, SD, сканеры, конфиг-IO,
  профили, запуск, сеть, кэш-статистику, lifecycle-события (`pollLifecycle`),
  интеграцию с `hbmenu.nro` и boot guard. Host-реализация повторяет контракт для
  сценариев, но **не является эмулятором** — поведение libnx проверяется только
  на консоли.

## 2. Жизненный цикл приложения

1. `platform_.init()`: сервисы libnx (ошибки логируются, приложение продолжает
   работу с «Недоступно»), каталоги `sdmc:/switch/DeskNX`, уборка брошенных
   `.tmp` в кэше/обложках, сброс состояния сети.
2. **Boot guard.** `App::init()` читает `boot.state`; при `<3` увеличивает
   счётчик и грузит конфиг как обычно. При `>=3` — безопасный режим: активный
   конфиг переносится в `config.json.crash`, загружаются дефолты, показывается
   тост. После 2 секунд здоровой работы (или при штатном `shutdown()`) счётчик
   удаляется; нормальный выход тоже помечает запуск успешным.
3. **Первый запуск.** После выбора шрифта/палитры и профилей, если
   `config.firstRun && !safeMode`, открывается онбординг (`Overlay::Onboarding`:
   язык, тема, масштаб UI). После сканирования `autoPopulateFirstRun()` ставит
   до 6 игр/Homebrew (3×`2×2` сверху и 3×`2×1` снизу); виджеты автоматически не
   добавляются. Если сканирование ещё не завершилось — стол заполнится по его
   окончании.
4. **Основной цикл.** `App::frame`: опрос lifecycle-событий (`pollLifecycle`),
   обновление часов/системы (раз в 1 с / 4 с),
   шаг сканера (бюджет ~3 мс/кадр), декодирование иконок в простое (>0.3 с без
   ввода), опрос SGDB-воркера, обновление гиро-параллакса (`updateParallax`,
   `Platform::readMotion`), ввод/навигация, отрисовка (кэши фона с оверсканом,
   прозрачного слоя карточек стола, спрайтов карточек библиотеки, топбара),
   компоновка перехода (`motion.cpp`), отложенная запись конфига в простое.
   Сессионная телеметрия кадров (avg/p95/max работы, число кадров >20 мс)
   доступна в диагностике.
   **Lifecycle (1.8.0):** `SwitchPlatform::pollLifecycle()` сравнивает
   `appletGetFocusState`, `appletGetOperationMode` и `appletGetPerformanceMode`
   с базой из `init()` и возвращает битовую маску `LifecycleFocusLost/Gained`,
   `LifecycleDocked/Handheld`, `LifecyclePerformanceChanged`. `App::applyLifecycle`
   на возврат из HOME/сна или смену дока перечитывает часы и систему (обычный
   возврат/смена дока — сразу), сбрасывает базу гироскопа и плавный параллакс
   (перецентровка после смены положения), сбрасывает touch-жесты и для
   **незаблокированного** UI проглатывает один кадр ввода, запоминая
   удерживаемые кнопки в `prevHeld_`, чтобы «залипшая» A/B не запустила плитку
   на первом видимом кадре. Логи: `app: lifecycle resumed`, `mode=docked/handheld`.
   **Wake (1.8.3, 1.8.8):** добавлен `LifecycleWake` — в host-режиме он приходит
   с сообщением 26 (и при пробуждении из сна через HOME), в NRO-режиме — при
   паузе между кадрами ≥3 с (сон/возврат из другого приложения). Если включён
   `config.lockScreen`, `App::applyLifecycle` сразу вызывает `lockNow("wake")`.
   С 1.8.8 wake-серия длится 0.5 с (`wakeBurstUntil_`): повторные
   `FocusGained/Docked/Handheld` в этом окне относятся к тому же пробуждению,
   не выставляют `swallowInput`/`prevHeld_` заново, не запускают второй полный
   опрос и не могут проглотить свежее нажатие. Полный `refreshSystem(true)` на
   самом wake-кадре не выполняется: он откладывается на ~0.35 с
   (`wakeRefreshPending_/wakeRefreshDelay_`) и запускается только когда нет
   активного перехода/выхода с замка и (`!locked_` или `lockAnim_ >= 1`), чтобы
   первый кадр замка/рабочего стола рисовался с кэшированными данными; в лог
   пишется `app: wake first_frame work_ms=... lock=...`. На кадре swallow
   `updateLock` больше не делает ранний `return`: кнопочные фронты этого кадра
   игнорируются (удержанная из сна кнопка не разблокирует), а свежий
   `touchDown` всегда взводит `lockTouchArmed_`, чтобы `touchUp` на следующем
   кадре разблокировал; `touchHeld` без `touchDown` (палец лежал через сон)
   взвод не даёт. `updateLock` всегда синхронизирует `prevHeld_`. В qlaunch
   `qlSetForeground(true)` сбрасывает залипший `qlSleeping_` (и при необходимости
   выставляет `LifecycleWake`), `qlHandleHomeRequest` при уже foreground-DeskNX
   выдаёт `qlHomePressPending_` — одно-кадровый бит `Btn::Home`; `pollInput`
   также помечает `Btn::Extra` любые непокрытые кнопки контроллера (SL/SR,
   дополнительные кнопки), и оба бита считаются «любой кнопкой» на замке без
   пароля. Лог пробуждения: `qlaunch: wake foreground=... focus=...`,
   `qlaunch: wake flag cleared by foreground`.
5. **Выход.** `App::shutdown()`: пометка здорового запуска, отмена SGDB, сброс
   несохранённого конфига, `platform_.shutdown()` (отмена/join воркера, затем
   `curl_global_cleanup`, `socketExit`, выход из сервисов).

## 3. Потокобезопасность и SteamGridDB-воркер

- Сеть выполняется в отдельном libnx-потоке со статическим стеком `0x80000`
  (`alignas(0x1000)`), приоритет `0x30`, ядро `-2`.
- Главный поток создаёт `std::shared_ptr<SgdbThreadState>` (задание, базовые
  списки, `SgdbSnapshot result`, `std::shared_ptr<SgdbCancelToken>`, флаг `done`).
  Поток получает только указатель на это состояние и **не обращается к
  `SwitchPlatform`**; после `runSgdbJob` выставляет `done` с release-семантикой.
- `sgdbPoll()` (вызывается каждый кадр, даже при закрытом пикере) проверяет
  `done`, делает `threadWaitForExit` + `threadClose`, копирует результат в
  `sgdbSnap_`. При закрытии оверлея во время запроса выставляется токен отмены
  (`CancelCheck` подключён к поиску, ассетам, скачиванию превью/обложки);
  UI не блокируется, поток будет присоединён при следующем poll/старте/выходе.
- Новый запрос **вытесняет** старый: отмена + join + запуск нового; ошибки
  «previous request is still running» больше нет. Ошибки хранятся как
  локализованный текст + `errorCode`; в лог пишутся стадия, длительность,
  HTTP/curl причина. Для транзиентных ошибок (таймаут/сеть/5xx/429) в HTTP-клиенте
  одна повторная попытка.
- HTTP-клиент: только HTTPS + allowlist `steamgriddb.com`, принудительный
  HTTP/1.1 и identity-кодирование (обход зависаний libcurl 7.69 на крупных
  ответах), свежее соединение на повторной попытке, явные `limit=50&page=0`
  и PNG/JPEG-фильтр для ассетов, лимиты ответа API 2 МиБ и изображения 16 МиБ,
  запрет ICO (stb не декодирует), проверка PNG/JPEG-заголовка до `rename`,
  уникальные временные имена превью (`_preview_<token>.img/.tmp`), атомарная
  замена обложки. Каждая HTTP-попытка пишет `sgdb: http begin/ok/fail` с
  attempt/status/bytes без API-ключа.
- JSON-парсинг вынесен в `source/sgdb_parse.cpp` (nlohmann::json, без
  исключений), проверяет типы, ограничивает списки (24 матча / 96 ассетов) и
  покрыт host-фикстурами (Unicode-суррогаты, ошибки API, обрыв, переполнение).

## 4. Конфиг, данные, кэши

- **Схема v2** (`Config` в `model.h`, сериализация в `config.cpp`): добавлены
  `uiScale` (0 обычный / 1 крупный), `libraryDetails` (состояние шторки
  деталей); существующие поля сохранены. Файлы v1 читаются без потери данных и
  при следующем сохранении пишутся как v2.
- **Запись:** `saveConfig()` только планирует запись (таймер 0.12 с, флаг
  pending), `flushConfigSave()` вызывается в простое и принудительно перед
  запуском/выходом. `Platform::saveConfigFile` пишет `tmp + fflush + fsync +
  rename`, ротирует `.bak` (кроме первого сохранения после восстановления),
  при отказе FS делает remove+rename.
- **Восстановление:** битый JSON/неверные типы → `parseConfig` отклоняет,
  `App::loadInitialConfig` карантинит в `config.json.corrupt` и пробует `.bak`,
  затем дефолты; `sanitizeConfig` чинит значения, режет слишком длинные строки,
  удаляет неверные/пересекающиеся карточки, проверяет пути Homebrew (`..`,
  только `sdmc:/switch/*.nro`).
- **Бюджеты ресурсов (1.8.0):** `source/resource_limits.h` задаёт `MaxGames=512`,
  `MaxHomebrew=256`, `MaxWidgets=6` (`MaxLibraryItems=774`), `MaxItemStates=1024`
  и `MaxConfigBytes=4 МиБ`. `App::updateScan` не добавляет новые игры/Homebrew
  сверх лимита, считает `scan_.skipped`, пишет `scan: library cap reached` и
  показывает тост; `sanitizeConfig` отбрасывает лишние записи `items`.
- **Кэши (SD):**
  - `cache/icons/*.jpg` — иконки игр/Homebrew (атомарная запись tmp+rename);
  - `cache/wallpapers/*.rgba` — миниатюры обоев (заголовок `DNW1`, размеры,
    tmp+rename);
  - `covers/_preview_<token>.img` — временные превью SteamGridDB;
  - `covers/<titleid>.img` — пользовательские обложки (не удаляются кнопкой
    «Очистить кэш», удаляются только явным сбросом обложки);
  - `cache/games.tsv`, `cache/nro-metadata.tsv`, `cache/nro-files.tsv` —
    метаданные сканеров (tmp+rename). Формат и разбор строк вынесены в чистый
    `source/switch_cache_codec.h` (`desknx::switchcache`): строгий разбор чисел,
    hex-ключи, безопасные пути `sdmc:/switch/*.nro`, заголовок `v1` у списка
    файлов, очистка `\t\r\n` в полях и лимит файлов; контракт покрыт host-
    проверками `cache_codec.*`.
  - `queryCacheStats()`/`clearCache()` дают категории и размеры для диагностики;
    `cleanupStaleTempFiles()` при старте убирает `*.tmp` в `cache/`, `cache/icons`,
    `cache/wallpapers`, `covers/` (не трогая пользовательские файлы).
- **Безопасность изображений:** перед полным декодированием вызывается
  `stbi_info_from_memory`; `desknx::img::dimensionsAllowed` ограничивает сторону
  (4096 для обоев/скриншотов, 2048/4 Мп для иконок) и суммарные пиксели
  (12 Мп); в `stb_image_impl.cpp` дополнительно задан `STBI_MAX_DIMENSIONS 4096`.
  Это защищает от decompression bomb до выделения буфера.

## 5. UI-архитектура

- `ui_layout.h` — единый источник геометрии для изменённых областей: топбар,
  док, библиотека (4 колонки, область сетки, шторка деталей, кнопки тулбара),
  настройки (сайдбар, панель, строки). Хитбоксы и отрисовка читают одни и те же
  `RectF`; для старых областей (сетка рабочего стола) координаты пока хранятся
  в `render_desktop.cpp`, это запланированный долг.
- В 1.8.11 `PageHistory` хранит до двух предыдущих слоёв плиток и двух
  фонов отдельно от активных Canvas (до 15,2 МиБ дополнительно). На Switch
  только qlaunch с кучей от 160 МиБ и запасом более 64 МиБ после выделения.
  `nothrow` для пикселей, без предварительного рендера. При нехватке запаса
  история сбрасывается при опросе системы и перед декодированием иконок и
  обоев. Фокус, свечение, панель и док рисуются поверх. Ключ учитывает только
  данные виджетов текущего стола. `app: page start` пишет `scene_hit`,
  `bg_hit`, `scene_ms`, `bg_ms`. В простое после 15 с `IdleGlow` меняет
  частоту подсветки 20 → 5 Гц (Reduced Motion 12 → 3 Гц), не опрос ввода.
- `drawSelectionGlow`: кэшируемая маска мягкого гало вокруг скруглённой
  карточки (акцент → accent2), заменяет толстую обводку фокуса на карточках,
  виджетах, библиотеке и топбаре, включая Win98 (там свечение — оверлей состояния
  фокуса поверх плоского хрома). В `drawSelectionGlow` маска хранит угол по
  контуру: бегущий блик и волна accent↔accent2 переливаются (20 к/с, 12 к/с в
  Reduced Motion, статично при Анимации выкл), а `App::frame` обновляет кадр
  таймером `selectionGlowTimer_`.
  `drawTopBar`: компактные поверхности 44 px, быстрые кнопки 40 px, пассивные
  часы/статус без кликабельных пилюль; для светлых тем (macOS/Vita) —
  полноширинная матовая полоса 62 px с контентом, центрированным по вертикали,
  для тёмных — скрим обоев; Win98 сохраняет фаски/плашки. `drawDock`: 46 px,
  для Switch — круглые иконки без панели.
  `drawHints`: компактные нейтральные клавиши в цвете темы (без цветных
  Xbox-чипов), отключаются в настройках («Подсказки кнопок внизу»).
- `drawGlass`: тематические ветки (Win98 bevel, Switch flat, PSP flat navy,
  macOS/Vita светлое матовое, generic glass). Сильные панели (`strong=true`)
  непрозрачны — это устраняет «призрачный текст» из-под оверлеев.
- **Тексты:** `TextRenderer::setScale` (1.0 / 1.15 для «Крупный») масштабирует
  метрики и рендер без переписывания координат; `TextStyle` задаёт вес/цвет.
  Локализация по-прежнему в основном через `tr(ru, en)`; вынос в общий каталог
  строк — следующий шаг.
- **Фон и параллакс:** `renderDesktop` кэширует только передний план
  (карточки/виджеты) на прозрачном канвасе (`blendSpan` корректно смешивает
  straight-alpha на прозрачной основе), а фон рисуется отдельно из кэша с
  оверсканом `kBgPad=36` и сдвигается на ±26/±16 px по наклону из
  `Platform::readMotion` (усиление наклона 4.0/3.2, deadzone 0.03/0.72; в
  Reduced Motion 0.85 амплитуды и более медленное сглаживание). В
  `SwitchPlatform::init` стартуют six-axis хэндлы Handheld/FullKey, в
  `shutdown` — останавливаются; при недоступности сенсора фон статичен.
  Полностью выключен при Анимации выкл или выключенных «Живых обоях».
- **Библиотека:** сетка 4×3 (12 карточек), спрайты карточек кэшируются по ключу
  (тема/акцент/язык/данные/иконка/размер), выделение рисуется поверх; шторка
  деталей (`config.libraryDetails`) — непрозрачная панель справа, открывается
  кнопкой тулбара (индекс 3) или касанием, фокус‑навигация Grid ↔ Toolbar ↔
  Details, `Back` закрывает шторку, `Left` возвращает к сетке. Карточки macOS —
  светлые матовые с тёмным текстом; остальные тёмные темы — тёмные, Win98 —
  классические серые.
- **Настройки (1.8.3, 1.8.8):** компактный сайдбар-список (6 разделов:
  Оформление 11 строк, Рабочие столы 11, Система 19, Управление — гайд,
  О программе 6, Функции Switch 7), основная панель `kSetVisibleRows = 9`
  строк шагом 45 px, тонкий скроллбар при `n > visibleRows` и нижняя строка
  описания выбранной строки (2 строки Regular 11.6, ранее описания были видны
  только в Quick Settings). В «Функциях Switch» сверху рисуется
  неинтерактивная карточка про Wi-Fi/DNS (72 px), список начинается с y+82;
  индексы строк не сдвигались. Строка 3 «Система» и строка 0 «Функции
  Switch» переименованы в «Системные настройки Switch (Wi-Fi, DNS)», в конец
  «Системы» добавлена строка 18 «Сеть и DNS: как настроить». Исправлены
  устаревшие `settingsRowCount()` (ранее нижние строки «Системы» и строка
  Exit/Return в «О программе» были недоступны навигацией). Контролы рисуются
  по `cy`, поэтому масштаб текста 1.15 не ломает строки.
- **Tools/Profiles/Diagnostics (1.8.3):** Tools — компактная панель 1100×256 с
  пятью карточками без бейджей «Доступно» (Power, Arrange, Add Widgets, Quick
  Settings, Diagnostics); «Меню и лаунчер» перенесено в Settings → System →
  «Меню и лаунчер». Profiles — высота по числу строк (2 профиля → 316 px);
  Diagnostics — 1060×600, две колонки (система/кадры и кэш/конфиг), кнопки
  «Очистить кэш», «Сохранить отчёт», «Закрыть».
- **Удаление из библиотеки:** контекстное меню `LibItemMenu` содержит
  «Удалить с консоли…» (`ConfirmAction::DeleteLibraryItem`). Игры удаляются
  через `nsDeleteApplicationCompletely`, homebrew — `remove()` по валидному
  пути `sdmc:/switch/*.nro`; конфиг/карточки очищаются, кэши обложки/иконки и
  запись game-cache удаляются best-effort. Ошибки показываются тостом с кодом.
- **DeskNX как меню (1.8.0–1.8.3):** строка Settings → System → «Меню и
  лаунчер» (до 1.8.3 — шестая карточка Tools; перенесена по замечанию
  пользователя) открывает `Overlay::MenuSetup` (`drawMenuSetupOverlay`): экран показывает
  состояние `sdmc:/hbmenu.nro` и
  `atmosphere/contents/0100000000001000/exefs.nsp` (DeskNX актуален / есть
  обновление / другой файл / файла нет), источники
  `sdmc:/switch/de/desknx.nro` и `sdmc:/switch/de/desknx_qlaunch.nsp`, наличие
  `hbmenu.nro.bak`/`.desknx-backup` и пять строк действий:
  установить/обновить hbmenu, восстановить hbmenu, установить/обновить
  HOME-меню, удалить HOME-меню (в host-режиме — «Вернуться в системный
  лаунчер»), закрыть; все через подтверждение с «Отменой» по умолчанию.
  `SwitchPlatform` реализует `queryHomebrewMenuState`/`installHomebrewMenu`/
  `restoreHomebrewMenu` (FNV-1a по файлам + NACP-заголовок `DeskNX`, потоковая
  копия 64 КиБ `tmp` + fsync + rename) и `queryHomeMenuState`/`installHomeMenu`/
  `restoreHomeMenu` (потоковая проверка PFS0-заголовка, проверка копии по
  хешу, резервная копия чужой папки `0100000000001000` → `.desknx-backup`,
  восстановление при удалении, подготовка шрифтов и hbloader в
  `sdmc:/switch/DeskNX/qlaunch/`, копия NRO в `hbmenu.nro`). Логи:
  `menu: hbmenu ...`, `menu: home ...`, `menu: install ok`, `qlaunch: install ok`,
  `qlaunch: restore ok`, `qlaunch: hbl-applet prepared`.
- **HOME-меню (qlaunch) host (1.8.1):** отдельная сборка `Makefile.qlaunch`
  компилирует тот же UI с `-DDESKNX_QLAUNCH` и `source/qlaunch/qlaunch_main.cpp`:
  libnx-only SystemApplet (`__nx_applet_type = AppletType_SystemApplet`) со своим
  `__appInit` (sm, hosversion через setsys, appletAE, hid, fs/SD, `__nx_win_init`;
  `timeInitialize()` + `__libnx_init_time()` вызываются один раз на старте, после
  чего `timeExit()` сразу закрывает шесть сессий `time:u`, а newlib считает
  `time()`/`gettimeofday()` от сохранённого boot time + тиков; время для UI
  читается короткими сессиями в `qlReadUnixTime`/`qlReadCalendar`) и NPDM
  `source/qlaunch/desknx_qlaunch.json`
  (Applet, applet pool, filesystem `*`, service `*`), упакованный в
  `desknx_qlaunch.nsp`. `desknxRunUi()` в host-режиме вместо `appletMainLoop()`
  вызывает `platform_->menuHostPoll()`/`menuHostWaitBackground()` и рисует кадры
  только при `menuHostShouldRender()`. **Исправление чёрного экрана (1.8.3):**
  при старте qlaunch уже может быть в фокусе, и AM не присылает
  `ChangeIntoForeground` — раньше `qlForeground_` навсегда оставался `false`
  и кадры не рисовались. Теперь `qlInitHost()` синхронизирует
  `qlForeground_` с `appletGetFocusState() == InFocus`, `qlRequestForeground()`
  повторяет синхронизацию после успешного запроса, а `menuHostPoll()` — когда
  нет активной игры/апплета; пробуждение (msg 26) и Home-из-сна также
  выставляют `LifecycleWake`. **Фикс фонового рендера (1.8.6):**
  `menuHostShouldRender()` гейтит рендер только по `qlForeground_` (плюс ранний
  `false` для активного апплета/сна) и больше не делает OR с
  `appletGetFocusState() == InFocus`, потому что focus state устаревает при игре
  на переднем плане. Синхронизация focus state остаётся в `qlInitHost()`,
  `qlRequestForeground()` и safety net в `menuHostPoll()` при отсутствии
  активной игры/апплета или при свёрнутой за HOME игре (`qlAppSuspended_`),
  чтобы потерянное сообщение foreground после апплета не оставило чёрный
  экран. По логу 1.8.3 qlaunch после `qlaunch: background`
  продолжал рендерить и презентовать кадры всю игровую сессию и каждые 2 с
  писал `main: perf`; теперь при игре на переднем плане рендера и `main: perf`
  нет, а при свёрнутой за HOME меню игре и после HOME рендер работает как
  раньше. `SwitchPlatform` в host-режиме:
  обрабатывает applet-сообщения (1/2 foreground, 20 HOME, 22/27/28/29/32 сон,
  26 пробуждение, 4 игнор выхода), SAMS general channel (2 Home, 3 Sleep,
  5 Shutdown, 6 Reboot), `appletPopLaunchRequestedApplication`;
  запускает/возобновляет/останавливает игры через `IApplicationCreator`
  (`appletCreateApplication`, `PreselectedUser` launch parameter `0xC79497CA`
  размером 0x88, предсоздание save data по NACP, `appletApplicationStart`,
  `appletApplicationRequestForApplicationToGetForeground`), следит за выходом
  игры/апплета и возвращает foreground; Homebrew запускает как
  `AppletId_LibraryAppletPhotoViewer` после временной записи патченного
  hbloader в `atmosphere/contents/010000000000100D/exefs/{main,main.npdm}`
  (удаляется после завершения/при старте), а NRO-загрузчик DeskNX по
  `qlaunch_next.txt`/`qlaunch_chain.pid` делает `envSetNextLoad` и завершает
  процесс по возврату из Homebrew. `requestSleep/Reboot/Shutdown` идут через
  `appletStart*Sequence` (с fallback на spsm для питания). `source/qlaunch_assets.h`
  (PFS0-парсер и патч NPDM hbloader: capability `0x9FFF`, Acid flags pool
  `Applet=4` + Production) покрыт `selftest`.
  **Передача экрана при запуске игры (1.8.7, откат в 1.8.9):** в 1.8.7
  `qlLaunchApplication` перед запросом foreground вызывал
  `appletClearAppletTransitionBuffer(0xFF000000)`, а `qlInitHost` включал
  ручную обработку `AppletMessage_RequestToDisplay` (51) через
  `appletSetHandlesRequestToDisplay(true)` + `appletApproveToDisplay()`.
  После жёсткого чёрного экрана (кнопки не реагируют) при запуске Metal Gear
  Rising (`01cbbd81cb758000`) из HOME-меню 1.8.8 эти два изменения откачены в
  1.8.9: снова используется штатное auto-approval libnx/AM, как в
  1.8.3-1.8.6, где запуск этой игры по логу проходил успешно; очистка
  transition buffer и ручной approve удалены. В `qlInitHost` пишется
  `qlaunch: display handoff mode=default`. Диагностические логи сохранены и
  расширены пошаговыми метками запуска: `qlaunch: launch save check`,
  `launch created`, `launch start begin`, `launch started`,
  `launch foreground request begin`, `launch foreground request ok`,
  `app started`, `launch done`, а для resume — `resume foreground begin`;
  `qlSetForeground` пишет focus state (`qlaunch: foreground/background
  focus=<n>`), `qlHandleAppletMessage` логирует `qlaunch: applet msg=<n>
  focus=<state>`, успешная отправка `PreselectedUser` — `qlaunch: preselected
  user parameter sent uid=...`. В `App::frame` экран `Overlay::Launching`
  рисуется непрозрачным и выдерживается 0.18 с до блокирующего запуска
  (переход заканчивается максимум за ~0.12 с), поэтому последний буфер перед
  handoff — законченный тёмный экран запуска; `main.cpp` после handoff не
  презентует кадр и один раз пишет `main: present stopped for foreground
  handoff`. Причина зависания 1.8.8 без полного лога той сессии не
  подтверждена; откат и новые метки требуют консольной проверки на MGR-NX и
  других играх.
- **Асинхронные штатные апплеты (1.8.5):** в режиме DeskNX как HOME-меню
  (`-DDESKNX_QLAUNCH`) штатные апплеты Альбом, Контроллеры, Mii-редактор и
  Профиль пользователя запускаются из «Функций Switch» асинхронно.
  `qlCreateForegroundApplet`/`qlStartForegroundApplet` повторяют IPC-команды
  создания/старта library applet с ограниченным ожиданием события готовности
  (по 500 мс для Альбома с 1.8.10, по 2 с для остальных; это не лимит IPC) вместо блокирующих libnx-хелперов
  `appletCreateLibraryApplet`/`appletHolderStart`; аргументы передаются через
  `libappletArgsPush` и `libappletPushInData`.
  В HOME Альбом получает `ShowAllAlbumFilesForHomeMenu` и звук запуска.
  `album_guard.h` отсчитывает 8 с только до передачи управления. Уход в фон,
  потеря фокуса по сообщению AM, сон и запрос выхода выключают таймер.
  Если AM по запросу подтверждает фокус DeskNX, отправляется однократный
  RequestExit. При ошибке IPC до трёх попыток с интервалом 1,5 с, после принятия
  запроса только наблюдение. Это не гарантия завершения: holder остаётся до сигнала выхода,
  HOME сохраняет обычный путь закрытия. Код выхода пишется до освобождения.
  `main: perf` включает максимум времени logTick и опроса цикла, а также
  последнее измерение памяти аллокатора в КиБ (0 при отсутствии данных).
  `openGallery`/`openControllersMenu`/`openMiiEditor`/`openUserProfile`
  возвращают `true` сразу после успешного старта, поэтому UI-поток и
  `menuHostPoll` продолжают работать. Вид апплета отслеживается
  (`None`/`Homebrew`/`Album`/`Controllers`/`Mii`/`Profile`), старт пишет
  `qlaunch: stock applet started kind=...`, а `qlFinishAppletHolderIfDone` при
  завершении делает join/close, логирует `qlaunch: applet finished kind=...
  path=... exitRequested=...`, чистит ql request/PhotoViewer override только
  для Homebrew и запрашивает foreground (`applet-finished`). HOME во время
  апплета просит его закрыть (`qlRequestAppletExit`, лог `qlaunch: applet exit
  request`) и возвращает DeskNX. Ошибка старта даёт WARN с кодом, очистку
  holder и существующий тост «недоступно»; повторный запуск при активном
  апплете отклоняется с WARN. Payloads: Альбом запускает PhotoViewer с
  `ShowAllAlbumFilesForHomeMenu` (u8). С 1.8.11 `requestAlbum` из топбара и
  настроек в HOME открывает подтверждение: удержание R выбирает «Открыть»,
  отпускание возвращает «Отмена» до ручного выбора стрелками. Физическая R
  нужна при стандартной привязке Atmosphère `!R`. `held_r` фиксирует состояние
  ввода DeskNX, не факт старта PhotoViewer. Контроллеры запускают Controller с
  private- и public-аргументами; Mii-редактор запускает MiiEdit без
  `LibAppletArgs`; Профиль запускает MyPage с `FriendsLaArg`/V1 и
  `playStartupSound=true`. Политика версий и аргументов вынесена в чистый
  host-совместимый заголовок `source/stock_applet_args.h` (namespace
  `desknx::stockapplet`: `hidLaVersion`, `friendsLaVersion`,
  `friendsUsesV1Arg`, `miiAppletInputVersion`, `hidUsesV3Arg`), проверяется
  `selftest` (`stockapplet.*`). В NRO/title-override режиме поведение прежнее:
  синхронные libnx-хелперы и `skipWakeOnce_`, потому что штатный апплет
  забирает экран и DeskNX приостанавливается.
- **Возврат в системный лаунчер (1.8.1):** в host-режиме Power-меню содержит
  Sleep/Reboot/Shutdown/«Вернуться в системный лаунчер» (без Exit), та же
  строка есть в `MenuSetup` и Settings → About. Подтверждение (Отмена по
  умолчанию) вызывает `restoreHomeMenu` (удаляет наш `exefs.nsp`, возвращает
  `.desknx-backup` при наличии), сохраняет конфиг и запрашивает перезагрузку
  (`ConfirmAction::ReturnToSystemLauncher`).
- **Обновление из GitHub (1.8.2):** строки «Обновление из GitHub» в Settings →
  System и About открывают `Overlay::Update` (`source/update_ui.cpp`).
  `Platform::updateCheck/updateInstall/updateCancel/updatePoll` и
  `UpdateSnapshot` (`UpdatePhase`: Idle/Checking/UpToDate/Available/Downloading/
  Installing/Done/Error, прогресс, `speedBps`, revision, флаги обновлённых
  целей). В `SwitchPlatform` фоновый worker (`updateThread_`, статический стек
  `gUpdateThreadStack` 512 КиБ) вызывает `source/github_updater.cpp` (libcurl,
  HTTPS-only, redirect только HTTPS, User-Agent, лимит JSON 1 МиБ, лимит NRO/NSP
  16 МиБ). С 1.8.9 worker запускается на ядре 1 (`threadCreate(..., 0x30, 1)`,
  лог `update: worker core=1 prio=0x30`), чтобы 60-Гц UI-поток на ядре 0
  (`0x2C`) не душил сеть/расшифровку IPC и запись на SD во время перерисовки
  оверлея; если ядро 1 запрещено маской процесса, fallback на default-ядро с
  обычным приоритетом `0x30`, а `boostPrio=0x2A`/`restorePrio=0x30`
  записываются до `threadStart` (воркер только читает). Перед каждым сетевым
  `curl_easy_perform` (проверка релиза и свежий fetch метаданных, первая
  попытка, retry, NRO и NSP) `TransferBeginFn` (`updateNetworkBeginCallback`)
  поднимает приоритет до `0x2A`, а сразу после него `TransferDoneFn`
  (`updateNetworkDoneCallback`) возвращает `0x30` — до метрик/`fflush`/`fsync`/
  `fclose`/SHA-256/валидации/чтения больших файлов; логи
  `update: worker prio boosted=.../restored=...` и
  `update: worker core=default prio=0x30 network_boost=0x2A (...)`. Фактическое
  ядро/маска пишутся в
  `update: job begin kind=... core=... core_mask=...`. Установка после
  проверки использует закэшированный `ReleaseInfo` (`update: install cache hit
  version=... age_s=...`) без повторного запроса `api.github.com`: кэш живёт
  в памяти с TTL 180 с по монотонным тикам (`releaseCacheFresh`), повторно
  валидируется allowlist URL/лимитами/ненулевыми размерами/версией
  (`releaseInfoUsableForInstall`); свежий `fetchLatestRelease` в install-ветке
  проходит ту же проверку, а парсер релиза отклоняет ассеты с нулевым
  размером. Кэш расходуется при старте установки, а неудачная установка не
  кэшируется: Retry запускает установку без кэша, и воркер делает свежий
  `fetchLatestRelease` внутри install-фазы (без отдельной фазы Checking).
  `AssetDownloader` переиспользует один libcurl
  easy handle для NRO и NSP (`curl_easy_reset` сохраняет DNS-кэш и живые
  соединения, `CURLOPT_DNS_CACHE_TIMEOUT` 300 с), `CURLOPT_BUFFERSIZE` 64 КиБ и
  stdio-буфер 128 КиБ уменьшают число callback'ов/IPC и мелких записей SD;
  `CURLOPT_TCP_NODELAY` явно 1 (в 7.69.1 уже default). В сборке devkitPro
  libcurl HTTPS идёт через системный сервис `ssl` libnx (не mbedTLS; HTTP/2 и
  IPv6 отключены), поэтому менять TLS-бэкенд/HTTP-версию не требуется. С 1.8.6 таймауты и повторы увеличены для медленной сети:
  `CURLOPT_CONNECTTIMEOUT_MS` 20 с (было 7 с), общий таймаут проверки API 30 с
  на попытку (2 попытки), загрузка ассета до 2 попыток с новым соединением
  (`CURLOPT_FRESH_CONNECT`) при transient-ошибках сети/таймаута (включая
  partial file) и 429/5xx, low-speed 45 с (было 30 с), общий таймаут попытки
  загрузки 600 с (было 300 с); отмена работает между попытками, временный файл
  очищается, overflow от callback теперь даёт `too_large`, проверки
  HTTPS/URL/размера/digest/NRO/NSP сохранены. Чистая политика повторов вынесена
  в `source/update_retry.h` (`selftest` `updateretry.*`).
  `source/update_util.cpp` проверяет
  semver, JSON релиза, allowlist URL
  (`https://github.com/truegromle-boop/SWIDESKNX/releases/download/<tag>/<asset>`),
  заголовок NRO + NACP-имя `DeskNX`, структуру PFS0 (`main` + `main.npdm`) и
  SHA-256 digest ассета (чистая реализация SHA-256, `selftest`). Установка
  атомарная (`tmp` + `fsync` + rename + проверка хеша): обновляются
  `sdmc:/switch/de/desknx.nro`, `desknx_qlaunch.nsp`, существующий DeskNX-клон
  (`/switch/desknx.nro`), `hbmenu.nro` если это DeskNX, и
  `atmosphere/contents/0100000000001000/exefs.nsp`, если HOME-меню установлено
  (флаг обновляется). Временные файлы — в `sdmc:/switch/DeskNX/cache/update/`,
  удаляются после установки/отмены и чистятся при старте. Логи: `update: check
  http ...` (с attempt), `update: xfer kind=check|download name=... attempt=...
  rc=... status=... bytes=... elapsed_ms=... total_ms=... avg_kib_s=...
  dns_ms=... connect_ms=... appconnect_ms=... ttfb_ms=... redir_n=...
  redir_ms=...` (1.8.9, на каждую попытку), `update: check ok ...`, `update:
  download begin ... attempt=N`, `update: download fail ... attempt=N rc=...
  bytes=...`, `update: download retry name=... attempt=N`, `update: download
  post ... flush_ms/fsync_ms/close_ms`, `update: download ok ... bytes=...`,
  `update: digest ok ... hash_ms=...`, `update: validate name=nro|nsp ms=...
  ok=...`, `update: install begin`, `update: replace dest=... copy_ms=...
  verify_ms=... ok=...`, `update: install ok ... total_ms=...`, `update: job
  finished ...`. В `UpdateProgressContext` (1.8.9) прогресс каждого ассета
  считает сглаженную скорость по тикам (`speedBps` в `UpdateSnapshot`),
  сбрасывает её перед/после загрузки и при переходе в Installing. Оверлей
  (1.8.9) показывает «Соединение с GitHub…» до первых байт, `downloaded /
  total · скорость · ~ETA`, при `downloaded >= total` — «Проверка файлов…»
  (в релизе NRO+NSP — на 100% после обоих ассетов; `fsync`/SHA-256/валидация
  NRO между загрузками идут при промежуточном проценте без строки скорости),
  а `App::pollUpdate(dt)` применяет значимые изменения (фаза/revision/ошибка/
  total/флаги) сразу, но прогресс/скорость/спиннер обновляет с частотой 20 Гц
  (`updatePollAccum_`, порог 0.05 с), чтобы не перерисовывать полный
  программный кадр каждый кадр 60 Гц. B отменяет worker; `shutdown()`
  отменяет и дожидается оба worker'а (update и SGDB) до закрытия
  curl/socket.
- **Проверка серийного номера (1.8.2):** `source/serial_check.h`
  (`desknx::serial::classify`) классифицирует строку из
  `setsysGetSerialNumber` (cal0/PRODINFO): `Ok` для стандартного формата
  3 буквы + 11 цифр с корректной контрольной цифрой (в UI/отчёте только маска
  `XAW…452`), `Blanked` для пустой строки, всех нулей, `XAW00000000000` и
  placeholder-строк из `X`/`0`, `Invalid` для прочих/неверной контрольной цифры.
  `SystemInfo.serialStatus/serialDisplay` заполняются при `init()`,
  сравниваются в `refreshSystem()`, показываются строкой «Серийный номер» в
  Settings → System (warning-цвет для Blanked/Invalid) и строкой в Diagnostics
  (`drawKeyValue`) и в `diagnostics.txt` (`serial_status=... serial_masked=...`).
- **Функции Switch и системные настройки (1.8.3, DNS-гид 1.8.8):** на retail
  Switch 1 системные настройки и обновление встроены в qlaunch (`set`
  010000000000100E на retail отсутствует), поэтому запустить их отдельным
  апплетом нельзя; SAMS `0x0b` (`libappletRequestJumpToSystemUpdate`) открывает
  только раздел System Update, а не Internet Settings. `Platform` получил
  `StockAppletResult openSystemSettings/openSystemUpdate/openStockHomeMenu`,
  `openMiiEditor` (`miiLaShowMiiEdit`) и `openUserProfile`
  (`friendsLaShowMyProfile{,ForHomeMenu}`); в qlaunch host с 1.8.5 вместо этих
  синхронных libnx-хелперов используется асинхронный путь выше, а в
  NRO/title-override режиме синхронные `miiLaShowMiiEdit` и
  `friendsLaShowMyProfile` остаются прежними. С 1.8.8 строка «Системные
  настройки Switch (Wi-Fi, DNS)» (System row 3 и Functions row 0) и новая
  System row 18 открывают `Overlay::NetHelp` (`drawNetworkHelpOverlay`):
  read-only DNS из `nifmGetCurrentNetworkProfile` (`SystemInfo.dns:
  DnsSettingsInfo known/automatic/profileName/primary/secondary`, в
  `SwitchPlatform::querySystemInfo`; запрос выполняется только при `full` —
  init, wake refresh, ручное «Обновить сведения» и открытие гида — и
  кэшируется в `dnsCache_`, чтобы 4-секундный фоновый тик не делал лишних
  nifm IPC; для automatic дополнительно `nifmGetCurrentIpConfigInfo`, если
  доступно; структура профиля с Wi-Fi passphrase затирается `secureZero`
  после извлечения только имени/DNS), пошаговая инструкция Wi-Fi/
  провод, в host-режиме кнопка «Вернуться в системный лаунчер»
  (`requestStockAccessViaLauncher(Overlay::NetHelp)`, Close по умолчанию,
  Cancel возвращает в оверлей), в остальных режимах — пояснение про HOME/
  закрытие DeskNX. В host-режиме подтверждение по-прежнему отключает
  автозапуск HOME-меню и перезагружает консоль; в лог пишется `app: network
  help opened host=... dns_known=...`. DeskNX не пишет DNS/Wi-Fi; ручной экран
  DNS — кандидат на 1.9.0 после консольной проверки. Строка «Обновление
  системы Switch» по-прежнему использует SAMS `0x0b` в applet-режиме и
  `handleStockResult` с честной ошибкой title override; `openStockHomeMenu`
  отправляет `0x02`.
- **Экран блокировки (1.8.3, настройки 1.8.7, выход/пробуждение 1.8.8):** `source/lock_check.h` (чистые проверки
  формы 4–8 нажатий `UDLR`, соль `makeSalt`, `hashPattern` = SHA-256 от
  `salt:desknx-lock:<presses>`, `verify`) и `source/lock_ui.cpp`. Состояние в
  `App`: `locked_`, `lockSetup_`, `lockMode_` (Unlock/Make/Again), ввод,
  анимация/ошибка/idle. Пароль хранится в конфиге только как
  `lockSalt/lockHash/lockLength`; `sanitizeConfig` сбрасывает повреждённые
  данные. Блокировка: при старте (`config.lockScreen`), по `LifecycleWake`,
  вручную из Settings; в Settings → System теперь три строки: тумблер
  «Экран блокировки» (строка 8), отдельный тумблер «Пароль» (строка 9: Вкл
  открывает мастер 4–8 нажатий, Выкл удаляет соль/хеш/длину, оставляя экран
  блокировки включённым) и «Заблокировать сейчас» (строка 10); без пароля
  экран снимается любой кнопкой или тапом в любом месте (подсказка «Нажмите
  на экран или любую кнопку»), с паролем ввод сравнивается
  автоматически по достижении длины, ошибка — тряска/красный текст, ввод
  пароля дважды (Make → Again), совпадение сохраняет соль/хеш и возвращает в
  Settings → System. **1.8.8 exit-анимация:** при разблокировке в `frame()`
  (флаг `wasLockedBeforeUpdate`) кадр замка копируется в `lockExitFrom_`,
  целевой экран рендерится в `canvas` и копируется в `lockExitTo_`; затем
  `lockExitActive_` проигрывает `compositeLockExit` — построчный
  NEON-совместимый blend через `fadeComposite`: старый кадр поднимается на
  44 px * `easeOutCubic(t)` и растворяется `1 - smooth01(t)` за 0.32 с
  (Reduced Motion — без подъёма, 0.18 с; Animations off — 0 с). Во время
  выхода `handleInput` не вызывается, `prevHeld_` синхронизируется,
  touch-флаги сбрасываются, `render`/`updateIcons`/свечение приостановлены;
  по завершении копируется `lockExitTo_`, ставится `dirty_` и пишется
  `app: lock exit done` (старт — `app: lock exit start dur_ms=...`).
  `lockNow`/`startLockPasswordSetup` отменяют активный exit и переход.
  `render()` выставляет `canvasHoldsLockFrame_` для захвата старого кадра.
  Обои замка кэшируются в `lockBgCache_` (raw 1280×720, ключ wpId|theme|fx)
  и копируются `memcpy` вместо билинейного масштабирования каждый тик/на
  пробуждении. Ввод на экране блокировки — только по фронтам кнопок (без
  автоповтора); `updateLock` больше не выходит рано на swallow-кадре:
  кнопочные фронты этого кадра игнорируются, `prevHeld_` синхронизируется, а
  свежий `touchDown` всегда взводит `lockTouchArmed_` (touchUp на следующем
  кадре разблокирует; `touchHeld` без `touchDown` через сон — нет).
  `Btn::Home` (одно-кадровый импульс из qlaunch HOME-запроса) и `Btn::Extra`
  (SL/SR и дополнительные кнопки) также разблокируют замок без пароля.
  Через 20 с без ввода — `requestSleep()` (в host-режиме реально усыпляет,
  в NRO недоступно). В NRO-режиме эвристика пробуждения по паузе ≥3 с
  подавляется один раз после известных блокирующих запусков (Album,
  контроллеры, Mii, профиль, SAMS-настройки), чтобы возврат из них не
  переблокировал экран. Отрисовка `drawLockScreen` имеет
  отдельные оригинальные макеты для Glass, SOCOMA, Win98, macOS, PSP,
  SwitchHome и Vita (часы/дата/батарея/аватар профиля, подсказки, тач-стрелки
  и кликабельные подсказки A/B). В Diagnostics отчёт добавлены
  `lock_screen=on|off` и `lock_password=set|unset`.
- **Свёрнутая игра и свайпы столов (1.8.4, меню/свечение 1.8.7):** `Platform::suspendedHomeAppId()`
  (в qlaunch host — `qlAppActive_ && qlForeground_ && !qlAppletActive_`, id
  `game:<hex>`) позволяет UI увидеть игру, свёрнутую за HOME-меню. При запуске
  другой игры `App::requestLaunch` открывает подтверждение
  `ConfirmAction::LaunchClosingSuspended` с текстом «Запуск этой игры закроет
  <название>. Запустить?» и «Отменой» по умолчанию; подтверждение вызывает
  `App::startLaunchPrepared`, после чего `qlLaunchApplication` штатно закрывает
  прежнее приложение (`qlStopApplication`: `appletApplicationRequestExit`, при
  необходимости terminate) и запускает новое. Запуск той же игры идёт без
  диалога и возобновляет её. В 1.8.7 меню используют стабильные id действий
  (`MenuItem::action`, `MenuActionId`): у свёрнутой игры «Закрыть игру» стоит
  первым пунктом вместо «Запустить» (без дублирования внизу), «Переместить на
  стол…» и «Размер…» показываются в меню карточки только в edit mode (X на
  плитке или короткий тап по плитке в edit mode), «Переименовать» и «Обложка
  SteamGridDB» перенесены в библиотеку (кнопки шторки «Сведения» и меню
  X/⋯ Library; у игр — 6 кнопок шторки, у Homebrew — 5, у виджета — 4;
  подпись SteamGridDB подбирает размер шрифта, а высота превью уменьшена для
  3-рядовой сетки, чтобы путь Homebrew оставался виден). Для свёрнутой игры
  `Platform::suspendedHomeAppId()` включает сильное зелёно-мятное свечение
  (`drawSuspendedGlow`: success + белый, spread 22, полная интенсивность)
  вокруг карточки на столе и в сетке библиотеки независимо от фокуса;
  `App::frame` продлевает анимацию свечения, пока такая карточка видна.
  Новый контракт `Platform::closeSuspendedHomeApp(expectedId, error)` в qlaunch
  проверяет совпадение id и вызывает `qlStopApplication`, а в NRO-режиме честно
  возвращает ошибку. На рабочем столе горизонтальный свайп (`desktopSwipe*`,
  порог 72 px, доминирование по X 1.2, slop 18 px) на отпускании вызывает
  `switchDesktop(±1, true)` с учётом `desktopWrap`; вертикальный скраб
  отменяет tap/long-press, но не переключает стол. **1.8.8:** смена только
  рабочего стола (`desktopOnly`) в обычном режиме — `TransitionKind::Slide`,
  база 0.24 с, `easeOutCubic`; полоса контента `y 64..636` (заголовок Switch
  едет с плитками), входящий слой входит на 100% ширины, уходящий отстаёт на
  35% (параллакс), у шва тень 18 px (в Win98 тонкая линия 2 px), нижние 12 px
  растворяются в док. При `reduceMotion` смена только стола — новый
  `TransitionKind::SlideFade` (база 0.24, итог 0.204 с, `smooth01`): уходящий
  слой сдвигается на 25% ширины (до 320 px) и растворяется с мягким краем
  48 px, входящий проявляется на месте; остальные Reduced Motion переходы —
  Fade (экран 0.13 база, оверлей 0.12, тема 0.16). При `animations=false` всё
  мгновенно (0 кадров). `pendingSlideDir_` задаёт направление; `app: page
  start kind=slide|slidefade dir=... dur_ms=... work_ms=...` логирует старт
  перехода. Сценарий `motionspec` проверяет кадры/сдвиг старого слоя/статичный
  хром/обратное направление для всех трёх режимов; `deskspec` покрывает
  свайпы, подтверждение запуска и закрытие свёрнутой игры; `touchspec`
  проверяет drag и тап-меню в edit mode.
- **Подтверждения (1.8.0):** `activateConfirm()` учитывает фокус: при
  `showCancel` и `focus==1` (по умолчанию «Отмена») A/Confirm отменяет действие;
  `Left` явно ставит фокус на «Отмену», `Right` — на подтверждение; тач-хиты
  `confirm:ok`/`confirm:cancel` работают как раньше. Это защищает удаление с
  консоли, удаление стола, сбросы и установку `hbmenu.nro` от случайного A.
- **Bluetooth и квоты кэша:** `SystemInfo` содержит `btKnown/btEnabled` (из
  `setsysGetBluetoothEnableFlag`) и `btControllersKnown/btControllerCount` (число
  подключённых контроллеров с `hidGetNpadInterfaceType == Bluetooth`); виджет
  «Сеть» показывает их во всех размерах. При старте `pruneCaches()` в
  `SwitchPlatform` удаляет временные `_preview_*` и по `cache_policy.h` режет
  `cache/icons` до 24 МиБ и `cache/wallpapers` до 16 МиБ (сначала старые по
  mtime); пользовательские обложки не затрагиваются.
- **Первый запуск:** `Overlay::Onboarding` — язык, тема, масштаб UI; закрытие
  оставляет `firstRun=true` до автонаполнения стола играми после скана.
- **Пользовательские правки 1.8.7:** `CardContext`/`LibItemMenu` используют
  id действий; меню измеряет ширину по фактическим меткам (без обрезки длинных
  RU-подписей); у виджета A на столе открывает «Сведения», а не выбор размера;
  двойной тап/клик по игре в библиотеке вызывает `activateLibrary()`
  (возобновление/запуск, а не первое действие шторки). В Power-меню
  «Перезагрузка»/«Выключение» открывают подтверждение с «Отменой» по умолчанию
  (`ConfirmAction::PowerReboot`/`PowerShutdown`, лог `app: power ... ok=`).
  Строка «Масштаб UI» — `Choice` (корректный тач и стрелки); предупреждение
  пикера профилей при title override резервирует место в высоте панели; в
  подтверждениях при фокусе на «Отмене» подсказка показывает «A / B — отмена».

## 6. Сборка, идентичность, CI

- `Makefile`: `APP_VERSION=1.8.11`, `BUILD_ID=$(git rev-parse --short HEAD)` →
  `-DDESKNX_VERSION`, `-DDESKNX_BUILD_ID`; `version.h` даёт fallback для host.
  `Makefile.qlaunch` собирает `desknx_qlaunch.nsp` из `source` + `source/qlaunch`
  с `APP_JSON=source/qlaunch/desknx_qlaunch.json` (devkitPro `elf2nso`/`npdmtool`/
  `build_pfs0`).
- CI (`.github/workflows/build.yml`): `host-tests` (Ubuntu, `bash
  tools/run_host_tests.sh` + артефакт review-скриншотов), `host-sanitizers`
  (ASan+UBSan, `SANITIZE=1`), `build` (devkitPro-контейнер: NRO + qlaunch NSP,
  артефакты `desknx-nro` и `desknx-qlaunch-nsp`).
- Host-харнесс: `tools/preview_main.cpp`, `tools/host_platform.cpp`,
  `tools/run_host_tests.sh`; каждый сценарий проверяет результат через
  `check(...)`, `selftest` — контрактные проверки (включая `limits.*`,
  `cache_codec.*`, `scanner.*`, `qlaunch.*`, `stockapplet.*`, `logring.*`,
  `updateretry.*`, `update.*`, `serial.*`, `lock.*`);
  сценарии `menuspec`, `homespec`, `upspec`, `serialspec`, `systemspec`,
  `lockspec`, `deskspec`, `motionspec`, `lifecycle`, `stress` покрывают
  hbmenu/HOME-меню интеграцию, GitHub-обновление, статус серийного номера,
  функции Switch и read-only DNS-гид, экран блокировки и его выход,
  переходы столов (Slide/SlideFade/off), свайпы/подтверждение/закрытие
  свёрнутой игры, события возврата/дока, отложенный wake-refresh и лимиты
  библиотеки; код возврата ненулевой при любом провале.
- Логи: `sdmc:/switch/DeskNX/desknx.log` (ротация 512 KiB +
  `desknx-prev.log`), сырые `write` в crash-пути, обработчики сигналов/terminate/
  new_handler/assert; диагностический отчёт `diagnostics.txt` пишется атомарно.
  С 1.8.6 чистый `source/log_ring.h` (`selftest` `logring.*`) держит
  line-aligned хвост последних 64 КиБ текущей сессии, а `source/log_switch.cpp`
  пишет закрытый файл `sdmc:/switch/DeskNX/desknx-live.log` (заголовок
  `=== <app> <version> live log snapshot (tail) ===` и хвост) на старте,
  примерно каждые 15 с при наличии новых строк и при завершении. Периодический
  `logTick()` вызывается из главного цикла `main.cpp`, поэтому строки,
  записанные непосредственно перед уходом qlaunch в фоновое ожидание во время
  игры, всё равно попадают в снапшот; при полной тишине неизменённый файл не
  переписывается. Кольцо защищено libnx `Mutex`, запись best-effort
  (ошибки SD игнорируются), без аллокаций. Все crash-пути (fatal signal,
  terminate, new_handler, assert) выставляют отдельный флаг и не берут lock
  кольца и не пишут live-снапшот, поэтому crash path по-прежнему только пишет
  основной лог. Файл сразу закрывается, поэтому доступен по FTP во время
  работы qlaunch. Основной `desknx.log` с ротацией 512 КиБ и crash path не
  меняются; в NRO-режиме snapshot тоже работает, но основной сценарий —
  qlaunch host.

## 7. Известный технический долг

- `platform_switch.cpp` всё ещё крупный монолит (сервисы + ввод + сканеры +
  профили + сеть + кэши) — вынесены чистые модули (JSON-парсер,
  `NroScanner`, `SteamGridDbClient`, image-лимиты, `cache_policy.h`,
  `switch_cache_codec.h`); разделение остальных частей и каталог строк — в
  `docs/MASTER_PLAN.md` (этап 2, продолжение). Асинхронность штатных апплетов
  (1.8.5) сделана для qlaunch host; дальнейшее разделение `platform_switch.cpp`
  остаётся в плане.
- Локализация:inline `tr()` остаётся в старом коде; новые строки также пишутся
  через `tr()` — каталог строк запланирован.
- Layout-примитивы и дизайн-токены внедрены в новые/переработанные области
  (топбар, док, библиотека, настройки, оверлеи), но не во все старые виджеты и
  обложки; часть тем по-прежнему имеет точечные ветки в рендере.
- `Win98`/`PSP Wave`/`macOS`/`Switch`/`Vita` — адаптации, а не структурные
  копии оригинальных интерфейсов (см. `docs/THEMES.md`).
