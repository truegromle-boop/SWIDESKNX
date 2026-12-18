# STATUS (короткая память проекта)

Обновлено: 2026-12-18.

## Сейчас
- Версия: 1.8.7 выпущена (коммит `81ff4cc`, релиз https://github.com/truegromle-boop/SWIDESKNX/releases/tag/v1.8.7). Предыдущая 1.8.6 выпущена коммитом `1401eb7`.
- Этап плана: этап 2 «Качество платформы» (остатки) и подготовка этапа 3 (1.9.0); 1.8.7 — пользовательский проход по итогам консольного отзыва и UX-аудита субагентов.
- В 1.8.7: контекстное меню карточки сокращено (у свёрнутой игры «Закрыть игру» вместо «Запустить»; «Переместить…»/«Размер…» только в edit mode, в т.ч. по X или короткому тапу по любой ячейке плитки в edit mode; «Переименовать» и «Обложка SteamGridDB» перенесены в библиотеку; A на виджете открывает «Сведения»; меню измеряет ширину по фокусному SemiBold без обрезки подписей), сильное зелёно-мятное свечение вокруг свёрнутой игры на столе и в библиотеке, настройки экрана блокировки (строка 8 тумблер экрана, строка 9 отдельный тумблер пароля с автовключением экрана, строка 10 «Заблокировать сейчас»; по умолчанию без пароля — «Нажмите на экран или любую кнопку», снимается любой кнопкой/тапом), в Reduced Motion смена стола свайпом/L/R получила заметный fade ~0.20 с, Power «Перезагрузка»/«Выключение» требуют подтверждения с «Отменой» по умолчанию, исправлены тач-тумблер «Масштаб UI», обрезка предупреждения профиля, подсказка подтверждения и путь Homebrew в шторке. Для чёрных рамок при запуске игры в qlaunch host: `appletSetHandlesRequestToDisplay(true)` и обработка `AppletMessage_RequestToDisplay` через `appletApproveToDisplay`, очистка applet transition buffer (`appletClearAppletTransitionBuffer(0xFF000000)`) перед foreground-запросом, непрозрачный экран «Запуск…» и ожидание 0.18 с до блокирующего запуска, новые диагностические логи (`qlaunch: request-to-display handling`, `qlaunch: applet msg=`, `qlaunch: approve display`, `qlaunch: transition buffer cleared`, `qlaunch: foreground/background focus=`, `qlaunch: preselected user parameter sent uid=`, `main: present stopped for foreground handoff`). Версии: `APP_VERSION=1.8.7` (Makefile/Makefile.qlaunch), `version.h` 1.8.7, host `updateLatestVersion=1.8.8`.

## В работе
- Незакоммиченных правок кода нет. Ревью `pro-reviewer`: первый вердикт «принять после правок» (тач-тап в edit mode на не-исходной ячейке при `touchHeld`, ширина меню под SemiBold, отсутствие `appletSetHandlesRequestToDisplay(true)`); все замечания исправлены, повторное ревью: **принять**.
- Документация и версии 1.8.7 согласованы (README, TESTING, ARCHITECTURE, SPEC_AUDIT, MASTER_PLAN, STATUS, Makefile, Makefile.qlaunch, version.h; host updateLatestVersion 1.8.8). Host-набор зелёный, включая новые проверки `library.details_rename_and_sgdb_actions`, `lockspec.settings_toggle_and_any_button_unlock`, `touchspec.edit_tap_opens_tile_menu`, `toolspec.power_reboot_requires_confirm`, `toolspec.power_reboot_confirm_executes`.
- Локально чистая сборка NRO и qlaunch NSP без предупреждений; локальный ASan/UBSan недоступен (в msys2 нет `-lasan`/`-lubsan`), но CI job `Host ASan + UBSan` зелёный. CI run `50374954239` (Host tests, Host ASan + UBSan, Build DeskNX) полностью зелёный.

## Следующие шаги
1. Пользователю: доставить/обновить 1.8.7 на SD (F: сейчас не подключён; при доступном FTP файлы заливаются в `/switch/de/`, `/hbmenu.nro` и `/atmosphere/contents/0100000000001000/exefs.nsp`) и проверить по чек-листу `docs/TESTING.md`, особенно: исчезли ли чёрные рамки при запуске игры и какие новые строки в логе (`qlaunch: request-to-display handling`, `applet msg=51`, `approve display`, `transition buffer cleared stage=launch|resume`); заметен ли кроссфейд свайпа в Reduced Motion; включение экрана блокировки из Settings и разблокировка любой кнопкой/тапом; сокращённое контекстное меню, библиотека (Rename/SteamGridDB, путь Homebrew, двойной тап), edit mode (X/тап по любой ячейке плитки, Move/Size, drag), свечение свёрнутой игры, Power confirm, профиль при запуске.
2. Если рамки при запуске игры всё ещё видны: зафиксировать, когда именно (сразу после A / во время заставки / всю сессию), что в центре (рабочий стол, экран «Запуск…» или игра), портатив или ТВ, все ли игры; прислать фото/видео и `desknx-live.log`/`desknx.log`.
3. После консольного подтверждения 1.8.7 — остатки этапа 2 (разделение `platform_switch.cpp`, каталог строк, OOM-стресс-тесты, application-режим Homebrew), затем этап 3 (1.9.0): темы/UX, включая пункты UX-аудита 1.8.7 (интерактивный pager свайпа, единые названия Quick Settings/«Функции Switch»/«Рабочие столы», сортировка «Недавние», читаемость Diagnostics, бейдж свёрнутой игры, профиль в подтверждениях запуска).

## Блокеры и что нужно от пользователя
- Проверка 1.8.7 на реальной консоли (у агента доступа к консоли нет). По 1.8.6 пользователь подтвердил: live-лог 1.8.6 читается по FTP, после `qlaunch: background` нет `main: perf`; также сообщил, что чёрные рамки при запуске игры остались, свайпы столов меняются без заметной анимации, экран блокировки не включался/не показывался, и дал список правок меню/библиотеки/свёрнутой игры/настроек (учтены в 1.8.7). Полная консольная проверка 1.8.6 не завершена.
- Для 1.8.7 на консоли особенно нужны: результат запуска игры из qlaunch host (исчезли ли чёрные рамки; если нет — подробности и лог с `qlaunch: applet msg=`/`approve display`/`transition buffer cleared`), поведение свайпа при Reduced Motion, включение экрана блокировки и разблокировка любой кнопкой/тапом, контекстные меню и свечение, Power confirm.
- Если FTP `192.168.200.82:5000` или `F:` недоступны, файлы 1.8.7 нужно доставить на SD вручную или через обновление из GitHub (релиз v1.8.7 опубликован).
- Консольная проверка штатных апплетов 1.8.5, асинхронного пути и обновления из GitHub на медленной сети остаётся в чек-листе `docs/TESTING.md`.

## Метрики и факты
- 1.8.7: релиз https://github.com/truegromle-boop/SWIDESKNX/releases/tag/v1.8.7, CI run `50374954239` зелёный (Host tests, Host ASan + UBSan, Build DeskNX), ревью `pro-reviewer`: принять.
  - `desknx.nro`: 3 717 399 байт, SHA-256 `EFE3692BF3D08EB64613DF0FEA64B51363345EADDF9EE51AC17532C68A81BE29`.
  - `desknx_qlaunch.nsp`: 1 442 176 байт, SHA-256 `637A85F1E47B17FC1B8C83564B3C578DC6AB2DB731CB6CAD90D37389B699A681`.
- 1.8.6: релиз https://github.com/truegromle-boop/SWIDESKNX/releases/tag/v1.8.6, CI run `50352298062` зелёный.
  - `desknx.nro`: 3 713 303 байта, SHA-256 `97AE42B47A6A3FB2B936BB26F9EB1E88E5D837EE55D047EFB19E4B5C947777E2`.
  - `desknx_qlaunch.nsp`: 1 439 151 байт, SHA-256 `B32922906C6BBCD706D2230690A81C66C13B5EEA0C3445F21B56D20C2F33619E`.
- 1.8.5: релиз https://github.com/truegromle-boop/SWIDESKNX/releases/tag/v1.8.5, CI run `50332670212` зелёный.
  - `desknx.nro`: SHA-256 `8C33C981BB17D536BCA2875BEE240DEBA09B986A2CC18A3B1402235BE3A859B4`.
  - `desknx_qlaunch.nsp`: SHA-256 `509AD18480777EAD922D4C0B691EDC82A8854E7B8A9DF3C666C0DC85216F932F`.
- Host-набор включает `deskspec`, `systemspec`, `homespec`, `lockspec`, `upspec`, а также selftest `logring.*`, `updateretry.*`, `stockapplet.*`; ASan/UBSan job в CI.
- Локальный консольный лог 1.8.3 (сессии до 1.8.3) лежит в `hostbuild/console-logs/1.8.5/desknx.log` (не в git); живой лог 1.8.6 подтвердил запуск DBI и отсутствие `main: perf` после `qlaunch: background`.
