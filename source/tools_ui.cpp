#include "app.h"
#include "log.h"

#include <algorithm>

namespace {

constexpr int kToolCount = 6;
constexpr int kToolCols = 6;

} // namespace

void App::openTools() {
    overlay_ = Overlay::Tools;
    toolsFocus_ = 0;
    focusArea_ = FocusArea::Content;
    editMode_ = false;
    heldCard_ = -1;
    focusAnim_ = 1.0f;
    focusAnimActive_ = false;
    dirty_ = true;
}

std::string App::toolCardState(int) const {
    return tr("Доступно", "Available");
}

void App::navigateTools(uint32_t p) {
    if (p & (Btn::Back | Btn::Context)) {
        overlay_ = Overlay::None;
        dirty_ = true;
        return;
    }
    if (p & Btn::Confirm) {
        activateToolCard(toolsFocus_);
        return;
    }
    const int dx = (p & Btn::Right ? 1 : 0) - (p & Btn::Left ? 1 : 0);
    if (dx) {
        const int nf = std::clamp(toolsFocus_ + dx, 0, kToolCount - 1);
        if (nf != toolsFocus_) {
            toolsFocus_ = nf;
            bumpFocus();
            dirty_ = true;
        }
    }
}

void App::activateToolCard(int index) {
    switch (index) {
    case 0: // Power
        openPowerMenu();
        return;
    case 1: // Arrange / Edit
        overlay_ = Overlay::None;
        screen_ = Screen::Desktop;
        focusArea_ = FocusArea::Content;
        if (!editMode_) enterEditMode();
        dirty_ = true;
        return;
    case 2: // Add Widgets
        openAddWidgets();
        return;
    case 3: // Quick Settings
        openQuickSettings();
        return;
    case 4: // Runtime Diagnostics
        openDiagnostics();
        return;
    case 5: // Homebrew Menu (hbmenu.nro) integration
        openMenuSetup();
        return;
    default:
        return;
    }
}

// ---------------------------------------------------------------------------
// DeskNX as a menu: Homebrew Menu (hbmenu.nro) + HOME-menu (qlaunch) package
// ---------------------------------------------------------------------------

void App::refreshMenuState() {
    menuState_ = platform_.queryHomebrewMenuState();
    homeMenuState_ = platform_.queryHomeMenuState();
    LOG_INFO("menu: hbmenu supported=%d target=%d source=%d installed=%d upToDate=%d backup=%d",
             menuState_.supported ? 1 : 0, menuState_.targetPresent ? 1 : 0, menuState_.sourceAvailable ? 1 : 0,
             menuState_.installed ? 1 : 0, menuState_.upToDate ? 1 : 0, menuState_.backupAvailable ? 1 : 0);
    LOG_INFO("menu: home supported=%d target=%d source=%d installed=%d upToDate=%d hbl=%d host=%d",
             homeMenuState_.supported ? 1 : 0, homeMenuState_.targetPresent ? 1 : 0,
             homeMenuState_.sourceAvailable ? 1 : 0, homeMenuState_.installed ? 1 : 0,
             homeMenuState_.upToDate ? 1 : 0, homeMenuState_.hblReady ? 1 : 0,
             platform_.isHomeMenuHost() ? 1 : 0);
}

void App::openMenuSetup() {
    overlay_ = Overlay::MenuSetup;
    menuSetupFocus_ = 0;
    focusArea_ = FocusArea::Content;
    focusAnim_ = 1.0f;
    focusAnimActive_ = false;
    refreshMenuState();
    dirty_ = true;
}

void App::navigateMenuSetup(uint32_t p) {
    if (p & (Btn::Back | Btn::Context)) {
        overlay_ = Overlay::None;
        dirty_ = true;
        return;
    }
    const int dy = (p & Btn::Down ? 1 : 0) - (p & Btn::Up ? 1 : 0);
    if (dy) {
        menuSetupFocus_ = ((menuSetupFocus_ + dy) % 5 + 5) % 5;
        bumpFocus();
        dirty_ = true;
        return;
    }
    if (p & Btn::Confirm) activateMenuSetupItem(menuSetupFocus_);
}

