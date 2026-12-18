# DeskNX — тестирование и проверка на консоли

## 1. Что проверяется автоматически

### Host-харнесс + self-test

```sh
bash tools/run_host_tests.sh
# или с санитайзерами:
SANITIZE=1 HOSTBUILD_DIR=hostbuild/ci-asan bash tools/run_host_tests.sh
```

Скрипт собирает `tools/preview_main.cpp` + `tools/host_platform.cpp` + реальный
код `source/` (кроме `main.cpp` и Switch-бэкенда), запускает сценарии и падает
с ненулевым кодом, если любой `check(...)` провалился или в логе нет строки
`done failures=0`. В CI (`.github/workflows/build.yml`) работают три job'а:

| Job | Что делает |
|---|---|
| `Host tests` | `bash tools/run_host_tests.sh`, загружает `host-review-shots` (BMP-скриншоты тем). |
| `Host ASan + UBSan` | тот же скрипт с `SANITIZE=1` (без сценария `review`, чтобы не тратить время на 50+ скриншотов). |
| `Build DeskNX` | devkitPro-контейнер, `make -j`, проверка `desknx.nro`/`desknx.nacp`, артефакт `desknx-nro`. |

### `selftest` (контрактные проверки)

- **Конфиг:** парсинг v1-фикстуры, миграция в схему v2, наличие новых полей,
  roundtrip serialize/parse, отказ на битом JSON и файле >4 МиБ, санитизация
  (неизвестная тема/акцент/язык/масштаб, очистка API-ключа), валидация путей
  Homebrew (`..`, расширение, корень), парсинг `uiScale`/`libraryDetails`/`font`.
- **Палитры:** для каждой темы и каждого доступного акцента проверяется
  контраст WCAG: `onAccent` vs `accent` ≥ 3.0, `text` vs фон ≥ 4.5. Выбор
  `onAccent` в `theme.cpp` автоматически берёт более контрастный цвет.
- **Изображения:** `dimensionsAllowed`: 3840×2160 и 1280×720 ок; 8192×16,
  4096×4096 (превышение пикселей) и 0×10 отклоняются.
- **SteamGridDB JSON:** корректный ответ с `\u2014` и суррогатной парой `😀`,
  экранированная кавычка, `success:false`, битый JSON, пустой ответ, ответ
  >2 МиБ, обрезка списка матчей до 24, парсинг полей ассетов и кривых типов.
- **Layout-инварианты:** 4 колонки библиотеки, карточки внутри области, шторка
  деталей в пределах 1280×720, элементы сайдбара настроек внутри панели,
  основная панель не пересекает сайдбар и топбар, вкладки дока внутри панели,
  поверхность профиля внутри хитбокса.
- **Host IO/кэш/отчёт:** атомарная запись + `.bak`, категории `queryCacheStats`
  (icons/previews/covers/metadata), `clearCache` удаляет кэш, но сохраняет
  пользовательскую обложку, `saveDiagnosticsReport` пишет файл.
- **Политика квот кэша:** `cache_policy` проверяет удаление самых старых файлов
  (mtime, при равенстве — имя), сохранение файлов в пределах квоты и очистку при
  нулевой квоте; Switch-бэкенд применяет её при старте вместе с удалением
  временных `_preview_*`.
- **Бюджеты ресурсов:** `limits.*` проверяет `MaxGames=512`, `MaxHomebrew=256`,
  `MaxLibraryItems=774`, `MaxItemStates=1024`, `MaxConfigBytes=4 МиБ` и
  обрезку конфига с 1500 записями `items` до 1024.
- **Контракты Switch-кэшей:** `cache_codec.*` покрывает round-trip `games.tsv`
  (с очисткой `\t/\n` в названии), `nro-metadata.tsv` и `nro-files.tsv`,
  отклонение битых строк/неверных чисел/неhex-ключей/небезопасных путей
  (`sdmc:/other`, `..`), обязательный заголовок `v1`, пропуск плохих строк и
  лимит числа файлов.
- **Сканер NRO:** `scanner.*` собирает вложенное дерево с `.nro`/`.NRO`,
  игнорирует не-NRO, проверяет константы лимитов и усечение по `MaxDepth`.
- **Boot guard:** при `boot.state=3` конфиг переносится в `config.json.crash`,
  после 2 с здоровой работы `boot.state` удаляется, сохраняются дефолтные
  настройки.
