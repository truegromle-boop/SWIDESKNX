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

### Сценарии

`first` (онбординг ru↔en, тема/масштаб, game-first стол без авто-виджетов,
запуск игры), `rich` (меню карточки, размеры, обложки, детали, edit mode,
столы, ошибки запуска), `edit` (перенос в edit mode), `launch` (запуск игры и
Homebrew + chain-load quit), `library` (фильтры L/R, карточка Lost Quest,
шторка деталей, запуск/ошибка, детали, виджет, поиск RU/EN, пустой результат,
сброс, rescan, сортировка, скролл, меню, «На стол»), `settings` (разделы,
тема/акцент/обои, язык EN, сохранение + `.bak`), `confirm`, `dm` (менеджер
столов, добавление/переименование/удаление), `themes`, `profiles` (галерея,
контроллеры, выбор профиля, запуск с UID, title-override note), `toolspec`
(Tools, Quick Settings, Add Widgets, Power, Diagnostics, фильтры Recent/
Favorites, настройки), `touchspec` (drag в edit mode, свайп библиотеки),
`review` (все 6 размеров виджетов + 6 тем: desktop/settings/library/tools/
profiles/picker/desktop manager), `dndspec` (2 s long-press drag, edge-cross-desktop,
controller carry, mid-slide, short swipe ignored), `deletespec` (game uninstall
and homebrew file deletion via library context menu/confirm), `menuspec` (шестая
карточка Tools → экран «DeskNX как меню»: отмена по умолчанию в диалоге,
установка/обновление hbmenu, восстановление из `.bak`, ошибка платформы),
`homespec` (установка/обновление/удаление HOME-меню `desknx_qlaunch.nsp` через
строки 2–3, отмена по умолчанию, ошибка обновления, а в host-режиме — кнопка
«Вернуться в системный лаунчер» в экране меню и Power-меню: отключение
автозапуска, запрос перезагрузки, сон и отсутствие строки Exit),
`upspec` (Settings → System → «Обновление из GitHub»: проверка, установка,
«последняя версия», ошибки проверки/установки с повтором, отмена в busy-фазе),
`serialspec` (серийный номер: нормальный маскируется в отчёте, затёртый
`XAW00000000000` даёт warning-строку в Settings и `serial_status=blanked` в
Diagnostics/отчёте, неверная контрольная цифра — `invalid`),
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

## 2. Чек-лист проверки на консоли (1.8.2)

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
   столами (long-press и edge-перенос), свайпы библиотеки, изменения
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
13. **DeskNX как меню (hbmenu):** Tools → «Меню и лаунчер»: экран показывает
    состояние `hbmenu.nro`, HOME-меню, оба источника и резервные копии;
    «Установить DeskNX как hbmenu» → диалог с «Отменой» по умолчанию (A на
    «Отмене» ничего не меняет, Right + A — устанавливает). В логе
    `menu: backup created` (если прежний hbmenu отличался от DeskNX),
    `menu: install ok`; удержание R при запуске игры открывает DeskNX (title
    override). «Восстановить прежний hbmenu» возвращает `hbmenu.nro` из
    `hbmenu.nro.bak` (`menu: restore ok`), сам DeskNX остаётся в
    `switch/de/desknx.nro`. Для NRO-режима на экране честно указано, что
    системное HOME-меню заменяет только отдельный пакет `desknx_qlaunch.nsp`.