void App::requestReturnToSystemLauncher(Overlay returnTo) {
    ConfirmState cs;
    cs.title = tr("Вернуться в системный лаунчер?", "Return to the system launcher?");
    cs.message = tr("DeskNX будет отключён из автозапуска HOME-меню: файл atmosphere/contents/0100000000001000/exefs.nsp "
                    "удаляется, прежнее HOME-меню возвращается из .desknx-backup (если он есть). Консоль перезагрузится "
                    "в системный лаунчер. Настройки и файлы DeskNX останутся на SD-карте, а hbmenu.nro продолжит "
                    "открывать DeskNX по R.",
                    "DeskNX will be disabled from HOME-menu autostart: atmosphere/contents/0100000000001000/exefs.nsp "
                    "is removed and the previous HOME menu is restored from .desknx-backup (if present). The console "
                    "reboots into the system launcher. DeskNX settings and files stay on the SD card, and hbmenu.nro "
                    "keeps launching DeskNX with R.");
    cs.confirmLabel = tr("Отключить и перезагрузить", "Disable & reboot");
    cs.cancelLabel = tr("Отмена", "Cancel");
    cs.action = ConfirmAction::ReturnToSystemLauncher;
    cs.destructive = true;
    cs.showCancel = true;
    cs.focus = 1;
    cs.returnTo = returnTo;
    openConfirm(cs);
}