- **Аргументы штатных апплетов:** `stockapplet.*` проверяет constexpr-политику
  `source/stock_applet_args.h`: `hidLaVersion` (0x8 для 11.0.0+, 0x7 для
  8.0.0+, 0x5 для 6.0.0+, 0x4 для 3.0.0+, иначе 0x3), `friendsLaVersion` (0x10000
  для 9.0.0+, иначе 1), `friendsUsesV1Arg` (<9.0.0), `miiAppletInputVersion` (4
  для 10.2.0+, иначе 3) и `hidUsesV3Arg` (<8.0.0).
- **Живой лог и retry апдейтера (1.8.6):** `logring.*` проверяет чистый
  `source/log_ring.h` (пустое кольцо, добавление/копирование, обрезка по
  границам строк при переполнении, ровно 64 КиБ, большой вход, `snapshotDue`);
  `updateretry.*` проверяет `source/update_retry.h` (transient-коды curl,
  включая partial file, HTTP 429/5xx, отмену/overflow и отсутствие повтора для
  успешного/непоправимого ответа).

### Сценарии

В 1.8.7 новых host-сценариев нет: проверки добавлены в существующие сценарии
(`library.details_rename_and_sgdb_actions`, `lockspec.settings_toggle_and_any_button_unlock`,
`touchspec.edit_tap_opens_tile_menu`, `toolspec.power_reboot_requires_confirm`,
`toolspec.power_reboot_confirm_executes`);
вместе с `logring.*`/`updateretry.*`/`stockapplet.*`, `deskspec`, `systemspec`
и остальными сценариями они должны оставаться зелёными. В 1.8.6 в `selftest`
были добавлены `logring.*` и `updateretry.*`.

`first` (онбординг ru↔en, тема/масштаб, game-first стол без авто-виджетов,
запуск игры), `rich` (меню карточки, размеры, обложки, детали, edit mode,
столы, ошибки запуска), `edit` (перенос в edit mode), `launch` (запуск игры и
Homebrew + chain-load quit), `library` (фильтры L/R, карточка Lost Quest,
шторка деталей, запуск/ошибка, детали, виджет, поиск RU/EN, пустой результат,
сброс, rescan, сортировка, скролл, меню, «На стол», Rename/SteamGridDB в шторке), `settings` (разделы,
тема/акцент/обои, язык EN, сохранение + `.bak`), `confirm`, `dm` (менеджер
столов, добавление/переименование/удаление), `themes`, `profiles` (галерея,
контроллеры, выбор профиля, запуск с UID, title-override note), `toolspec`
(Tools, Quick Settings, Add Widgets, Power, Diagnostics, фильтры Recent/
Favorites, настройки; подтверждение Power reboot), `touchspec` (drag и короткий тап-меню в edit mode, свайп библиотеки),
`review` (все 6 размеров виджетов + 6 тем: desktop/settings/library/tools/
profiles/picker/desktop manager), `dndspec` (2 s long-press drag, edge-cross-desktop,
controller carry, mid-slide, short swipe ignored), `deskspec` (свайпы между
рабочими столами влево/вправо и зацикливание, игнорирование вертикального
скраба, подтверждение запуска другой игры при свёрнутой и отмена, запуск той же
игры без подтверждения, «Закрыть игру» первым пунктом контекстного меню
свёрнутой карточки вместо «Запустить» с отменой по умолчанию и отсутствие
пункта у чужой карточки), `deletespec` (game uninstall
and homebrew file deletion via library context menu/confirm), `menuspec`
(Settings → System → «Меню и лаунчер»: отмена по умолчанию в диалоге,
установка/обновление hbmenu, восстановление из `.bak`, ошибка платформы;
Tools показывает 5 карточек без лаунчера), `homespec` (установка/обновление/
удаление HOME-меню `desknx_qlaunch.nsp` через строки 2–3, отмена по умолчанию,
ошибка обновления, а в host-режиме — кнопка «Вернуться в системный лаунчер» в
экране меню и Power-меню: отключение автозапуска, запрос перезагрузки, сон и
отсутствие строки Exit), `upspec` (Settings → System → «Обновление из GitHub»:
проверка, установка, «последняя версия», ошибки проверки/установки с повтором,
отмена в busy-фазе), `serialspec` (серийный номер: нормальный маскируется в
отчёте, затёртый `XAW00000000000` даёт warning-строку в Settings и
`serial_status=blanked` в Diagnostics/отчёте, неверная контрольная цифра —
`invalid`), `systemspec` (Settings → «Функции Switch»: системные настройки,
обновление, системное HOME-меню, Album, контроллеры, Mii, профиль; строка
«Системные настройки Switch» в System; ошибка title-override; host-режим —
подтверждение возврата в системный лаунчер с отменой по умолчанию),
`lockspec` (блокировка при старте/пробуждении, A/тап без пароля, авто-сон
через 20 с, установка пароля 4–8 нажатий дважды, сохранение только соли/хеша,
неверный пароль, несовпадение, отмена, пробуждение с паролем, 7 тем
оформления экрана блокировки),
`lifecycle` (события focus/dock/perf: удержанная A не запускает игру после
возврата, системная информация обновляется, ввод снова работает), `stress`
(600 игр + 300 Homebrew: лимиты 512/256 и итог 774 элемента в отчёте),
`parallax` (synthetic gyro
tilt shifts the background while cached cards stay pixel-identical), `wallpapers`
(album JPG/PNG, reload, touch pick,
Win98 solid accent), `fontspec` (custom TTF save + persistence), `honest`
(неизвестные датчики), `corrupt` (восстановление из `.bak` и дефолтов).

