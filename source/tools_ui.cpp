#include "app.h"

#include <algorithm>

namespace {

constexpr int kToolCount = 8;
constexpr int kToolCols = 4;

int countFavorites(const Config &cfg) {
    int n = 0;
    for (const auto &kv : cfg.items)
        if (kv.second.favorite) ++n;
    return n;
}

int countRecent(const Config &cfg) {
    int n = 0;
    for (const auto &kv : cfg.items)
        if (kv.second.lastPlayed > 0) ++n;
    return n;
}

} // namespace

void App::openTools() {
    overlay_ = Overlay::Tools;
    toolsFocus_ = 0;
    focusArea_ = FocusArea::Content;
    editMode_ = false;
    heldCard_ = -1;
    bumpFocus();
    dirty_ = true;
}

std::string App::toolCardState(int index) const {
    switch (index) {
    case 1: {
        const int n = countRecent(config_);
        return n > 0 ? (std::to_string(n) + (ru() ? " зап." : " items")) : tr("Пока пусто", "No launches yet");
    }
    case 2: {
        const int n = countFavorites(config_);
        return n > 0 ? (std::to_string(n) + (ru() ? " шт." : " items")) : tr("Пока пусто", "None yet");
    }
    case 5: return tr("Доступно", "Available");
    default: return tr("Доступно", "Available");
    }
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
    int dx = (p & Btn::Right ? 1 : 0) - (p & Btn::Left ? 1 : 0);
    int dy = (p & Btn::Down ? 1 : 0) - (p & Btn::Up ? 1 : 0);
    if (dx || dy) {
        int row = toolsFocus_ / kToolCols;
        int col = toolsFocus_ % kToolCols;
        if (dx) col = std::clamp(col + dx, 0, kToolCols - 1);
        if (dy) row = std::clamp(row + dy, 0, kToolCount / kToolCols - 1);
        const int nf = row * kToolCols + col;
        if (nf != toolsFocus_) {
            toolsFocus_ = nf;
            bumpFocus();
            dirty_ = true;
        }
    }
}

void App::activateToolCard(int index) {
    switch (index) {
    case 0: { // Library
        overlay_ = Overlay::None;
        if (config_.filter == "favorites" || config_.filter == "recent") {
            config_.filter = "all";
            rebuildVisible();
            ensureGridVisible();
            saveConfig();
        }
        screen_ = Screen::Library;
        libFocus_ = LibFocus::Grid;
        dirty_ = true;
        return;
    }
    case 1: { // Recent
        overlay_ = Overlay::None;
        config_.filter = "recent";
        rebuildVisible();
        ensureGridVisible();
        libScrollRow_ = static_cast<float>(libScrollTargetRow_);
        saveConfig();
        screen_ = Screen::Library;
        libFocus_ = LibFocus::Grid;
        dirty_ = true;
        return;
    }
    case 2: { // Favorites
        overlay_ = Overlay::None;
        config_.filter = "favorites";
        rebuildVisible();
        ensureGridVisible();
        libScrollRow_ = static_cast<float>(libScrollTargetRow_);
        saveConfig();
        screen_ = Screen::Library;
        libFocus_ = LibFocus::Grid;
        dirty_ = true;
        return;
    }
    case 3: // Power
        openPowerMenu();
        return;
    case 4: // Arrange / Edit
        overlay_ = Overlay::None;
        screen_ = Screen::Desktop;
        focusArea_ = FocusArea::Content;
        if (!editMode_) enterEditMode();
        dirty_ = true;
        return;
    case 5: // Add Widgets
        openAddWidgets();
        return;
    case 6: // Quick Settings
        openQuickSettings();
        return;
    case 7: // Runtime Diagnostics
        openDiagnostics();
        return;
    default:
        return;
    }
}

// ---------------------------------------------------------------------------
// Quick Settings
// ---------------------------------------------------------------------------

void App::openQuickSettings() {
    overlay_ = Overlay::QuickSettings;
    quickSettingsFocus_ = 0;
    focusArea_ = FocusArea::Content;
    bumpFocus();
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
    bumpFocus();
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
    bumpFocus();
    dirty_ = true;
}

void App::navigatePowerMenu(uint32_t p) {
    if (p & Btn::Back) {
        overlay_ = Overlay::None;
        dirty_ = true;
        return;
    }
    int dy = (p & Btn::Down ? 1 : 0) - (p & Btn::Up ? 1 : 0);
    if (dy) {
        powerFocus_ = ((powerFocus_ + dy) % 3 + 3) % 3;
        bumpFocus();
        dirty_ = true;
        return;
    }
    if (p & Btn::Confirm) activatePowerItem(powerFocus_);
}

void App::activatePowerItem(int index) {
    if (index == 0) {
        saveConfig();
        const bool ok = platform_.requestReboot();
        overlay_ = Overlay::None;
        showToast(ok ? tr("Запрошена перезагрузка консоли", "Console reboot requested")
                     : tr("Система отклонила запрос перезагрузки", "The system rejected the reboot request"),
                  ok ? 1 : 2);
        dirty_ = true;
    } else if (index == 1) {
        saveConfig();
        const bool ok = platform_.requestShutdown();
        overlay_ = Overlay::None;
        showToast(ok ? tr("Запрошено выключение консоли", "Console shutdown requested")
                     : tr("Система отклонила запрос выключения", "The system rejected the shutdown request"),
                  ok ? 1 : 2);
        dirty_ = true;
    } else if (index == 2) {
        saveConfig();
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
    dirty_ = true;
}