void App::activateMenuSetupItem(int index) {
    if (index == 0) {
        if (menuState_.installed && menuState_.upToDate) {
            showToast(tr("DeskNX уже установлен как hbmenu.nro", "DeskNX is already installed as hbmenu.nro"), 0);
            return;
        }
        if (!menuState_.sourceAvailable) {
            showToast(tr("Не найден desknx.nro в sdmc:/switch/de/ — скопируйте его туда и откройте экран снова",
                         "desknx.nro not found in sdmc:/switch/de/ — copy it there and reopen this screen"),
                      2);
            return;
        }
        ConfirmState cs;
        cs.title = menuState_.installed ? tr("Обновить DeskNX в hbmenu?", "Update DeskNX in hbmenu?")
                                         : tr("Установить DeskNX как hbmenu?", "Install DeskNX as hbmenu?");
        cs.message =
            tr("Файл sdmc:/hbmenu.nro будет заменён копией DeskNX. Прежний hbmenu сохранится как hbmenu.nro.bak — "
               "его можно вернуть на этом экране. После установки удерживайте R при запуске игры. Системное HOME-меню "
               "(qlaunch) это не заменяет — для него есть отдельный пункт.",
               "sdmc:/hbmenu.nro will be replaced by a copy of DeskNX. The previous hbmenu is kept as hbmenu.nro.bak "
               "and can be restored from this screen. Afterwards hold R while starting a game. This does not replace "
               "the system HOME menu (qlaunch); a separate row handles that.");
        cs.confirmLabel = menuState_.installed ? tr("Обновить", "Update") : tr("Установить", "Install");
        cs.cancelLabel = tr("Отмена", "Cancel");
        cs.action = ConfirmAction::InstallHomebrewMenu;
        cs.destructive = true;
        cs.showCancel = true;
        cs.focus = 1;
        cs.returnTo = Overlay::MenuSetup;
        openConfirm(cs);
    } else if (index == 1) {
        if (!menuState_.backupAvailable) {
            showToast(tr("Резервная копия hbmenu.nro.bak не найдена",
                         "Backup hbmenu.nro.bak was not found"),
                      0);
            return;
        }
        ConfirmState cs;
        cs.title = tr("Восстановить прежний hbmenu?", "Restore the previous hbmenu?");
        cs.message =
            tr("Файл sdmc:/hbmenu.nro будет заменён копией из hbmenu.nro.bak. Сам DeskNX останется на SD-карте "
               "(sdmc:/switch/de/desknx.nro).",
               "sdmc:/hbmenu.nro will be replaced by the copy stored in hbmenu.nro.bak. DeskNX itself stays on the SD "
               "card (sdmc:/switch/de/desknx.nro).");
        cs.confirmLabel = tr("Восстановить", "Restore");
        cs.cancelLabel = tr("Отмена", "Cancel");
        cs.action = ConfirmAction::RestoreHomebrewMenu;
        cs.destructive = false;
        cs.showCancel = true;
        cs.focus = 1;
        cs.returnTo = Overlay::MenuSetup;
        openConfirm(cs);
    } else if (index == 2) {
        if (!homeMenuState_.supported) {
            showToast(tr("Замена HOME-меню недоступна на этой платформе", "HOME-menu replacement is unavailable here"),
                      0);
            return;
        }
        if (homeMenuState_.installed && homeMenuState_.upToDate) {
            showToast(tr("DeskNX уже установлен как HOME-меню", "DeskNX is already installed as the HOME menu"), 0);
            return;
        }
        if (!homeMenuState_.sourceAvailable) {
            showToast(tr("Не найден desknx_qlaunch.nsp в sdmc:/switch/de/ — скопируйте его на SD-карту и откройте экран снова",
                         "desknx_qlaunch.nsp not found in sdmc:/switch/de/ — copy it to the SD card and reopen this screen"),
                      2);
            return;
        }
        ConfirmState cs;
        cs.title = homeMenuState_.installed ? tr("Обновить HOME-меню DeskNX?", "Update DeskNX HOME menu?")
                                            : tr("Установить DeskNX как HOME-меню?", "Install DeskNX as the HOME menu?");
        cs.message =
            tr("DeskNX заменит системное HOME-меню (atmosphere/contents/0100000000001000/exefs.nsp; прежнее — в "
               ".desknx-backup) и станет hbmenu.nro. Нужна перезагрузка. Homebrew — в режиме апплета. Риск CFW/бан. "
               "Восстановление: кнопка возврата в DeskNX или удаление папки 0100000000001000 при выключенной консоли.",
               "DeskNX will replace the system HOME menu (atmosphere/contents/0100000000001000/exefs.nsp; previous kept "
               "in .desknx-backup) and become hbmenu.nro. A reboot is required. Homebrew runs in applet mode. CFW/ban "
               "risk applies. Recovery: the return button in DeskNX or delete the 0100000000001000 folder with the "
               "console off.");
        cs.confirmLabel = homeMenuState_.installed ? tr("Обновить", "Update") : tr("Установить", "Install");
        cs.cancelLabel = tr("Отмена", "Cancel");
        cs.action = ConfirmAction::InstallHomeMenu;
        cs.destructive = true;
        cs.showCancel = true;
        cs.focus = 1;
        cs.returnTo = Overlay::MenuSetup;
        openConfirm(cs);
    } else if (index == 3) {
        if (platform_.isHomeMenuHost()) {
            requestReturnToSystemLauncher(Overlay::MenuSetup);
            return;
        }
        if (!homeMenuState_.installed) {
            showToast(tr("DeskNX не установлен как HOME-меню", "DeskNX is not installed as the HOME menu"), 0);
            return;
        }
        ConfirmState cs;
        cs.title = tr("Удалить DeskNX из HOME-меню?", "Remove DeskNX from the HOME menu?");
        cs.message = tr("Файл atmosphere/contents/0100000000001000/exefs.nsp будет удалён; прежнее HOME-меню вернётся из "
                        ".desknx-backup, если копия есть. Изменения вступят после перезагрузки. sdmc:/hbmenu.nro и "
                        "данные DeskNX останутся на SD-карте.",
                        "atmosphere/contents/0100000000001000/exefs.nsp will be removed; the previous HOME menu returns "
                        "from .desknx-backup if present. Changes apply after a reboot. sdmc:/hbmenu.nro and DeskNX data "
                        "stay on the SD card.");
        cs.confirmLabel = tr("Удалить", "Remove");
        cs.cancelLabel = tr("Отмена", "Cancel");
        cs.action = ConfirmAction::RestoreHomeMenu;
        cs.destructive = true;
        cs.showCancel = true;
        cs.focus = 1;
        cs.returnTo = Overlay::MenuSetup;
        openConfirm(cs);
    } else {
        overlay_ = Overlay::None;
        dirty_ = true;
    }
}

// ---------------------------------------------------------------------------
// Quick Settings
// ---------------------------------------------------------------------------

void App::openQuickSettings() {
    overlay_ = Overlay::QuickSettings;
    quickSettingsFocus_ = 0;
    focusArea_ = FocusArea::Content;
    focusAnim_ = 1.0f;
    focusAnimActive_ = false;
    dirty_ = true;
}

int App::quickSettingRowCount() const { return 6; }