> Host-харнесс **не эмулятор**: libnx-сервисы, SD-карта, сеть, потоки, framebuffer
> и реальный рендер проверяются только на консоли. Скриншоты в сценариях —
> синтетические фикстуры.

## 2. Чек-лист проверки на консоли (1.8.7)

Перед релизом или после изменений в Switch-бэкенде:

1. **Холодный старт / онбординг:** первый запуск показывает онбординг; язык,
   тема и масштаб меняются и сохраняются; после «Начать» стол заполняется
   играми/Homebrew (до 6), виджетов автоматически нет; повторный запуск — без
   онбординга.
2. **Навигация/60 FPS:** 2–3 минуты по столу, библиотеке, настройкам; скролл
   библиотеки, смена обоев. В логе `main: perf frames=...` — `work_avg_ms`
   около <16.6, отсутствие регулярных `max_ms` > 33.
3. **Библиотека:** 4 колонки, шторка деталей (кнопка `i`, касание, `B`/`←`),
   фильтры L/R, поиск (системная клавиатура), сортировка, rescan, запуск
   игры и Homebrew, добавление на стол.
4. **SteamGridDB:** поиск → ассеты → превью → применение; **выход из пикера
   во время запроса (Back)**; **новый запрос во время старого**; офлайн-поиск;
   проверить в логе `sgdb: search done results=...`, `sgdb: assets kind=...
   count=...`, `sgdb: preview ready token=...`, `sgdb: cover applied ...`,
   `sgdb: stage=... ms=...`, `platform: sgdb worker stopped`; ошибки
   локализованы и с кнопкой «Повторить».
5. **Конфиг / safe mode:** изменить тему/столы/виджеты → выйти → зайти
   (сохранилось). Испортить `config.json` → восстановление из `.bak`/дефолтов,
   `config.json.corrupt`. Для проверки safe mode: три раза прервать запуск
   (например, выключить консоль во время первых 2 секунд после старта) →
   следующий запуск показывает «Безопасный режим», создаёт
   `config.json.crash`, грузит дефолты; после нормального выхода `boot.state`
   исчезает.
6. **Кэш и диагностика:** Tools → Diagnostics: версия + git build id, кадры
   avg/p95/max, медленные кадры, категории кэша с файлами/байтами; «Очистить
   кэш» уменьшает icons/thumbs/previews/metadata, пользовательская обложка
   остаётся; «Сохранить отчёт» создаёт `sdmc:/switch/DeskNX/diagnostics.txt`;
   кнопки работают с контроллера (←→, A, B) и тачем.
7. **Жизненный цикл:** сон/пробуждение, док/анбокс, отключение/подключение
   Joy-Con, выход во время сканирования, запуск Homebrew/игры с выбранным
   профилем, возврат после ошибки запуска. В логе после возврата/смены дока —
   `app: lifecycle resumed` и/или `app: lifecycle mode=docked/handheld`;
   удержанная в момент возврата A/B не активирует плитку, часы/батарея
   обновляются, параллакс перецентрован.
8. **SD/изображения:** битый `.jpg/.png` в `DeskNX/media` / `Nintendo/Album`
   не роняет приложение; PNG и JPG открываются как обои; пользовательский
   `.ttf` из `DeskNX/fonts` применяется, битый шрифт откатывается на Inter;
   при заполненной/read-only SD приложение показывает ошибку, а не зависает.
