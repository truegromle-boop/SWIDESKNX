# STATUS (короткая память проекта)

Обновлено: 2026-12-18.

## Сейчас
- Версия: 1.8.6 выпущена (коммит `1401eb7`, релиз https://github.com/truegromle-boop/SWIDESKNX/releases/tag/v1.8.6); в работе **1.8.7** (изменения в рабочем дереве, ревью/CI/релиз впереди).
- Этап плана: этап 2 «Качество платформы» (остатки) и подготовка этапа 3 (1.9.0); 1.8.7 — пользовательский проход по итогам консольного отзыва и UX-аудита субагентов.
- В 1.8.7: контекстное меню карточки сокращено (у свёрнутой игры «Закрыть игру» вместо «Запустить»; «Переместить…»/«Размер…» только в edit mode, в т.ч. по X или короткому тапу в edit mode; «Переименовать» и «Обложка SteamGridDB» перенесены в библиотеку; A на виджете открывает «Сведения»; меню измеряет ширину по меткам), сильное зелёно-мятное свечение вокруг свёрнутой игры на столе и в библиотеке, настройки экрана блокировки (строка 8 тумблер экрана, строка 9 отдельный тумблер пароля, строка 10 «Заблокировать сейчас»; по умолчанию без пароля — «Нажмите на экран или любую кнопку», снимается любой кнопкой/тапом), в Reduced Motion смена стола свайпом/L/R получила заметный fade ~0.20 с, Power «Перезагрузка»/«Выключение» требуют подтверждения с «Отменой» по умолчанию, исправлены тач-тумблер «Масштаб UI», обрезка предупреждения профиля, подсказка подтверждения и путь Homebrew в шторке. Для чёрных рамок при запуске игры в qlaunch host: очистка applet transition buffer перед foreground-запросом, обработка `AppletMessage_RequestToDisplay` через `appletApproveToDisplay`, непрозрачный экран «Запуск…» и ожидание 0.18 с до блокирующего запуска, новые диагностические логи (`qlaunch: applet msg=`, `qlaunch: approve display`, `qlaunch: transition buffer cleared`, `qlaunch: foreground/background focus=`, `qlaunch: preselected user parameter sent uid=`, `main: present stopped for foreground handoff`). Версии: `APP_VERSION=1.8.7` (Makefile/Makefile.qlaunch), `version.h` 1.8.7, host `updateLatestVersion=1.8.8`.

## В работе
- 1.8.7: локально `tools/run_host_tests.sh` зелёный (включая новые проверки `library.details_rename_and_sgdb_actions`, `lockspec.settings_toggle_and_any_button_unlock`, `touchspec.edit_tap_opens_tile_menu`, `toolspec.power_reboot_requires_confirm`, `toolspec.power_reboot_confirm_executes`), чистая сборка NRO и qlaunch NSP прошла без предупреждений. Локальный ASan/UBSan запуск недоступен (в msys2 нет `-lasan`/`-lubsan`); санитайзеры проверит CI job `Host ASan + UBSan`.
- Ревью `pro-reviewer`: первый вердикт «принять после правок» (блокеры/важное: тач-тап в edit mode на не-исходной ячейке при `touchHeld` в кадре touchDown, ширина меню под фокусный SemiBold, отсутствие `appletSetHandlesRequestToDisplay(true)`); все три пункта и мелкие замечания (подсказка lock, reason=tap, формулировки доков, сбросы состояния, тест подтверждения Power) исправлены. Повторное ревью: **принять**, блокеров и важных замечаний нет. Следующий шаг — коммит, push, CI, релиз v1.8.7.
- Документация 1.8.7 обновлена в рабочем дереве (README, TESTING, ARCHITECTURE, SPEC_AUDIT, MASTER_PLAN, STATUS); после ревью/релиза проверить согласованность и записать факты CI/хеши.

## Следующие шаги
1. Получить вердикт `pro-reviewer`, исправить блокеры/важное, повторить проверку.
2. Закоммитить 1.8.7, дождаться зелёного CI (Host tests, ASan+UBSan, Build DeskNX), скачать артефакты CI, опубликовать GitHub Release v1.8.7 с SHA-256, обновить STATUS и push.
3. Обновить SD/консоль (F: или FTP) файлами 1.8.7 и передать пользователю чек-лист из `docs/TESTING.md` (особенно: пропали ли чёрные рамки при запуске игры и новые логи; свайп в Reduced Motion; настройки/поведение экрана блокировки; контекстные меню/библиотека/edit mode/свечение свёрнутой игры; Power confirm; профиль при запуске).
4. После консольного подтверждения 1.8.7 — остатки этапа 2 (разделение `platform_switch.cpp`, каталог строк, OOM-стресс-тесты, application-режим Homebrew), затем этап 3 (1.9.0): темы/UX, включая пункты UX-аудита 1.8.7 (интерактивный pager свайпа, единые названия Quick Settings/«Функции Switch»/«Рабочие столы», сортировка «Недавние», читаемость Diagnostics, бейдж свёрнутой игры, профиль в подтверждениях запуска).

## Блокеры и что нужно от пользователя
- Проверка 1.8.7 на реальной консоли (у агента доступа к консоли нет). По 1.8.6 пользователь подтвердил: live-лог 1.8.6 читается по FTP, после `qlaunch: background` нет `main: perf`; также сообщил, что чёрные рамки при запуске игры остались, свайпы столов меняются без заметной анимации, экран блокировки не включался/не показывался, и дал список правок меню/библиотеки/свёрнутой игры/настроек (учтены в 1.8.7). Полная консольная проверка 1.8.6 не завершена.
- Для 1.8.7 на консоли особенно нужны: результат запуска игры из qlaunch host (исчезли ли чёрные рамки; если нет — когда/где видны, портатив/ТВ, фото/видео и лог с `qlaunch: applet msg=`, `qlaunch: approve display`, `qlaunch: transition buffer cleared`), поведение свайпа при Reduced Motion, включение экрана блокировки и разблокировка любой кнопкой/тапом, контекстные меню и свечение, Power confirm.
- Если FTP `192.168.200.82:5000` или `F:` недоступны, файлы 1.8.7 нужно будет доставить на SD вручную или через обновление из GitHub после публикации релиза.
- Консольная проверка штатных апплетов 1.8.5, асинхронного пути и обновления из GitHub на медленной сети остаётся в чек-листе `docs/TESTING.md`.

## Метрики и факты
- 1.8.7 (до релиза): локальные host-тесты и чистая сборка NRO/NSP успешны; CI/релиз/хеши будут добавлены после публикации. Новые проверки: `library.details_rename_and_sgdb_actions`, `lockspec.settings_toggle_and_any_button_unlock`, `touchspec.edit_tap_opens_tile_menu`, `toolspec.power_reboot_requires_confirm`, `toolspec.power_reboot_confirm_executes`.
- 1.8.6: релиз https://github.com/truegromle-boop/SWIDESKNX/releases/tag/v1.8.6, CI run `50352298062` зелёный (Host tests, ASan+UBSan, Build DeskNX).
  - `desknx.nro`: 3 713 303 байта, SHA-256 `97AE42B47A6A3FB2B936BB26F9EB1E88E5D837EE55D047EFB19E4B5C947777E2`.
  - `desknx_qlaunch.nsp`: 1 439 151 байт, SHA-256 `B32922906C6BBCD706D2230690A81C66C13B5EEA0C3445F21B56D20C2F33619E`.
- 1.8.5: релиз https://github.com/truegromle-boop/SWIDESKNX/releases/tag/v1.8.5, CI run `50332670212` зелёный.
  - `desknx.nro`: SHA-256 `8C33C981BB17D536BCA2875BEE240DEBA09B986A2CC18A3B1402235BE3A859B4`.
  - `desknx_qlaunch.nsp`: SHA-256 `509AD18480777EAD922D4C0B691EDC82A8854E7B8A9DF3C666C0DC85216F932F`.
- Host-набор включает `deskspec`, `systemspec`, `homespec`, `lockspec`, `upspec`, а также selftest `logring.*`, `updateretry.*`, `stockapplet.*`; ASan/UBSan job в CI.
- Локальный консольный лог 1.8.3 (сессии до 1.8.3) лежит в `hostbuild/console-logs/1.8.5/desknx.log` (не в git); живой лог 1.8.6 подтвердил запуск DBI и отсутствие `main: perf` после `qlaunch: background`.