std::vector<SettingRow> App::quickSettingRows() const {
    std::vector<SettingRow> rows;
    std::string wpName = tr("Недоступно", "Unavailable");
    if (!config_.desktops.empty()) {
        const int di = std::clamp(config_.activeDesktop, 0, static_cast<int>(config_.desktops.size()) - 1);
        wpName = wallpaperName(config_.desktops[static_cast<size_t>(di)].wallpaper);
    }
    rows.push_back({SettingRow::Choice, tr("Тема", "Theme"), themeName(config_.theme), true,
                    tr("Меняет палитру, оформление окон и обои активного рабочего стола.",
                       "Changes the palette, window chrome and the active desktop wallpaper.")});
    rows.push_back({SettingRow::Choice, tr("Обои рабочего стола", "Desktop wallpaper"), wpName, true,
                    tr("Фон активного рабочего стола. Каждый стол хранит свои обои.",
                       "Background of the active desktop. Every desktop keeps its own wallpaper.")});
    rows.push_back({SettingRow::Toggle, tr("Анимации", "Animations"),
                    config_.animations ? tr("Вкл", "On") : tr("Выкл", "Off"), true,
                    tr("Плавные переходы, появление окон и анимации фокуса. При выключении интерфейс меняется мгновенно.",
                       "Smooth transitions, window appearance and focus motion. When off, the UI updates instantly.")});
    rows.push_back({SettingRow::Toggle, tr("Reduced Motion", "Reduced Motion"),
                    !config_.animations ? tr("—", "—") : (config_.reduceMotion ? tr("Вкл", "On") : tr("Выкл", "Off")),
                    config_.animations,
                    config_.animations
                        ? tr("Уменьшает интенсивность движения: переходы становятся короче, состояния остаются понятными.",
                             "Reduces motion intensity: transitions are shorter while state changes stay clear.")
                        : tr("Недоступно, пока анимации выключены. Включите анимации, чтобы настроить Reduced Motion.",
                             "Unavailable while animations are off. Turn animations on to configure Reduced Motion.")});
    rows.push_back({SettingRow::Action, tr("Рабочие столы", "Desktops"), tr("Открыть", "Open"), true,
                    tr("Открыть менеджер рабочих столов: переименование, порядок и удаление.",
                       "Open the desktop manager: rename, reorder and remove desktops.")});
    rows.push_back({SettingRow::Action, tr("Все настройки", "All settings"), tr("Открыть…", "Open…"), true,
                    tr("Перейти к подробным настройкам оформления, рабочего пространства и системы.",
                       "Open the full Appearance, Workspace and System settings.")});
    return rows;
}

void App::quickSettingChange(int row, int delta) {
    if (delta == 0) return;
    switch (row) {
    case 0: changeTheme(delta); break;
    case 1: changeWallpaper(delta); break;
    case 2: toggleAnimations(); break;
    case 3:
        if (config_.animations) toggleReduceMotion();
        break;
    default:
        break;
    }
    dirty_ = true;
}

void App::quickSettingActivate(int row) {
    switch (row) {
    case 0: changeTheme(1); break;
    case 1: changeWallpaper(1); break;
    case 2: toggleAnimations(); break;
    case 3:
        if (config_.animations) toggleReduceMotion();
        break;
    case 4:
        overlay_ = Overlay::None;
        openDesktopManager();
        break;
    case 5: {
        overlay_ = Overlay::None;
        if (screen_ == Screen::Desktop) settingsReturn_ = Screen::Desktop;
        else if (screen_ == Screen::Library) settingsReturn_ = Screen::Library;
        else settingsReturn_ = Screen::Desktop;
        screen_ = Screen::Settings;
        settingsSection_ = 0;
        settingsRow_ = 0;
        settingsTopRow_ = 0;
        settingsScroll_ = 0.0f;
        focusArea_ = FocusArea::Content;
        dirty_ = true;
        break;
    }
    default:
        break;
    }
}