9. **Тач и редактор:** удержание плитки ~2 секунды для переноса (короткий свайп
   ничего не двигает и не запускает), drag-and-drop внутри стола и между
   столами (long-press и edge-перенос), **свайп по рабочему столу влево/вправо
   перелистывает на следующий/предыдущий стол** (с учётом «Зацикливать столы»;
   вертикальный скраб не переключает стол), свайпы библиотеки, изменения
   размера/удаление. Верхняя панель Vita/macOS выровнена по центру полосы.
10. **Живые обои и параллакс:** переключение «Живые обои (свечение и параллакс)»
    заметно меняет фон (свечение/волны/ленты vs статичный градиент); при
    включённом режиме фон мягко смещается от наклона консоли (в логе
    `platform: sixaxis handheld ok`/`fullkey ok`), карточки при этом стоят на
    месте; в Reduced Motion параллакс мягче (0.85 амплитуды), а при Анимации выкл
    или выключенных «Живых обоях» отключён. На выбранной карточке виден бегущий
    блик свечения; в Reduced Motion он медленнее, при Анимации выкл замирает.
11. **Виджеты:** часы 2×1 уже с календарём справа, 2×2/3×2/2×3 без пустых
    половин; у виджета контроллеров заряд Joy-Con показан один раз; в виджете
    «Сеть» отображаются Bluetooth вкл/выкл и число Bluetooth-контроллеров; на PS
    Vita верхние показатели выровнены по центру светлой полосы.
12. **Удаление из библиотеки:** контекстное меню (X/«…») → «Удалить с консоли…»
    → диалог с «Отменой» по умолчанию → подтверждение: игра удаляется из
    консоли (`nsDeleteApplicationCompletely`, проверить исчезновение из HOME),
    Homebrew-файл исчезает с SD-карты; карточки на столах и запись библиотеки
    удаляются; ошибки показывают код консоли.
13. **DeskNX как меню (hbmenu):** Settings → System → «Меню и лаунчер» (в
    Tools осталось 5 карточек: Power, Компоновка, Виджеты, Настройки,
    Диагностика): экран показывает состояние `hbmenu.nro`, HOME-меню, оба
    источника и резервные копии;
    «Установить DeskNX как hbmenu» → диалог с «Отменой» по умолчанию (A на
    «Отмене» ничего не меняет, Right + A — устанавливает). В логе
    `menu: backup created` (если прежний hbmenu отличался от DeskNX),
    `menu: install ok`; удержание R при запуске игры открывает DeskNX (title
    override). «Восстановить прежний hbmenu» возвращает `hbmenu.nro` из
    `hbmenu.nro.bak` (`menu: restore ok`), сам DeskNX остаётся в
    `switch/de/desknx.nro`. Для NRO-режима на экране честно указано, что
    системное HOME-меню заменяет только отдельный пакет `desknx_qlaunch.nsp`.
