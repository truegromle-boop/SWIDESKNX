# STATUS (короткая память проекта)

Обновлено: 2026-12-18.

## Сейчас
- Версия: 1.8.5 выпущена (коммит `8eb328b`, релиз https://github.com/truegromle-boop/SWIDESKNX/releases/tag/v1.8.5).
- Этап плана: завершён очередной шаг «Качества платформы» (этап 2), впереди остатки этапа 2 и этап 3 (1.9.0).
- В 1.8.5 сделан асинхронный запуск штатных апплетов (Альбом, Контроллеры, Mii-редактор, Профиль) в режиме DeskNX как HOME-меню (qlaunch): bounded-wait хелперы вместо блокирующих libnx-функций, tracked kind апплета, HOME закрывает апплет с fallback terminate, чистый `source/stock_applet_args.h` и selftest `stockapplet.*`. NRO/title-override поведение остаётся синхронным.

## В работе
- Незакоммиченных правок кода нет. Ревью `pro-reviewer`: **принять** (после исправления `qlRequestAppletExit`, kind-aware отказа Homebrew и уточнения документации).
- Документация и версии 1.8.5 согласованы (README, TESTING, ARCHITECTURE, SPEC_AUDIT, MASTER_PLAN, STATUS, Makefile, Makefile.qlaunch, version.h; host updateLatestVersion 1.8.6).
- Локально и в CI пройдены host-тесты (включая `stockapplet.*`, `deskspec`, `systemspec`) и сборка NRO/NSP без предупреждений.

## Следующие шаги
1. Пользователю: проверить 1.8.5 на реальной консоли по чек-листу `docs/TESTING.md` (qlaunch host: игры, подтверждение закрытия, «Закрыть приложение», свайпы, асинхронные штатные апплеты, сон/пробуждение, Homebrew) и прислать `desknx.log` при возможности.
2. Закрыть остатки этапа 2: дальнейшее разделение `platform_switch.cpp`, каталог строк, OOM-стресс-тесты, решение по application-режиму Homebrew.
3. Этап 3 (1.9.0): финальная доводка тем Switch/Vita/macOS/PSP, контраст/масштаб, состояния загрузки/ошибок, SteamGridDB, виджеты/галерея.
4. Этап 4 (2.0.0): заморозка конфига/API, аудит документации/лицензий/производительности, полный консольный QA и финальный релиз.

## Блокеры и что нужно от пользователя
- Проверка 1.8.5 на реальной консоли (у агента доступа к консоли нет). 1.8.5 уже записан на SD (NRO, NSP, `hbmenu.nro`, qlaunch override; хэши сверены), пользователь должен загрузить консоль и пройти чек-лист.
- По логу консоли от 18.12.2026 (сессия 1.8.3 qlaunch host): запуск/возобновление/закрытие игр, возврат по HOME, сон/пробуждение и выключение работают; ошибок и крашей нет. Копия лога лежит локально в `hostbuild/console-logs/1.8.5/desknx.log` (в git не коммитится).
- GitHub updater на консоли не скачал обновление: запросы к GitHub падают по таймауту (`rc=28`, `bytes=0`); проверка иногда проходит с задержкой ~8 с. Причина не в метаданных релиза; в 1.8.5 обновление выполнено вручную через FTP/SD. Стоит увеличить таймауты/повторы загрузки в следующем патче.
- Если симптом с чёрными полосами при запуске игры повторится: нужны режим запуска, запустилась ли игра и свежий `sdmc:/switch/DeskNX/desknx.log`.

## Метрики и факты
- 1.8.5: релиз https://github.com/truegromle-boop/SWIDESKNX/releases/tag/v1.8.5, CI run `50332670212` зелёный (Host tests, ASan+UBSan, Build DeskNX).
  - `desknx.nro`: 3 709 207 байт, SHA-256 `8C33C981BB17D536BCA2875BEE240DEBA09B986A2CC18A3B1402235BE3A859B4`.
  - `desknx_qlaunch.nsp`: 1 437 216 байт, SHA-256 `509AD18480777EAD922D4C0B691EDC82A8854E7B8A9DF3C666C0DC85216F932F`.
- 1.8.4: релиз https://github.com/truegromle-boop/SWIDESKNX/releases/tag/v1.8.4, CI run `50274616105` зелёный.
  - `desknx.nro`: SHA-256 `68F8B84934AA30B099C4F271D03ED22F7C21D0AB9B42078BA3A3622F3E69C421`.
  - `desknx_qlaunch.nsp`: SHA-256 `29902A142FE2EEBADE57BD294DE70708C30C2A72ED9B5AEBBEE5F15F1B87F447`.
- Host-набор включает сценарии `deskspec`, `systemspec`, `homespec`, `lockspec`, `upspec` и др.; ASan/UBSan job в CI.