void App::navigateQuickSettings(uint32_t p) {
    if (p & Btn::Back) {
        overlay_ = Overlay::None;
        dirty_ = true;
        return;
    }
    if (p & Btn::Context) {
        overlay_ = Overlay::None;
        dirty_ = true;
        return;
    }
    int dy = (p & Btn::Down ? 1 : 0) - (p & Btn::Up ? 1 : 0);
    int dx = (p & Btn::Right ? 1 : 0) - (p & Btn::Left ? 1 : 0);
    if (dy) {
        const int n = quickSettingRowCount();
        if (n > 0) {
            quickSettingsFocus_ = ((quickSettingsFocus_ + dy) % n + n) % n;
            bumpFocus();
            dirty_ = true;
        }
        return;
    }
    if (dx) {
        quickSettingChange(quickSettingsFocus_, dx);
        dirty_ = true;
        return;
    }
    if (p & Btn::Confirm) {
        quickSettingActivate(quickSettingsFocus_);
        dirty_ = true;
    }
}

// ---------------------------------------------------------------------------
// Add Widgets
// ---------------------------------------------------------------------------

void App::openAddWidgets() {
    overlay_ = Overlay::AddWidgets;
    addWidgetsFocus_ = 0;
    focusArea_ = FocusArea::Content;
    focusAnim_ = 1.0f;
    focusAnimActive_ = false;
    dirty_ = true;
}

void App::navigateAddWidgets(uint32_t p) {
    if (p & (Btn::Back | Btn::Context)) {
        overlay_ = Overlay::None;
        dirty_ = true;
        return;
    }
    const int n = static_cast<int>(WidgetKind::Count);
    int dy = (p & Btn::Down ? 1 : 0) - (p & Btn::Up ? 1 : 0);
    if (dy) {
        addWidgetsFocus_ = ((addWidgetsFocus_ + dy) % n + n) % n;
        bumpFocus();
        dirty_ = true;
        return;
    }
    if (p & Btn::Confirm) {
        activateAddWidget(addWidgetsFocus_);
    }
}

void App::activateAddWidget(int index) {
    if (index < 0 || index >= static_cast<int>(WidgetKind::Count)) return;
    const WidgetKind k = static_cast<WidgetKind>(index);
    const std::string id = widgetItemId(k);
    overlay_ = Overlay::None;
    addItemToDesktop(id, config_.activeDesktop);
    dirty_ = true;
}

// ---------------------------------------------------------------------------
// Power menu
// ---------------------------------------------------------------------------

void App::openPowerMenu() {
    overlay_ = Overlay::Power;
    powerFocus_ = 0;
    focusArea_ = FocusArea::Content;
    focusAnim_ = 1.0f;
    focusAnimActive_ = false;
    dirty_ = true;
}

int App::powerRowCount() const { return platform_.isHomeMenuHost() ? 4 : 3; }

void App::navigatePowerMenu(uint32_t p) {
    if (p & Btn::Back) {
        overlay_ = Overlay::None;
        dirty_ = true;
        return;
    }
    const int rows = powerRowCount();
    int dy = (p & Btn::Down ? 1 : 0) - (p & Btn::Up ? 1 : 0);
    if (dy) {
        powerFocus_ = ((powerFocus_ + dy) % rows + rows) % rows;
        bumpFocus();
        dirty_ = true;
        return;
    }
    if (p & Btn::Confirm) activatePowerItem(powerFocus_);
}