14. **DeskNX как HOME-меню (qlaunch, 1.8.1-1.8.7):** скопировать `desknx.nro` и
    `desknx_qlaunch.nsp` в `sdmc:/switch/de/`; Settings → System → «Меню и
    лаунчер» → «Установить DeskNX как HOME-меню» → проверка предупреждения
    (риск CFW/бан, восстановление) → Right + A. В логе
    `qlaunch: hbl-applet prepared`, `qlaunch: hbmenu backup created` (при
    необходимости), `qlaunch: install ok`.
    Перезагрузить консоль: должен открыться рабочий стол DeskNX как HOME-меню;
    в логе `qlaunch: start version=1.8.7 ... (HOME menu host)`,
    `qlaunch: initial focus=1`, `qlaunch: host ready (Home menu host)`,
    `qlaunch: foreground focus=...` (1.8.3: синхронизация с реальным focus
    state, а не ожидание сообщения AM — иначе был чёрный экран после
    перезагрузки).
    Если консоль всё же загрузилась в чёрный экран: выключить, вынуть SD, с
    компьютера удалить `atmosphere/contents/0100000000001000` и
    `switch/DeskNX/qlaunch.installed`, вставить SD обратно.
    Проверить: запуск игры (логи `qlaunch: app started`, `qlaunch: background`);
    **фоновый рендер (1.8.6):** пока игра на переднем плане, после
    `qlaunch: background` в логе НЕ должно быть строк `main: perf`; после HOME
    (`qlaunch: foreground`) строки `main: perf` возобновляются, это
    подтверждает, что qlaunch не рендерит в фоне.
    **Передача экрана и чёрные рамки (1.8.7):** перед запуском игры на экране
    должен быть полностью тёмный экран «Запуск…» (1.8.7 ждёт 0.18 с, чтобы
    переход завершился); в логе после `launch: executing` ищите
    `qlaunch: request-to-display handling rc=0x00000000` (в `qlInitHost`),
    `qlaunch: transition buffer cleared stage=launch`, `qlaunch: applet msg=51
    focus=...` и `qlaunch: approve display` (если AM прислал
    `AppletMessage_RequestToDisplay`),
    `qlaunch: preselected user parameter sent uid=...` (для игры, принимающей
    пользователя), `qlaunch: app started`, `qlaunch: background focus=...`,
    `main: present stopped for foreground handoff` (однократно) и строки
    `qlaunch: applet msg=<n> focus=<state>` (`focus=` — кэш libnx, обновляемый
    по сообщению 15, поэтому в строках сообщений 1/2 он может отставать на
    один шаг). Если чёрные полосы сверху/снизу
    (или меню в центре) всё ещё видны, зафиксируйте: видны ли они сразу после
    A, во время заставки игры или всю сессию; что в центре — рабочий стол,
    тёмный экран «Запуск…» или сама игра; портатив или ТВ; все ли игры;
    приложите фото/видео и свежий `desknx-live.log`/`desknx.log`. Запуск той же
    игры после HOME (resume) также должен писать `qlaunch: transition buffer
    cleared stage=resume`.
    **Живой лог для FTP:**
    во время работы qlaunch по FTP доступен
    `/switch/DeskNX/desknx-live.log` (обновляется в пределах ~15 с после
    появления новых строк; `logTick()` главного цикла проверяет это и пока
    qlaunch ждёт в фоне во время игры, поэтому строки перед уходом в фон тоже
    попадают в файл; при полной тишине неизменённый файл не переписывается;
    содержит хвост последних 64 КиБ с заголовком версии
    `=== DeskNX ... live log snapshot (tail) ===`), а основной `desknx.log`
    может быть занят запущенным процессом;
    возврат по HOME (`qlaunch: request foreground`, `qlaunch: foreground`,
    `app: lifecycle resumed`, удержанная A не запускает плитку), повторный
    запуск той же игры (resume, `qlaunch: app resumed`, без лишнего диалога),
    запуск другой игры при свёрнутой (диалог «Запуск этой игры закроет
    <название>. Запустить?», «Отмена» по умолчанию; Right + A — закрытие
    прежней и запуск новой, в логе `qlaunch: stopping app`), контекстное меню
    карточки свёрнутой игры начинается с «Закрыть игру» вместо «Запустить»
    (дублирующего пункта «Закрыть приложение» внизу нет, у других карточек
    пункта нет) с подтверждением и логом `qlaunch: closing suspended app by
    user` / `qlaunch: stopping app`, выход игры в HOME, запуск Homebrew (в логе
    `qlaunch: homebrew applet started`, `qlaunch: loader chain-loading`,
    `qlaunch: homebrew finished; loader returns to HOME menu`,
    `qlaunch: applet finished`; файлы
    `atmosphere/contents/010000000000100D/exefs/` должны исчезнуть после
    выхода, системный Album должен открываться как обычно), Home по время
    Homebrew, сон/пробуждение (Power → «Сон консоли», лог
    `qlaunch: sleep sequence`), Power → «Перезагрузка/Выключение» (1.8.7:
    сначала диалог подтверждения с «Отменой» по умолчанию; подтверждение
    пишет `app: power reboot|shutdown ok=1`).
    **Штатные апплеты (1.8.5):** из Settings → «Функции Switch» открыть
    «Альбом», «Контроллеры», «Mii-редактор» и «Профиль пользователя»: в логе
    `qlaunch: stock applet started kind=album|controllers|mii|profile`, апплет
    открывается; во время апплета нажать HOME: апплет закрывается, DeskNX
    возвращается без зависания, в логе `qlaunch: applet exit request
    kind=...`, `qlaunch: applet finished kind=...`, `qlaunch: foreground`
    (если AM не прислал foreground сам, дополнительно будет fallback
    `qlaunch: request foreground source=applet-finished ok`); после возврата
    меню работает. При ошибке запуска показывается существующий тост
    «недоступно», в логе WARN с кодом; ожидание ограничено 2 с на создание и
    2 с на старт, UI не зависает навсегда; повторный запуск при уже активном
    апплете отклоняется с WARN в логе.
    **Возврат в системный лаунчер:** Power → «Вернуться в системный лаунчер»
    (или та же строка в «Меню и лаунчер» / Settings → About) → диалог с
    «Отменой» по умолчанию → Right + A: в логе `qlaunch: restore ok`,
    `app: HOME-menu autostart disabled; returning to system launcher`,
    консоль перезагружается в системный лаунчер; папка
    `atmosphere/contents/0100000000001000` удалена (или восстановлена из
    `.desknx-backup`), `hbmenu.nro` и настройки DeskNX на месте.
    **Аварийное восстановление:** при выключенной консоли удалить
    `sdmc:/atmosphere/contents/0100000000001000` (при необходимости вернуть
    `.desknx-backup` → `0100000000001000`) и, если Album открывает hbloader,
    удалить `sdmc:/atmosphere/contents/010000000000100D/exefs`.
