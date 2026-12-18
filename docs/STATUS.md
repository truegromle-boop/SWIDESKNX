# STATUS (короткая память проекта)

Обновлено: 2026-12-18.

## Сейчас
- Версия в работе: 1.8.5, готова к коммиту и релизу (последний выпущенный релиз: 1.8.4, коммит `4adac42`).
- Этап плана: «Качество платформы» (этап 2), релиз 1.8.5.
- В 1.8.5 сделан асинхронный запуск штатных апплетов (Альбом, Контроллеры, Mii-редактор, Профиль) в режиме DeskNX как HOME-меню (qlaunch): bounded-wait хелперы вместо блокирующих libnx-функций, tracked kind апплета, HOME закрывает апплет с fallback terminate, чистый `source/stock_applet_args.h` и selftest `stockapplet.*`. NRO/title-override поведение остаётся синхронным.

## В работе
- Правки `source/platform_switch.cpp` и `source/stock_applet_args.h` завершены; ревью `pro-reviewer`: **принять** (после исправления `qlRequestAppletExit`, kind-aware отказа Homebrew и уточнения документации).
- Документация и версии 1.8.5 обновлены (README, TESTING, ARCHITECTURE, SPEC_AUDIT, MASTER_PLAN, Makefile, Makefile.qlaunch, version.h, host updateLatestVersion 1.8.6).
- Локально пройдены host-тесты (включая `stockapplet.*`, `deskspec`, `systemspec`) и сборка NRO/NSP без предупреждений. Предстоят commit/push, CI, GitHub Release 1.8.5.

## Следующие шаги
1. Закоммитить и запушить 1.8.5, дождаться зелёного CI (Host tests, ASan+UBSan, Build DeskNX), скачать артефакты CI и опубликовать GitHub Release v1.8.5 с SHA-256.
2. Передать пользователю чек-лист консольной проверки 1.8.5 (qlaunch host: игры, подтверждение закрытия, «Закрыть приложение», свайпы, асинхронные штатные апплеты, сон/пробуждение, Homebrew).
3. Закрыть остатки этапа 2: дальнейшее разделение `platform_switch.cpp`, каталог строк, OOM-стресс-тесты, решение по application-режиму Homebrew.
4. Этап 3 (1.9.0): финальная доводка тем Switch/Vita/macOS/PSP, контраст/масштаб, состояния загрузки/ошибок, SteamGridDB, виджеты/галерея.
5. Этап 4 (2.0.0): заморозка конфига/API, аудит документации/лицензий/производительности, полный консольный QA и финальный релиз.

## Блокеры и что нужно от пользователя
- Проверка 1.8.4/1.8.5 на реальной консоли (у агента доступа к консоли нет). Пользователь пока не может прислать логи; предыдущая версия с заменой qlaunch работала хорошо.
- Если симптом с чёрными полосами при запуске игры повторится: нужны режим запуска, запустилась ли игра и `sdmc:/switch/DeskNX/desknx.log`.
- SD-карта (`F:`) сейчас не подключена, прямое обновление файлов на SD недоступно; обновление через GitHub updater или вручную пользователем.

## Метрики и факты
- 1.8.4: релиз https://github.com/truegromle-boop/SWIDESKNX/releases/tag/v1.8.4, CI run `50274616105` зелёный (Host tests, ASan+UBSan, Build DeskNX).
  - `desknx.nro`: 3 709 207 байт, SHA-256 `68F8B84934AA30B099C4F271D03ED22F7C21D0AB9B42078BA3A3622F3E69C421`.
  - `desknx_qlaunch.nsp`: 1 436 717 байт, SHA-256 `29902A142FE2EEBADE57BD294DE70708C30C2A72ED9B5AEBBEE5F15F1B87F447`.
- 1.8.5: локальные host-тесты и сборка NRO/NSP зелёные, ревью принято; CI и релиз ещё впереди.
- Host-набор включает сценарии `deskspec`, `systemspec`, `homespec`, `lockspec`, `upspec` и др.; ASan/UBSan job в CI.