14. **DeskNX как HOME-меню (qlaunch, 1.8.1):** скопировать `desknx.nro` и
    `desknx_qlaunch.nsp` в `sdmc:/switch/de/`; Tools → «Меню и лаунчер» →
    «Установить DeskNX как HOME-меню» → проверка предупреждения (риск CFW/бан,
    восстановление) → Right + A. В логе `qlaunch: hbl-applet prepared`,
    `qlaunch: hbmenu backup created` (при необходимости), `qlaunch: install ok`.
    Перезагрузить консоль: должен открыться рабочий стол DeskNX как HOME-меню;
    в логе `qlaunch: start version=1.8.2 ... (HOME menu host)`,
    `qlaunch: host ready (Home menu host)`, `qlaunch: foreground`.
    Проверить: запуск игры (логи `qlaunch: app started`, `qlaunch: background`),
    возврат по HOME (`qlaunch: request foreground`, `qlaunch: foreground`,
    `app: lifecycle resumed`, удержанная A не запускает плитку), повторный
    запуск той же игры (resume, `qlaunch: app resumed`), запуск другой игры
    (остановка прежней), выход игры в HOME, запуск Homebrew (в логе
    `qlaunch: homebrew applet started`, `qlaunch: loader chain-loading`,
    `qlaunch: homebrew finished; loader returns to HOME menu`,
    `qlaunch: applet finished`; файлы
    `atmosphere/contents/010000000000100D/exefs/` должны исчезнуть после
    выхода, системный Album должен открываться как обычно), Home по время
    Homebrew, сон/пробуждение (Power → «Сон консоли», лог
    `qlaunch: sleep sequence`), Power → «Перезагрузка/Выключение».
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
15. **Обновление из GitHub (1.8.2):** Settings → System (и About) → «Обновление
    из GitHub» (A). Оверлей показывает «Проверка обновлений…», затем либо
    «Установлена последняя версия» (A — проверить снова), либо «Доступно
    обновление» с версиями и файлами. В логе `update: check http begin/ok`,
    `update: check ok version=...`. Нажать A («Установить»): прогресс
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
    **Важно:** обновляться можно только на релиз новее текущей версии; после
    выхода 1.8.2 кнопка проверит v1.8.2 и покажет «последняя версия».
16. **Серийный номер / PRODINFO (1.8.2):** Settings → System: строка «Серийный
    номер» — на нормальной консоли «В порядке · XAW…452» (полный серийник не
    показывается); при включённом `blank_prodinfo_*` или затёртом PRODINFO —
    «Затёрт · XAW00000000000» (или «пусто») цветом предупреждения; при
    неверном формате/контрольной цифре — «Некорректный». В логе
    `platform: serial check state=0|1|2|3 raw_len=...`. Tools → Diagnostics:
    строка «Серийный номер» и «Сохранить отчёт» → в
    `sdmc:/switch/DeskNX/diagnostics.txt` поля `serial_status=ok|blanked|invalid|unknown`
    и `serial_masked=...`. Проверить на консоли с `blank_prodinfo_emummc=1`
    (или `exosphere.ini`/Incognito) и без него.
17. **Темы:** бегло все 10 тем — Win98 (фаски/синие плашки/без градиентов на
    хроме), macOS (светлые карточки, меню-бар, светофор), Switch (плоский
    тёмный, круги в доке, циановый заголовок), Vita (небо/облака, полноразмерные
    обложки на всю плитку без круглых пузырей, читаемый заголовок на скриме,
    светлый тип-чип на light-обложках), PSP Wave (плоский синий хром),
    SOCOMA (Apple-dark), стеклянные пресеты. Выделение карточек — мягкое
    свечение accent→accent2 во всех темах, включая Win98 (оверлей фокуса поверх
    плоского хрома), а не толстая обводка.

## 3. Лог и отчёт

- Основной лог: `sdmc:/switch/DeskNX/desknx.log`, предыдущий —
  `desknx-prev.log`; отчёт диагностики — `diagnostics.txt`.
- Полезные маркеры: `=== DeskNX 1.8.2 log start`, `main: start version=1.8.2
  build=...`, `qlaunch: start version=1.8.2`, `qlaunch: host ready`,
  `platform: serial check state=`, `update: check ok`, `update: download ok`,
  `update: digest ok`, `update: install ok`, `update: job finished`,
  `qlaunch: foreground/background`, `qlaunch: app started/resumed/finished`,
  `qlaunch: homebrew applet started`, `qlaunch: loader chain-loading`,
  `qlaunch: applet finished`, `qlaunch: install ok`, `qlaunch: restore ok`,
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