15. **Обновление из GitHub (1.8.2, таймауты/повторы 1.8.6):** Settings → System
    (и About) → «Обновление из GitHub» (A). Оверлей показывает «Проверка
    обновлений…», затем либо «Установлена последняя версия» (A — проверить
    снова), либо «Доступно обновление» с версиями и файлами. В логе
    `update: check http begin/ok`, `update: check ok version=...`.
    **Таймауты и повторы (1.8.6):** проверка API до 30 с на попытку (2 попытки),
    загрузка ассета до 2 попыток с новым соединением (`CURLOPT_FRESH_CONNECT`
    при transient-ошибках сети/таймаута и 429/5xx), таймаут подключения 20 с,
    low-speed 45 с, общий таймаут 600 с на попытку загрузки; отмена работает
    между попытками, временный файл очищается, прежние проверки
    HTTPS/URL/размера/digest/NRO/NSP сохранены. В логе
    `update: download begin ... attempt=`, `update: download retry ...`,
    `update: download fail ... attempt=...`, `update: download ok ...`.
    Нажать A («Установить»): прогресс
    скачивания/установки (`update: download begin ...`, `update: download ok ...`,
    `update: digest ok ...`, `update: install ok ...`), затем экран «Обновление
    установлено» со списком обновлённых файлов. Проверить: `sdmc:/switch/de/desknx.nro`
    и `desknx_qlaunch.nsp` заменены, `hbmenu.nro` обновлён если это DeskNX,
    `atmosphere/contents/0100000000001000/exefs.nsp` обновлён если HOME-меню
    установлено. Закрыть DeskNX и запустить снова (в host-режиме перезагрузить
    консоль) — версия в About/Diagnostics и логе `main: start version=...` новая.
    Проверить отмену (B во время скачивания/проверки — `update: worker stopped`)
    и ошибку без сети/при выключенном Wi‑Fi (экран ошибки, кнопка «Повторить»,
    файлы не повреждены; временные файлы в `cache/update/` отсутствуют).
    Ручной путь обновления через `/switch/de/...` и «Меню и лаунчер» остаётся.
    **Важно:** обновляться можно только на релиз новее текущей версии; после
    выхода 1.8.7 кнопка проверит v1.8.7 и покажет «последняя версия».
16. **Серийный номер / PRODINFO (1.8.2):** Settings → System: строка «Серийный
    номер» — на нормальной консоли «В порядке · XAW…452» (полный серийник не
    показывается); при включённом `blank_prodinfo_*` или затёртом PRODINFO —
    «Затёрт · XAW00000000000» (или «пусто») цветом предупреждения; при
    неверном формате/контрольной цифре — «Некорректный». В логе
    `platform: serial check state=0|1|2|3 raw_len=...`. Tools → Diagnostics:
    строка «Серийный номер» и «Сохранить отчёт» → в
    `sdmc:/switch/DeskNX/diagnostics.txt` поля `serial_status=ok|blanked|invalid|unknown`
    и `serial_masked=...`. Проверить на консоли с включённым скрытием серийника
    (`exosphere.ini`: `blank_prodinfo_emummc=1` / `blank_prodinfo_sysmmc=1`;
    помнить, что `cal0blank=0|1` в hekate_ipl.ini переопределяет exosphere.ini —
    для скрытия нужен `cal0blank=1` или отсутствие ключа) и без него. DeskNX
    никогда не записывает PRODINFO.
