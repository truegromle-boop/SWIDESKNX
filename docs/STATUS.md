# STATUS (короткая память проекта)

Обновлено: 2026-12-18.

## Сейчас
- Версия: 1.8.6 выпущена (коммит `1401eb7`, релиз https://github.com/truegromle-boop/SWIDESKNX/releases/tag/v1.8.6).
- Этап плана: завершён очередной шаг «Качества платформы» (этап 2), впереди остатки этапа 2 и этап 3 (1.9.0).
- В 1.8.6 исправлен фоновый рендер qlaunch host (render gate только по `qlForeground_`, safety net разрешён для свёрнутой игры `qlAppSuspended_`), увеличены таймауты и добавлены повторы загрузки GitHub updater (retry-политика в `source/update_retry.h`, overflow даёт `too_large`), добавлен закрытый живой лог `desknx-live.log` (хвост 64 КиБ в `source/log_ring.h`, `logTick()` главного цикла, crash-пути не берут lock и не пишут снапшот).

## В работе
- Незакоммиченных правок кода нет. Ревью `pro-reviewer`: **принять** (после исправления crash path, замены spinlock на libnx `Mutex`, добавления `logTick()`, safety net для свёрнутой игры, `update_retry.h`/overflow).
- Документация и версии 1.8.6 согласованы (README, TESTING, ARCHITECTURE, SPEC_AUDIT, MASTER_PLAN, STATUS, Makefile, Makefile.qlaunch, version.h; host updateLatestVersion 1.8.7); в `selftest` добавлены `logring.*` и `updateretry.*`.
- Локально и в CI пройдены host-тесты, ASan/UBSan и сборка NRO/NSP без предупреждений.

## Следующие шаги
1. Пользователю: проверить 1.8.6 на реальной консоли по чек-листу `docs/TESTING.md` (qlaunch host: отсутствие `main: perf` при игре на переднем плане и возобновление после HOME, `desknx-live.log` по FTP, обновление из GitHub с новыми таймаутами/повторами; игры, подтверждение закрытия, «Закрыть приложение», свайпы, асинхронные штатные апплеты, сон/пробуждение, Homebrew).
2. Закрыть остатки этапа 2: дальнейшее разделение `platform_switch.cpp`, каталог строк, OOM-стресс-тесты, решение по application-режиму Homebrew.
3. Этап 3 (1.9.0): финальная доводка тем Switch/Vita/macOS/PSP, контраст/масштаб, состояния загрузки/ошибок, SteamGridDB, виджеты/галерея.
4. Этап 4 (2.0.0): заморозка конфига/API, аудит документации/лицензий/производительности, полный консольный QA и финальный релиз.

## Блокеры и что нужно от пользователя
- Проверка 1.8.5/1.8.6 на реальной консоли (у агента доступа к консоли нет). 1.8.5 был записан на SD; 1.8.6 нужно доставить на SD (F: сейчас не подключён) или обновлением из GitHub и проверить по чек-листу.
- Консольная проверка 1.8.5 ещё не завершена; по логу консоли от 18.12.2026 (сессия 1.8.3 qlaunch host) запуск/возобновление/закрытие игр, возврат по HOME, сон/пробуждение и выключение работают, ошибок и крашей нет. Копия лога лежит локально в `hostbuild/console-logs/1.8.5/desknx.log` (в git не коммитится).
- В том же логе видно, что qlaunch после `qlaunch: background` продолжал рендерить и писать `main: perf` во время игры (исправлено в 1.8.6), а GitHub updater падал по таймауту (`rc=28`, `bytes=0`); в 1.8.6 увеличены таймауты и добавлены повторы, результат ещё требует консольной проверки.
- Если симптом с чёрными полосами при запуске игры повторится: нужны режим запуска, запустилась ли игра и свежий `sdmc:/switch/DeskNX/desknx.log` (или `desknx-live.log` по FTP, пока qlaunch запущен).

## Метрики и факты
- 1.8.6: релиз https://github.com/truegromle-boop/SWIDESKNX/releases/tag/v1.8.6, CI run `50352298062` зелёный (Host tests, ASan+UBSan, Build DeskNX).
  - `desknx.nro`: 3 713 303 байта, SHA-256 `97AE42B47A6A3FB2B936BB26F9EB1E88E5D837EE55D047EFB19E4B5C947777E2`.
  - `desknx_qlaunch.nsp`: 1 439 151 байт, SHA-256 `B32922906C6BBCD706D2230690A81C66C13B5EEA0C3445F21B56D20C2F33619E`.
- 1.8.5: релиз https://github.com/truegromle-boop/SWIDESKNX/releases/tag/v1.8.5, CI run `50332670212` зелёный.
  - `desknx.nro`: SHA-256 `8C33C981BB17D536BCA2875BEE240DEBA09B986A2CC18A3B1402235BE3A859B4`.
  - `desknx_qlaunch.nsp`: SHA-256 `509AD18480777EAD922D4C0B691EDC82A8854E7B8A9DF3C666C0DC85216F932F`.
- Host-набор включает `deskspec`, `systemspec`, `homespec`, `lockspec`, `upspec`, а также selftest `logring.*`, `updateretry.*`, `stockapplet.*`; ASan/UBSan job в CI.