void App::activatePowerItem(int index) {
    const bool host = platform_.isHomeMenuHost();
    if (host) {
        if (index == 0) {
            saveConfig();
            flushConfigSave();
            const bool ok = platform_.requestSleep();
            overlay_ = Overlay::None;
            showToast(ok ? tr("Запрошен сон консоли", "Console sleep requested")
                         : tr("Система отклонила запрос сна", "The system rejected the sleep request"),
                      ok ? 1 : 2);
            dirty_ = true;
        } else if (index == 1) {
            saveConfig();
            flushConfigSave();
            const bool ok = platform_.requestReboot();
            overlay_ = Overlay::None;
            showToast(ok ? tr("Запрошена перезагрузка консоли", "Console reboot requested")
                         : tr("Система отклонила запрос перезагрузки", "The system rejected the reboot request"),
                      ok ? 1 : 2);
            dirty_ = true;
        } else if (index == 2) {
            saveConfig();
            flushConfigSave();
            const bool ok = platform_.requestShutdown();
            overlay_ = Overlay::None;
            showToast(ok ? tr("Запрошено выключение консоли", "Console shutdown requested")
                         : tr("Система отклонила запрос выключения", "The system rejected the shutdown request"),
                      ok ? 1 : 2);
            dirty_ = true;
        } else if (index == 3) {
            requestReturnToSystemLauncher(Overlay::Power);
        }
        return;
    }
    if (index == 0) {
        saveConfig();
        flushConfigSave();
        const bool ok = platform_.requestReboot();
        overlay_ = Overlay::None;
        showToast(ok ? tr("Запрошена перезагрузка консоли", "Console reboot requested")
                     : tr("Система отклонила запрос перезагрузки", "The system rejected the reboot request"),
                  ok ? 1 : 2);
        dirty_ = true;
    } else if (index == 1) {
        saveConfig();
        flushConfigSave();
        const bool ok = platform_.requestShutdown();
        overlay_ = Overlay::None;
        showToast(ok ? tr("Запрошено выключение консоли", "Console shutdown requested")
                     : tr("Система отклонила запрос выключения", "The system rejected the shutdown request"),
                  ok ? 1 : 2);
        dirty_ = true;
    } else if (index == 2) {
        saveConfig();
        flushConfigSave();
        overlay_ = Overlay::None;
        quitRequested_ = true;
        dirty_ = true;
    }
}

// ---------------------------------------------------------------------------
// Runtime Diagnostics
// ---------------------------------------------------------------------------

void App::openDiagnostics() {
    overlay_ = Overlay::Diagnostics;
    focusArea_ = FocusArea::Content;
    diagFocus_ = 2;
    refreshSystem(true);
    cacheStats_ = platform_.queryCacheStats();
    dirty_ = true;
}

void App::activateDiagAction(int index) {
    if (index == 0) {
        platform_.clearCache("");
        cacheStats_ = platform_.queryCacheStats();
        showToast(tr("Кэш очищен", "Cache cleared"), 1);
        dirty_ = true;
    } else if (index == 1) {
        const bool ok = platform_.saveDiagnosticsReport(buildDiagnosticsReport());
        showToast(ok ? tr("Отчёт сохранён: DeskNX/diagnostics.txt", "Report saved: DeskNX/diagnostics.txt")
                     : tr("Не удалось сохранить отчёт", "Could not save report"),
                  ok ? 1 : 2);
        dirty_ = true;
    } else {
        overlay_ = Overlay::None;
        dirty_ = true;
    }
}

void App::navigateDiagnostics(uint32_t p) {
    if (p & (Btn::Back | Btn::Context)) {
        overlay_ = Overlay::None;
        dirty_ = true;
        return;
    }
    int dx = (p & Btn::Right ? 1 : 0) - (p & Btn::Left ? 1 : 0);
    if (dx) {
        diagFocus_ = ((diagFocus_ + dx) % 3 + 3) % 3;
        bumpFocus();
        dirty_ = true;
    }
    if (p & Btn::Confirm) activateDiagAction(diagFocus_);
}

// ---------------------------------------------------------------------------
// First-run onboarding (language, theme, UI scale)
// ---------------------------------------------------------------------------

void App::onboardingChange(int row, int delta) {
    if (row == 0) changeLanguage(delta);
    else if (row == 1) changeTheme(delta >= 0 ? 1 : -1);
    else if (row == 2) toggleUiScale();
    dirty_ = true;
}

void App::closeOnboarding() {
    overlay_ = Overlay::None;
    focusArea_ = FocusArea::Content;
    dirty_ = true;
}

void App::navigateOnboarding(uint32_t p) {
    if (p & Btn::Back) {
        closeOnboarding();
        return;
    }
    int dy = (p & Btn::Down ? 1 : 0) - (p & Btn::Up ? 1 : 0);
    if (dy) {
        onboardingFocus_ = ((onboardingFocus_ + dy) % 4 + 4) % 4;
        bumpFocus();
        dirty_ = true;
        return;
    }
    int dx = (p & Btn::Right ? 1 : 0) - (p & Btn::Left ? 1 : 0);
    if (dx && onboardingFocus_ < 3) {
        onboardingChange(onboardingFocus_, dx);
        return;
    }
    if (p & Btn::Confirm) {
        if (onboardingFocus_ < 3) onboardingChange(onboardingFocus_, 1);
        else closeOnboarding();
    }
}