17. **Функции Switch (1.8.3):** Settings → «Функции Switch»: проверить
    «Системные настройки Switch» и «Обновление системы Switch» (в режиме
    апплета откроется системный экран настроек/обновления; в host-режиме —
    диалог с «Отменой» по умолчанию и возврат в системный лаунчер; в title
    override — честный экран «Нужен режим апплета»), «Системное HOME-меню»,
    «Альбом», «Контроллеры», «Mii-редактор», «Профиль пользователя». В логе
    `platform: openSystemSettings sams=0xB result=1`, `platform: openMiiEditor`,
    `platform: openUserProfile`, `app: openSystemSettings result=...`.
18. **Экран блокировки (1.8.3, настройки/поведение 1.8.7):** Settings → System:
    строка 8 «Экран блокировки» (тумблер Вкл/Выкл, работает и тачем, и
    Left/Right/A), строка 9 «Пароль» (отдельный тумблер: Вкл запускает ввод
    4–8 нажатий стрелками D-Pad — A готово, B стереть/отмена — и включает
    экран блокировки; Off удаляет пароль и оставляет экран блокировки
    включённым), строка 10 «Заблокировать сейчас». После ввода пароля проверьте тост «Пароль установлен» и что в
    `config.json` есть только `lockSalt`/`lockHash`/`lockLength`, без
    последовательности. **По умолчанию без пароля** при включённом экране
    блокировки на экране написано «Нажмите на экран или любую кнопку»:
    разблокируют тап в любом месте экрана или любая кнопка (A/B/X/Y/D-pad и
    др.). С паролем экран в оформлении текущей темы (Glass/SOCOMA/Win98/macOS/
    PSP/Switch/Vita): часы, дата, батарея, аватар/имя профиля; неверный
    пароль — «Неверный пароль», верный — вход; B стирает. Проверить блокировку
    при перезапуске с включённым «Экран блокировки» и после сна/пробуждения (в
    host-режиме `qlaunch: wake`, `app: lifecycle wake`, `app: lock screen locked
    reason=wake`), авто-сон через ~20 с (`app: lock screen idle auto-sleep`).
    Забыли пароль — удалить поля `lockSalt`/`lockHash`/`lockLength` из
    `config.json` (пароль не восстанавливается).
19. **Темы:** бегло все 10 тем — Win98 (фаски/синие плашки/без градиентов на
    хроме), macOS (светлые карточки, меню-бар, светофор), Switch (плоский
    тёмный, круги в доке, циановый заголовок), Vita (небо/облака, полноразмерные
    обложки на всю плитку без круглых пузырей, читаемый заголовок на скриме,
    светлый тип-чип на light-обложках), PSP Wave (плоский синий хром),
    SOCOMA (Apple-dark), стеклянные пресеты. Выделение карточек — мягкое
    свечение accent→accent2 во всех темах, включая Win98 (оверлей фокуса поверх
    плоского хрома), а не толстая обводка.
20. **Пользовательские изменения 1.8.7 (меню, библиотека, edit mode, свайп,
    профиль):**
    - **Контекстное меню карточки вне edit mode:** только «Запустить» (у
      свёрнутой запущенной игры — «Закрыть игру» первым пунктом вместо
      «Запустить», без дубля внизу), «В избранное/Убрать из избранного»,
      «Обложка…», «Сведения», «Убрать с рабочего стола». Пунктов
      «Переместить на стол…», «Размер…», «Переименовать» и «Обложка
      SteamGridDB…» здесь нет; длинные подписи не обрезаны.
    - **Edit mode:** ZL → X на плитке (или короткий тап по любой ячейке плитки
      в edit mode, не только по её верхнему левому углу) открывает то же меню
      с добавленными «Переместить на стол…» и
      «Размер…»; перетаскивание плитки пальцем по-прежнему перемещает её;
      размер/перемещение вне edit mode недоступны (A на виджете открывает
      «Сведения», а не выбор размера).
    - **Библиотека:** в шторке «Сведения» у игры есть кнопки «Запустить» /
      «Закрыть игру» (для свёрнутой), «В избранное», «На стол…»,
      «Переименовать», «Обложка SteamGridDB» (полная подпись) и «Сведения»; у
      Homebrew — без SteamGridDB, строка «Путь» не обрезана; у виджета —
      «На стол…», «Переименовать», «В избранное», «Сведения». В меню игры
      (X/⋯) есть «Переименовать» и «Обложка SteamGridDB…». Двойной тап/клик по
      свёрнутой игре в сетке возобновляет её (не открывает подтверждение
      закрытия).
    - **Свёрнутая игра:** вокруг её карточки на рабочем столе (и в сетке
      библиотеки) видно сильное зелёно-мятное свечение независимо от фокуса,
      даже когда фокус на другой плитке; после «Закрыть игру» или выхода игры
      свечение исчезает. На зелёных обоях проверьте, что ореол всё равно
      заметен.
    - **Свайп и Reduced Motion:** при включённом Reduced Motion (как в текущем
      конфиге консоли) свайп по рабочему столу и L/R дают заметный плавный
      кроссфейд ~0.20 с (раньше ~0.11 с выглядел мгновенным); при выключенном
      Reduced Motion — слайд полосы контента 0.20 с в сторону свайпа; при
      «Анимации: выкл» — мгновенно.
    - **Профиль:** выбор профиля в топбаре сохраняется, запуск игры в qlaunch
      host идёт от выбранного uid (в логе `qlaunch: launch app ... uid=...`,
      `qlaunch: preselected user parameter sent uid=...`, `qlaunch: app started
      ... uid=...`); в пикере предупреждение о title override полностью видно
      в панели.
    - **Питание:** в Power меню «Перезагрузка консоли» и «Выключение» сначала
      показывают диалог подтверждения с «Отменой» по умолчанию; A на «Отмене»
      закрывает диалог и возвращает в Power-меню без перезагрузки/выключения,
      Right + A выполняет действие.
    - **Прочее:** тач-тумблеры настроек (включая «Масштаб UI», теперь Choice)
      переключаются корректно; в диалогах подтверждения при фокусе на
      «Отмене» подсказка показывает «A / B — отмена».

## 3. Лог и отчёт

- Основной лог: `sdmc:/switch/DeskNX/desknx.log`, предыдущий —
  `desknx-prev.log`; живой лог для FTP во время работы (включая qlaunch host):
  `sdmc:/switch/DeskNX/desknx-live.log` (закрытый файл, хвост последних
  64 КиБ; пишется на старте, в пределах ~15 с после новых строк, в том числе
  в фоне qlaunch, и при выходе); отчёт диагностики — `diagnostics.txt`.
- Полезные маркеры: `=== DeskNX 1.8.7 log start`, `main: start version=1.8.7
  build=...`, `qlaunch: start version=1.8.7`, `qlaunch: initial focus=`,
  `qlaunch: host ready`, `qlaunch: request-to-display handling`,
  `qlaunch: applet msg=`, `qlaunch: approve display`,
  `qlaunch: transition buffer cleared stage=launch|resume`,
  `qlaunch: preselected user parameter sent uid=`,
  `main: present stopped for foreground handoff`,
  `app: power reboot|shutdown ok=`, `launch: executing`,
  `platform: serial check state=`, `update: check ok`,
  `update: download begin`, `update: download retry`, `update: download fail`,
  `update: download ok`, `update: digest ok`, `update: install ok`,
  `update: job finished`, `app: lock screen locked reason=`,
  `app: lock password set`, `app: unlocked reason=`, `app: lifecycle wake`,
  `qlaunch: foreground synced from focus state`,
  `qlaunch: foreground/background`, `qlaunch: app started/resumed/finished`,
  `qlaunch: stopping app`, `qlaunch: closing suspended app by user`,
  `qlaunch: homebrew applet started`, `qlaunch: loader chain-loading`,
  `qlaunch: stock applet started kind=`, `qlaunch: applet exit request`,
  `qlaunch: applet finished`, `qlaunch: applet finished kind=`,
  `qlaunch: applet terminate fallback`,
  `qlaunch: request foreground source=applet-finished ok` (fallback, если AM не
  прислал foreground сам),
  `qlaunch: install ok`, `qlaunch: restore ok`,
  `platform: firmware=`, `platform: sixaxis`, `platform: lifecycle baseline`,
  `app: lifecycle resumed`, `app: lifecycle mode=`, `menu: state`,
  `menu: install ok`, `menu: restore ok`,
  `scan: library cap reached`, `sgdb: http`, `platform: cache trimmed`,
  `deleteApplication:`, `deleteHomebrew:`,
  `app: boot healthy marker written`,
  `scanGames: done`, `scanHomebrew: done`, `platform: album scan root=`,
  `sgdb:`, `flushConfigSave failed`, `assertion failed`, `fatal signal`,
  `out of memory`.
- Если приложение закрылось с ошибкой, приложите `desknx.log`,
  `desknx-prev.log` и crash-report Atmosphère (`sdmc:/atmosphere/crash_reports/`
  или `fatal_errors/`). Отсутствие новой строки `log start` означает падение до
  входа в `main()`.
