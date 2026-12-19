#include "app.h"
#include "resource_limits.h"
#include "log.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace {
constexpr float kPi = 3.14159265358979323846f;
// Holding a finger on a desktop tile for this long enters edit-drag mode.
// Short taps and accidental swipes stay normal taps so the layout is not moved by
// mistake.
constexpr float kDesktopTouchLongPressSec = 2.0f;
// Horizontal touch movement needed to flip to the next/previous desktop. The
// gesture must be mostly horizontal, and a scrub beyond the tap slop cancels
// both tap activation and long-press edit pickup.
constexpr float kDesktopSwipeThreshold = 72.0f;
constexpr float kDesktopSwipeAxisRatio = 1.2f;
constexpr float kDesktopTouchSlop = 18.0f;
// Touch movement allowed while a tap on an edit-mode tile is still a tap.
// Hardware sets touchHeld on the touchDown frame too, so the first frames must
// not re-derive the tile cell from the finger position.
constexpr float kEditTouchSlop = 24.0f;

bool stripInt(const std::string &s, const char *prefix, int &out) {
    size_t n = std::strlen(prefix);
    if (s.size() <= n || s.compare(0, n, prefix) != 0) return false;
    return parseIntStrict(s.substr(n), out);
}

bool splitPair(const std::string &s, const char *prefix, int &a, int &b) {
    size_t n = std::strlen(prefix);
    if (s.size() <= n || s.compare(0, n, prefix) != 0) return false;
    std::string rest = s.substr(n);
    size_t colon = rest.find(':');
    if (colon == std::string::npos) return false;
    return parseIntStrict(rest.substr(0, colon), a) && parseIntStrict(rest.substr(colon + 1), b);
}

} // namespace

App::App(Platform &platform) : platform_(platform) {}

App::~App() = default;

const char *App::tr(const char *ruText, const char *enText) const {
    return config_.language == "ru" ? ruText : enText;
}

// ---------------------------------------------------------------------------
// Lifecycle
// ---------------------------------------------------------------------------

bool App::init() {
    LOG_INFO("app: init begin");
    if (!platform_.init()) {
        LOG_ERROR("app: platform init failed");
        return false;
    }
    LOG_INFO("app: loading config");
    bootAttempts_ = platform_.loadBootAttempt();
    if (bootAttempts_ >= 3) {
        // Boot guard: repeated unfinished starts quarantine the active config
        // and bring up safe defaults so a crash loop cannot brick the launcher.
        LOG_WARN("app: safe mode after %d unfinished starts", bootAttempts_);
        platform_.quarantineConfigAsCrash();
        const Lang lang = platform_.defaultLanguage() == "en" ? Lang::En : Lang::Ru;
        config_ = defaultConfig(lang);
        safeModeActive_ = true;
        skipRotateOnce_ = true;
        pendingToastText_ = tr("Безопасный режим: настройки сброшены после сбоев. Копия — в config.json.crash",
                               "Safe mode: settings were reset after repeated crashes. Copy saved as config.json.crash");
        pendingToastKind_ = 2;
    } else {
        platform_.saveBootAttempt(bootAttempts_ + 1);
        loadInitialConfig();
    }

    LOG_INFO("app: loading fonts");
    customFonts_ = platform_.listCustomFonts();
    {
        const std::string wanted = (config_.font.empty() || config_.font == "builtin") ? std::string() : config_.font;
        if (!loadTextFont(wanted)) {
            config_.font = "builtin";
            loadTextFont("builtin");
        }
    }
    LOG_INFO("app: fonts loaded (ready=%d font=%s custom=%zu)", text_.ready() ? 1 : 0, config_.font.c_str(),
             customFonts_.size());

    platform_.setLanguage(config_.language);
    applyPalette();
    ensureAlbumWallpapersLoaded();
    loadProfiles();
    LOG_INFO("app: config ready desktops=%zu active=%d firstRun=%d language=%s theme=%s", config_.desktops.size(),
             config_.activeDesktop, config_.firstRun ? 1 : 0, config_.language.c_str(), config_.theme.c_str());

    LOG_INFO("app: building widget catalog and placeholders");
    buildCatalog();
    buildPlaceholders();
    // First run is game-first: no automatic dashboard widgets. Installed games
    // and homebrew are placed on the home desktop after the initial scan; users
    // can add widgets later from Tools -> Add Widgets.
    rebuildVisible();
    libSelectedId_ = visible_.empty() ? std::string() : visible_.front();
    rebuildVisible();
    ensureGridVisible();
    libScrollRow_ = static_cast<float>(libScrollTargetRow_);
    LOG_INFO("app: catalog ready items=%zu visible=%zu", items_.size(), visible_.size());

    LOG_INFO("app: refreshing system info and clock");
    refreshSystem(true);
    refreshDate();
    dateTimer_ = 1.0f;
    sysTimer_ = 4.0f;

    int di = std::clamp(config_.activeDesktop, 0, static_cast<int>(config_.desktops.size()) - 1);
    wpFrom_ = wpTo_ = config_.desktops[static_cast<size_t>(di)].wallpaper;
    wpFade_ = 1.0f;

    screen_ = Screen::Desktop;
    settingsReturn_ = Screen::Desktop;
    overlay_ = Overlay::None;
    if (config_.firstRun && !safeModeActive_) {
        // Short first-run setup: language, theme/mood and UI scale, then a
        // game-first home screen (installed games/homebrew appear after scan).
        overlay_ = Overlay::Onboarding;
        onboardingFocus_ = 0;
    }
    deskFocusIndex_ = config_.desktops[static_cast<size_t>(di)].cards.empty() ? -1 : 0;
    focusAnim_ = 1.0f;
    focusAnimActive_ = false;

    if (!pendingToastText_.empty()) {
        showToast(pendingToastText_, pendingToastKind_);
        pendingToastText_.clear();
    }
    LOG_INFO("app: saving initial config");
    saveConfig();
    LOG_INFO("app: starting initial library scan");
    startScan(false);
    if (config_.lockScreen) lockNow("boot");
    dirty_ = true;
    LOG_INFO("app: init done items=%zu visible=%zu", items_.size(), visible_.size());
    return true;
}

void App::shutdown() {
    if (!bootHealthyMarked_) {
        platform_.markBootHealthy();
        bootHealthyMarked_ = true;
    }
    platform_.updateCancel();
    platform_.sgdbCancel();
    flushConfigSave();
    platform_.shutdown();
}

bool App::loadInitialConfig() {
    std::string text, err;
    bool loaded = false;
    bool backupUsed = false;
    bool mainParsed = false;

    if (platform_.loadConfigFile(text, false)) {
        LOG_INFO("app: main config file read (%zu bytes)", text.size());
        if (parseConfig(text, config_, err)) {
            loaded = true;
            mainParsed = true;
        } else {
            LOG_WARN("app: main config is corrupt: %s", err.c_str());
            platform_.quarantineCorruptConfig();
        }
    } else {
        LOG_INFO("app: main config file not present/unreadable");
    }
    if (!loaded) {
        std::string backup;
        if (platform_.loadConfigFile(backup, true) && parseConfig(backup, config_, err)) {
            loaded = true;
            backupUsed = true;
            LOG_WARN("app: main config unusable, restored from backup (%zu bytes)", backup.size());
        } else {
            LOG_INFO("app: no usable backup config");
        }
    }
    if (!loaded) {
        Lang lang = platform_.defaultLanguage() == "en" ? Lang::En : Lang::Ru;
        config_ = defaultConfig(lang);
        pendingToastText_ = tr("Добро пожаловать в DeskNX! Базовые виджеты уже на столе.",
                               "Welcome to DeskNX! Base widgets are already on your desktop.");
        pendingToastKind_ = 0;
        LOG_INFO("app: using default config (lang=%s)", config_.language.c_str());
    } else if (backupUsed) {
        pendingToastText_ = tr("Настройки восстановлены из резервной копии",
                               "Settings restored from backup");
        pendingToastKind_ = 0;
    }
    if (!mainParsed) {
        // Fresh, quarantined or backup-restored config: the next save must not rotate bad data into .bak.
        skipRotateOnce_ = true;
    }
    sanitizeConfig(config_);
    LOG_INFO("app: config sanitized: %zu desktops, %d active", config_.desktops.size(), config_.activeDesktop);
    return loaded;
}

void App::trimPageHistory() {
    if ((sceneHistory_.allocated() || bgHistory_.allocated()) && !platform_.canCachePages(0)) {
        sceneHistory_.clear();
        bgHistory_.clear();
    }
}

void App::invalidatePageHistory() {
    sceneHistory_.clear();
    bgHistory_.clear();
    desktopSceneValid_ = false;
    bgCacheValid_ = false;
    sceneDesktop_ = -1;
}

void App::applyPalette() {
    pal_ = makePalette(config_.theme, config_.accent);
    gActivePalette = &pal_;
    text_.setScale(config_.uiScale == 1 ? 1.15f : 1.0f);
    const bool flat = pal_.chrome == ThemeChrome::Win98;
    gUiStyle.cornerScale = pal_.cornerScale;
    gUiStyle.flatFills = flat;
    gUiStyle.noShadows = flat;
    gUiStyle.flatGlow = flat;
    gUiStyle.chrome = static_cast<int>(pal_.chrome);
    gWallpaperEffects = config_.wallpaperEffects;
    topbarCacheValid_ = false;
    invalidatePageHistory();
    widgetSprites_.clear();
}

bool App::saveConfig() {
    // SD writes (tmp + fsync + rename + backup) can stall for 100-300 ms on the
    // console, so never write synchronously during navigation/animation. The
    // pending save is flushed on the next idle frame, or immediately on exit/launch.
    configSavePending_ = true;
    configSaveTimer_ = 0.12f;
    return true;
}

bool App::flushConfigSave() {
    if (!configSavePending_) return true;
    configSavePending_ = false;
    cleanupItemState(config_);
    std::string data = serializeConfig(config_);
    bool ok = platform_.saveConfigFile(data, !skipRotateOnce_);
    skipRotateOnce_ = false;
    if (!ok) {
        LOG_ERROR("app: flushConfigSave failed (%zu bytes)", data.size());
        if (saveErrorCooldown_ <= 0.0f) {
            showToast(tr("Не удалось сохранить настройки", "Could not save settings"), 2);
            saveErrorCooldown_ = 5.0f;
        }
        return false;
    }
    LOG_DEBUG("app: config saved (%zu bytes)", data.size());
    return true;
}

void App::showToast(const std::string &text, int kind) {
    toast_.text = sanitizeUtf8(text, 140, true);
    toast_.kind = kind;
    toast_.age = 0.0f;
    toast_.ttl = kind == 2 ? 4.0f : 2.6f;
    toast_.active = true;
    dirty_ = true;
}

void App::showError(const std::string &title, const std::string &message, Overlay returnTo) {
    LOG_ERROR("app: error dialog: %s — %s", title.c_str(), message.c_str());
    errorTitle_ = sanitizeUtf8(title, 64, true);
    errorMessage_ = sanitizeUtf8(message, 360, true);
    errorReturn_ = returnTo;
    overlay_ = Overlay::Error;
    launching_ = false;
    launchPending_ = false;
    toast_.active = false;
    dirty_ = true;
}

void App::refreshDate() { now_ = DateTime{}; platform_.getDateTime(now_); }

void App::refreshSystem(bool full) {
    // An explicit full poll supersedes a deferred wake refresh (avoid a second
    // full IPC sweep shortly after the first one).
    if (full) wakeRefreshPending_ = false;
    const SystemInfo prev = sysInfo_;
    sysInfo_ = platform_.querySystemInfo(full);
    trimPageHistory();
    // Memory/SD figures change by tiny byte amounts; compare what is actually
    // displayed (formatSize) so widgets and the desktop cache are not rebuilt
    // for invisible fluctuations every few seconds.
    auto sameSystemInfo = [&](const SystemInfo &a, const SystemInfo &b) {
        auto sameJoy = [](const JoyConPower &x, const JoyConPower &y) {
            return x.connected == y.connected && x.batteryLevel == y.batteryLevel && x.charging == y.charging;
        };
        if (a.batteryKnown != b.batteryKnown || a.batteryPercent != b.batteryPercent || a.charging != b.charging)
            return false;
        if (!sameJoy(a.joyconLeft, b.joyconLeft) || !sameJoy(a.joyconRight, b.joyconRight)) return false;
        if (a.netKnown != b.netKnown || a.netConnected != b.netConnected || a.wirelessEnabled != b.wirelessEnabled ||
            a.wifiStrength != b.wifiStrength || a.netType != b.netType || a.ip != b.ip)
            return false;
        if (a.memoryKnown != b.memoryKnown || formatSize(a.memUsed) != formatSize(b.memUsed) ||
            formatSize(a.memTotal) != formatSize(b.memTotal))
            return false;
        if (a.storageKnown != b.storageKnown || formatSize(a.sdFree) != formatSize(b.sdFree) ||
            formatSize(a.sdTotal) != formatSize(b.sdTotal))
            return false;
        if (a.btKnown != b.btKnown || a.btEnabled != b.btEnabled || a.btControllersKnown != b.btControllersKnown ||
            a.btControllerCount != b.btControllerCount)
            return false;
        if (a.controllersKnown != b.controllersKnown || a.controllerCount != b.controllerCount ||
            a.controllerNames != b.controllerNames || a.controllerPower.size() != b.controllerPower.size())
            return false;
        for (size_t i = 0; i < a.controllerPower.size(); ++i) {
            const ControllerPower &x = a.controllerPower[i], &y = b.controllerPower[i];
            if (x.name != y.name || x.batteryLevel != y.batteryLevel || x.charging != y.charging) return false;
        }
        if (a.firmwareKnown != b.firmwareKnown || a.firmware != b.firmware) return false;
        if (a.nicknameKnown != b.nicknameKnown || a.nickname != b.nickname) return false;
        if (a.serialStatus != b.serialStatus || a.serialDisplay != b.serialDisplay) return false;
        if (a.atmosphere != b.atmosphere || a.fullApplication != b.fullApplication) return false;
        if (a.dns.known != b.dns.known || a.dns.automatic != b.dns.automatic ||
            a.dns.profileName != b.dns.profileName || a.dns.primary != b.dns.primary ||
            a.dns.secondary != b.dns.secondary)
            return false;
        return true;
    };
    if (!sameSystemInfo(prev, sysInfo_)) dirty_ = true;
}

// ---------------------------------------------------------------------------
// Strings
// ---------------------------------------------------------------------------

std::string App::widgetName(WidgetKind k) const {
    switch (k) {
    case WidgetKind::Clock: return tr("Часы", "Clock");
    case WidgetKind::Battery: return tr("Батарея", "Battery");
    case WidgetKind::Memory: return tr("Память", "Memory");
    case WidgetKind::Storage: return tr("Хранилище", "Storage");
    case WidgetKind::Network: return tr("Сеть", "Network");
    case WidgetKind::Controllers: return tr("Контроллеры", "Controllers");
    default: return tr("Виджет", "Widget");
    }
}

std::string App::widgetDescription(WidgetKind k) const {
    switch (k) {
    case WidgetKind::Clock:
        return tr("Время и дата; с размера 2×1 календарь месяца справа.",
                  "Time and date; a month calendar appears on the right from 2×1.");
    case WidgetKind::Battery:
        return tr("Заряд консоли, зарядка и заряд Joy-Con L/R.",
                  "Console battery, charging state and Joy-Con L/R charge.");
    case WidgetKind::Memory:
        return tr("Сколько памяти использует процесс DeskNX.", "Memory used by the DeskNX process.");
    case WidgetKind::Storage:
        return tr("Свободное место на SD-карте консоли.", "Free space on the console SD card.");
    case WidgetKind::Network:
        return tr("Сеть, IP-адрес, Wi-Fi и статус Bluetooth.", "Network, IP address, Wi-Fi and Bluetooth status.");
    case WidgetKind::Controllers:
        return tr("Подключённые контроллеры и режим ввода.", "Connected controllers and input mode.");
    default:
        return "";
    }
}

std::string App::typeName(ObjType t) const {
    switch (t) {
    case ObjType::Game: return tr("Игра", "Game");
    case ObjType::Homebrew: return "Homebrew";
    case ObjType::Widget: return tr("Виджет", "Widget");
    }
    return "";
}

std::string App::displayTitle(const LibraryItem &it) const {
    auto sit = config_.items.find(it.id);
    if (sit != config_.items.end() && !sit->second.customTitle.empty()) return sit->second.customTitle;
    if (it.type == ObjType::Widget) return widgetName(it.widget);
    return it.title;
}

std::string App::cardTitle(const Card &c) const {
    auto it = items_.find(c.itemId);
    if (it != items_.end()) {
        std::string t = displayTitle(it->second);
        if (!t.empty()) return t;
    }
    if (c.snapshotType == ObjType::Widget) {
        WidgetKind k;
        if (startsWith(c.itemId, "widget:") && widgetFromKey(c.itemId.substr(7), k)) return widgetName(k);
    }
    std::string snap = sanitizeUtf8(c.snapshotTitle, 80, true);
    if (!snap.empty()) return snap;
    return typeName(typeFromItemId(c.itemId));
}

std::string App::themeName(const std::string &id) const {
    for (const auto &t : themeDefs())
        if (id == t.id) return t.name;
    return "Aurora";
}

std::string App::wallpaperName(const std::string &id) const {
    if (isAlbumWallpaperId(id)) {
        std::string p = id.substr(6);
        const size_t slash = p.find_last_of('/');
        std::string name = slash == std::string::npos ? p : p.substr(slash + 1);
        const size_t dot = name.find_last_of('.');
        if (dot != std::string::npos) name = name.substr(0, dot);
        if (name.empty()) return tr("Скриншот", "Screenshot");
        return name;
    }
    for (const auto &w : wallpaperDefs())
        if (id == w.id) return ru() ? w.nameRu : w.nameEn;
    return wallpaperName("aurora");
}

std::string App::accentName(const std::string &id) const {
    for (const auto &a : accentDefsForTheme(config_.theme))
        if (id == a.id) return ru() ? a.nameRu : a.nameEn;
    return ru() ? "Авто" : "Auto";
}

std::string App::fontName(const std::string &id) const {
    if (id.empty() || id == "builtin") return "Inter";
    for (const auto &f : customFonts_)
        if (f.id == id) return f.name;
    return "Inter";
}

bool App::loadTextFont(const std::string &fontId) {
    std::string customPath;
    if (!fontId.empty() && fontId != "builtin") {
        for (const auto &f : customFonts_) {
            if (f.id == fontId) {
                customPath = f.path;
                break;
            }
        }
        if (customPath.empty()) return false;
    }
    auto loader = [this](const std::string &p, std::vector<uint8_t> &out) {
        if (p.rfind("custom:", 0) == 0) return platform_.loadFontFile(p.substr(7), out);
        return platform_.loadResource(p, out);
    };
    const std::string tag = customPath.empty() ? std::string() : ("custom:" + customPath);
    return text_.init(loader, tag) && text_.ready();
}

std::string App::coverStyleName(const std::string &style) const {
    if (style == "accent") return tr("Акцент", "Accent");
    if (style == "dark") return tr("Тёмная", "Dark");
    if (style == "light") return tr("Светлая", "Light");
    return tr("Авто", "Auto");
}

std::string App::sortName(const std::string &sort) const {
    if (sort == "recent") return tr("Недавние", "Recent");
    if (sort == "size") return tr("По размеру", "By size");
    return tr("По имени", "By name");
}

std::string App::filterName(const std::string &filter) const {
    if (filter == "game") return tr("Игры", "Games");
    if (filter == "homebrew") return "Homebrew";
    if (filter == "widget") return tr("Виджеты", "Widgets");
    if (filter == "favorites") return tr("Избранное", "Favorites");
    if (filter == "recent") return tr("Недавние", "Recent");
    return tr("Все", "All");
}

std::string App::formatTime(const DateTime &dt, bool withSeconds) const {
    if (!dt.valid) return "--:--";
    char buf[32];
    if (config_.clock24) {
        if (withSeconds) std::snprintf(buf, sizeof(buf), "%02d:%02d:%02d", dt.hour % 24, dt.minute % 60, dt.second % 60);
        else std::snprintf(buf, sizeof(buf), "%02d:%02d", dt.hour % 24, dt.minute % 60);
    } else {
        int h = dt.hour % 24;
        const char *ampm = h >= 12 ? "PM" : "AM";
        int h12 = h % 12;
        if (h12 == 0) h12 = 12;
        if (withSeconds) std::snprintf(buf, sizeof(buf), "%d:%02d:%02d %s", h12, dt.minute % 60, dt.second % 60, ampm);
        else std::snprintf(buf, sizeof(buf), "%d:%02d %s", h12, dt.minute % 60, ampm);
    }
    return buf;
}

std::string App::formatDateShort(const DateTime &dt) const {
    if (!dt.valid) return "--";
    static const char *ruMon[] = {"янв", "фев", "мар", "апр", "мая", "июн", "июл", "авг", "сен", "окт", "ноя", "дек"};
    static const char *enMon[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    int m = std::clamp(dt.month, 1, 12);
    return std::to_string(dt.day) + " " + (ru() ? ruMon[m - 1] : enMon[m - 1]);
}

std::string App::formatDateLong(const DateTime &dt) const {
    if (!dt.valid) return tr("Дата недоступна", "Date unavailable");
    static const char *ruWd[] = {"Воскресенье", "Понедельник", "Вторник", "Среда", "Четверг", "Пятница", "Суббота"};
    static const char *enWd[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
    static const char *ruMon[] = {"января", "февраля", "марта", "апреля", "мая", "июня",
                                  "июля", "августа", "сентября", "октября", "ноября", "декабря"};
    static const char *enMon[] = {"January", "February", "March", "April", "May", "June",
                                  "July", "August", "September", "October", "November", "December"};
    int w = std::clamp(dt.wday, 0, 6);
    int m = std::clamp(dt.month, 1, 12);
    if (ru()) return std::string(ruWd[w]) + ", " + std::to_string(dt.day) + " " + ruMon[m - 1];
    return std::string(enWd[w]) + ", " + enMon[m - 1] + " " + std::to_string(dt.day);
}

std::string App::formatSize(uint64_t bytes) const {
    std::string s = formatBytes(bytes);
    if (ru()) {
        for (char &ch : s)
            if (ch == '.') ch = ',';
    }
    return s;
}

std::string App::statusText(bool known, const std::string &value) const {
    return known ? value : tr("Недоступно", "Unavailable");
}

// ---------------------------------------------------------------------------
// Catalog / placeholders / scan
// ---------------------------------------------------------------------------

LibraryItem *App::item(const std::string &id) {
    auto it = items_.find(id);
    return it == items_.end() ? nullptr : &it->second;
}

LibraryItem *App::ensurePlaceholder(const std::string &id, ObjType type, const std::string &title) {
    auto it = items_.find(id);
    if (it != items_.end()) return &it->second;
    LibraryItem li;
    li.id = id;
    li.type = type;
    li.title = sanitizeUtf8(title, 80, true);
    if (li.title.empty()) li.title = id;
    li.available = false;
    li.pending = true;
    li.unavailableReason = tr("Проверка…", "Checking…");
    if (type == ObjType::Widget && startsWith(id, "widget:")) {
        WidgetKind k;
        if (widgetFromKey(id.substr(7), k)) li.widget = k;
    }
    auto res = items_.emplace(id, std::move(li));
    return &res.first->second;
}

void App::buildCatalog() {
    for (int i = 0; i < static_cast<int>(WidgetKind::Count); ++i) {
        WidgetKind k = static_cast<WidgetKind>(i);
        LibraryItem li;
        li.id = widgetItemId(k);
        li.type = ObjType::Widget;
        li.widget = k;
        li.available = true;
        li.pending = false;
        li.iconState = 3;
        items_[li.id] = std::move(li);
    }
}

void App::buildPlaceholders() {
    for (const Desktop &d : config_.desktops) {
        for (const Card &c : d.cards) ensurePlaceholder(c.itemId, c.snapshotType, c.snapshotTitle);
    }
}

void App::ensureFirstRunWidgets() {
    if (config_.desktops.empty()) return;
    Desktop &d = config_.desktops[static_cast<size_t>(
        std::clamp(config_.activeDesktop, 0, static_cast<int>(config_.desktops.size()) - 1))];
    auto place = [&](WidgetKind k, int w, int h, int pc, int pr) {
        std::string id = widgetItemId(k);
        if (findCardIndex(d, id) >= 0) return;
        if (!placeCard(d, id, ObjType::Widget, widgetName(k), w, h, pc, pr)) {
            placeCard(d, id, ObjType::Widget, widgetName(k), w, h);
        }
    };
    place(WidgetKind::Clock, 2, 2, 4, 0);
    place(WidgetKind::Battery, 2, 1, 4, 2);
}

void App::autoPopulateFirstRun() {
    if (config_.desktops.empty()) return;
    Desktop &d = config_.desktops[static_cast<size_t>(
        std::clamp(config_.activeDesktop, 0, static_cast<int>(config_.desktops.size()) - 1))];
    struct Slot { int c, r, w, h; };
    // Up to six game/homebrew tiles: three large 2x2 tiles on top, three wide
    // 2x1 tiles below. Widgets stay opt-in so the home screen launches games.
    static const Slot slots[6] = {{0, 0, 2, 2}, {2, 0, 2, 2}, {4, 0, 2, 2},
                                  {0, 2, 2, 1}, {2, 2, 2, 1}, {4, 2, 2, 1}};

    std::vector<LibraryItem *> picks;
    for (ObjType want : {ObjType::Game, ObjType::Homebrew}) {
        std::vector<LibraryItem *> group;
        for (auto &kv : items_) {
            LibraryItem &li = kv.second;
            if (li.type == want && li.available && !li.pending) group.push_back(&li);
        }
        std::sort(group.begin(), group.end(), [&](const LibraryItem *a, const LibraryItem *b) {
            std::string na = lowerAsciiRu(displayTitle(*a)), nb = lowerAsciiRu(displayTitle(*b));
            if (na != nb) return na < nb;
            return a->id < b->id;
        });
        for (LibraryItem *li : group) picks.push_back(li);
    }

    size_t pi = 0;
    for (const Slot &s : slots) {
        while (pi < picks.size() && findCardIndex(d, picks[pi]->id) >= 0) ++pi;
        if (pi >= picks.size()) break;
        if (!cardFits(d, s.c, s.r, s.w, s.h)) continue;
        placeCard(d, picks[pi]->id, picks[pi]->type, displayTitle(*picks[pi]), s.w, s.h, s.c, s.r);
        ++pi;
    }
    config_.firstRun = false;
    saveConfig();
    rebuildVisible();
    if (deskFocusIndex_ < 0 && !d.cards.empty()) deskFocusIndex_ = 0;
    dirty_ = true;
}

void App::startScan(bool manual) {
    if (manual) invalidatePageHistory();
    if (scan_.active) {
        LOG_INFO("scan: already active (manual=%d)", manual ? 1 : 0);
        if (manual) showToast(tr("Сканирование уже выполняется", "Scan is already running"), 0);
        return;
    }
    LOG_INFO("scan: start manual=%d", manual ? 1 : 0);
    scan_ = ScanState{};
    scan_.active = true;
    scan_.manual = manual;
    scan_.stage = 1;
    scan_.timer = 0.0f;
    dirty_ = true;
    if (manual) showToast(tr("Обновление библиотеки…", "Refreshing library…"), 0);
}

void App::updateScan(float dt) {
    if (!scan_.active) return;

    if (scan_.stage == 1) {
        scan_.timer += dt;
        if (scan_.timer < 0.06f) return;
        scan_.stage = 2;
        scan_.timer = 0.0f;
        LOG_INFO("scan: gathering sources");
        std::string gerr, herr;
        scan_.gamesOk = platform_.scanGamesBegin(scan_.manual, gerr);
        scan_.gameErr = gerr.empty() ? std::string(tr("Сервис приложений недоступен", "Application service unavailable"))
                                     : sanitizeUtf8(gerr, 160, true);
        scan_.gamesBegun = true;
        scan_.gamesDone = !scan_.gamesOk;
        scan_.hbOk = platform_.scanHomebrewBegin(scan_.manual, herr);
        scan_.hbErr = herr.empty() ? std::string(tr("Не удалось прочитать SD-карту", "Could not read the SD card"))
                                   : sanitizeUtf8(herr, 160, true);
        scan_.hbBegun = true;
        scan_.hbDone = !scan_.hbOk;
        LOG_INFO("scan: begins gamesOk=%d hbOk=%d force=%d", scan_.gamesOk ? 1 : 0, scan_.hbOk ? 1 : 0,
                 scan_.manual ? 1 : 0);
        if (scan_.gamesDone && scan_.hbDone) finishScan();
        return;
    }
    if (scan_.stage != 2) return;

    auto mergeGame = [&](const DiscoveredGame &g) -> bool {
        if (!isValidItemId(g.id) || !startsWith(g.id, "game:")) return false;
        if (!scan_.seen.insert(g.id).second) return false;
        LibraryItem *li = item(g.id);
        bool created = false;
        if (!li) {
            if (libraryCount(ObjType::Game) >= static_cast<int>(desknx::limits::MaxGames)) {
                ++scan_.skipped;
                return false;
            }
            LibraryItem n;
            n.id = g.id;
            n.type = ObjType::Game;
            li = &items_.emplace(g.id, std::move(n)).first->second;
            created = true;
        }
        li->type = ObjType::Game;
        std::string title = sanitizeUtf8(g.title, 80, true);
        if (title.empty()) title = std::string(tr("Игра", "Game")) + " " + g.id.substr(5, 4);
        li->title = title;
        li->author = sanitizeUtf8(g.author, 48, true);
        li->version = sanitizeUtf8(g.version, 24, true);
        li->sizeBytes = g.size;
        li->sizeKnown = g.sizeKnown;
        li->available = true;
        li->pending = false;
        li->unavailableReason.clear();
        if (created) li->iconState = 0;
        return true;
    };
    auto mergeHomebrew = [&](const DiscoveredHomebrew &h) -> bool {
        if (!isValidHomebrewPath(h.path)) return false;
        std::string id = "hb:" + h.path;
        if (!scan_.seen.insert(id).second) return false;
        LibraryItem *li = item(id);
        bool created = false;
        if (!li) {
            if (libraryCount(ObjType::Homebrew) >= static_cast<int>(desknx::limits::MaxHomebrew)) {
                ++scan_.skipped;
                return false;
            }
            LibraryItem n;
            n.id = id;
            n.type = ObjType::Homebrew;
            li = &items_.emplace(id, std::move(n)).first->second;
            created = true;
        }
        li->type = ObjType::Homebrew;
        li->path = h.path;
        std::string title = sanitizeUtf8(h.title, 80, true);
        if (title.empty()) title = "Homebrew";
        li->title = title;
        li->author = sanitizeUtf8(h.author, 48, true);
        li->version = sanitizeUtf8(h.version, 24, true);
        li->sizeBytes = h.size;
        li->sizeKnown = h.sizeKnown;
        li->available = true;
        li->pending = false;
        li->unavailableReason.clear();
        if (created) li->iconState = h.hasIcon ? 0 : 3;
        return true;
    };

    bool changed = false;
    const auto scanBudgetStart = std::chrono::steady_clock::now();
    auto scanBudgetLeft = [&]() {
        const auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(
                                 std::chrono::steady_clock::now() - scanBudgetStart)
                                 .count();
        return elapsed < 3000;
    };
    int guard = 0;
    while (!scan_.gamesDone && scanBudgetLeft() && guard++ < 256) {
        DiscoveredGame g;
        std::string gerr;
        ScanStepStatus st = platform_.scanGamesNext(g, gerr);
        if (st == ScanStepStatus::Item) {
            if (mergeGame(g)) {
                ++scan_.gamesFound;
                changed = true;
            }
            ++scan_.done;
        } else if (st == ScanStepStatus::Done) {
            scan_.gamesDone = true;
            changed = true;
            LOG_INFO("scan: games done ok=%d found=%d", scan_.gamesOk ? 1 : 0, scan_.gamesFound);
        } else if (st == ScanStepStatus::Error) {
            scan_.gamesDone = true;
            scan_.gamesOk = false;
            if (!gerr.empty()) scan_.gameErr = sanitizeUtf8(gerr, 160, true);
            changed = true;
            LOG_WARN("scan: games error: %s", scan_.gameErr.c_str());
        } else {
            // Working step already consumed its time slice.
            break;
        }
    }
    guard = 0;
    while (!scan_.hbDone && scanBudgetLeft() && guard++ < 256) {
        DiscoveredHomebrew h;
        std::string herr;
        ScanStepStatus st = platform_.scanHomebrewNext(h, herr);
        if (st == ScanStepStatus::Item) {
            if (mergeHomebrew(h)) {
                ++scan_.hbFound;
                changed = true;
            }
            ++scan_.done;
        } else if (st == ScanStepStatus::Done) {
            scan_.hbDone = true;
            changed = true;
            LOG_INFO("scan: homebrew done ok=%d found=%d", scan_.hbOk ? 1 : 0, scan_.hbFound);
            break;
        } else if (st == ScanStepStatus::Error) {
            scan_.hbDone = true;
            scan_.hbOk = false;
            if (!herr.empty()) scan_.hbErr = sanitizeUtf8(herr, 160, true);
            changed = true;
            LOG_WARN("scan: homebrew error: %s", scan_.hbErr.c_str());
            break;
        } else {
            // One directory chunk per step; budget decides whether another fits.
            continue;
        }
    }

    scan_.timer += dt;
    if (changed) {
        rebuildVisible();
        if (scan_.done <= 2 || (scan_.done % 8) == 0 || (scan_.gamesDone && scan_.hbDone)) {
            dirty_ = true;
            scan_.timer = 0.0f;
        }
    }
    if (scan_.timer >= 1.0f) {
        scan_.timer = 0.0f;
        dirty_ = true; // keep the scanning indicator alive during long steps
    }
    if (scan_.gamesDone && scan_.hbDone) finishScan();
}

void App::finishScan() {
    const bool manual = scan_.manual;
    const bool gok = scan_.gamesOk;
    const bool hok = scan_.hbOk;
    const int discovered = static_cast<int>(scan_.seen.size());

    for (auto &kv : items_) {
        LibraryItem &li = kv.second;
        if (li.type == ObjType::Widget) continue;
        if (scan_.seen.find(li.id) != scan_.seen.end()) continue;
        if (li.type == ObjType::Game && gok) {
            li.available = false;
            li.pending = false;
            li.unavailableReason = tr("Приложение не найдено на консоли", "Application not found on this console");
        } else if (li.type == ObjType::Homebrew && hok) {
            li.available = false;
            li.pending = false;
            li.unavailableReason = tr("Файл Homebrew не найден на SD-карте", "Homebrew file not found on the SD card");
        } else if (li.pending) {
            li.pending = false;
            li.available = false;
            li.unavailableReason = li.type == ObjType::Game ? scan_.gameErr : scan_.hbErr;
        }
    }

    // Drop stale missing entries that are neither pinned on a desktop nor favorited.
    for (auto it = items_.begin(); it != items_.end();) {
        LibraryItem &li = it->second;
        bool missing = li.type != ObjType::Widget && !li.available && !li.pending;
        if (missing) {
            auto st = config_.items.find(li.id);
            bool pinned = (st != config_.items.end() && st->second.favorite) || itemOnAnyDesktop(config_, li.id);
            if (!pinned) {
                it = items_.erase(it);
                continue;
            }
        }
        ++it;
    }

    rebuildVisible();
    ensureSelectionVisible();

    if (config_.firstRun && gok) autoPopulateFirstRun();

    if (manual) {
        if (!gok && !hok) {
            showToast(tr("Не удалось обновить библиотеку", "Could not refresh library"), 2);
        } else if (!gok) {
            showToast(tr("Homebrew обновлён · список игр недоступен", "Homebrew refreshed · games unavailable"), 2);
        } else if (!hok) {
            showToast(tr("Игры обновлены · SD-карта недоступна", "Games refreshed · SD card unavailable"), 2);
        } else {
            std::string msg = ru() ? "Библиотека обновлена · найдено " : "Library refreshed · found ";
            msg += std::to_string(discovered);
            showToast(msg, 1);
        }
    } else if (!gok && !hok) {
        showToast(tr("Библиотека: источники недоступны", "Library: sources unavailable"), 2);
    } else if (!gok) {
        showToast(tr("Библиотека: список игр недоступен", "Library: games list unavailable"), 2);
    } else if (!hok) {
        showToast(tr("Библиотека: SD-карта недоступна", "Library: SD card unavailable"), 2);
    }
    if (scan_.skipped > 0) {
        LOG_WARN("scan: library cap reached skipped=%d games=%zu homebrew=%zu", scan_.skipped,
                 static_cast<size_t>(libraryCount(ObjType::Game)), static_cast<size_t>(libraryCount(ObjType::Homebrew)));
        showToast((ru() ? "Лимит библиотеки: " : "Library limit: ") + std::to_string(desknx::limits::MaxGames) +
                      tr(" игр / ", " games / ") + std::to_string(desknx::limits::MaxHomebrew) +
                      tr(" Homebrew — пропущено ", " homebrew — skipped ") + std::to_string(scan_.skipped),
                  2);
    }

    LOG_INFO("scan: finish manual=%d gamesOk=%d hbOk=%d discovered=%d skipped=%d items=%zu", manual ? 1 : 0,
             gok ? 1 : 0, hok ? 1 : 0, discovered, scan_.skipped, items_.size());
    scan_.active = false;
    scan_.stage = 0;
    scan_.seen.clear();
    dirty_ = true;
}

void App::updateIcons(float dt) {
    (void)dt;
    if (scan_.active) return; // keep the scan cooperative; decode afterwards
    if (iconCooldown_ > 0) {
        --iconCooldown_;
        return;
    }
    std::vector<std::string> needed;
    auto add = [&](const std::string &id) {
        if (id.empty()) return;
        if (std::find(needed.begin(), needed.end(), id) == needed.end()) needed.push_back(id);
    };
    if (!config_.desktops.empty()) {
        const int di = std::clamp(config_.activeDesktop, 0, static_cast<int>(config_.desktops.size()) - 1);
        const Desktop &d = config_.desktops[static_cast<size_t>(di)];
        for (const Card &card : d.cards) add(card.itemId);
    }
    if (screen_ == Screen::Library) {
        // Only rows near the viewport need eager icon decoding.
        const int firstRow = std::max(0, static_cast<int>(std::floor(libScrollRow_)));
        const int lastRow = firstRow + 4;
        for (int row = firstRow; row <= lastRow; ++row) {
            for (int col = 0; col < ui_layout::kLibCols; ++col) {
                const size_t idx = static_cast<size_t>(row * ui_layout::kLibCols + col);
                if (idx < visible_.size()) add(visible_[idx]);
            }
        }
        add(libSelectedId_);
    }
    const size_t nowCount = needed.size();
    // Prefetch icons for other desktops quietly so switching desktops doesn't decode on demand.
    for (size_t di = 0; di < config_.desktops.size(); ++di) {
        for (const Card &card : config_.desktops[di].cards) add(card.itemId);
    }
    for (size_t ni = 0; ni < needed.size(); ++ni) {
        const std::string &id = needed[ni];
        LibraryItem *li = item(id);
        if (!li || li->type == ObjType::Widget || !li->available || li->iconState != 0) continue;
        trimPageHistory();
        Image icon;
        bool ok = false;
        if (li->type == ObjType::Game) {
            ok = platform_.loadGameIcon(li->id, icon);
        } else if (li->type == ObjType::Homebrew) {
            ok = platform_.loadHomebrewIcon(li->path, icon);
        }
        if (ok && icon.valid()) {
            li->icon = std::move(icon);
            li->iconState = 2;
        } else {
            li->iconState = 3;
        }
        iconCooldown_ = 0;
        if (ni < nowCount) dirty_ = true;
        return;
    }
}

// ---------------------------------------------------------------------------
// Library helpers
// ---------------------------------------------------------------------------

bool App::itemMatchesQuery(const LibraryItem &it, const std::string &query) const {
    std::string q = trimCopy(lowerAsciiRu(query));
    if (q.empty()) return true;
    std::string hay = displayTitle(it) + " " + it.title + " " + it.author + " " + it.path + " " + it.version;
    if (it.type == ObjType::Game) {
        hay += " игра game игры games приложение app";
    } else if (it.type == ObjType::Homebrew) {
        hay += " homebrew программа program nro";
    } else if (it.type == ObjType::Widget) {
        hay += " виджет widget виджеты widgets";
        switch (it.widget) {
        case WidgetKind::Clock: hay += ru() ? " clock часы" : " часы"; break;
        case WidgetKind::Battery: hay += ru() ? " battery батарея" : " батарея"; break;
        case WidgetKind::Memory: hay += ru() ? " memory память" : " память"; break;
        case WidgetKind::Storage: hay += ru() ? " storage хранилище" : " хранилище"; break;
        case WidgetKind::Network: hay += ru() ? " network сеть" : " сеть"; break;
        case WidgetKind::Controllers: hay += ru() ? " controllers контроллеры" : " контроллеры"; break;
        default: break;
        }
    }
    hay = lowerAsciiRu(hay);
    size_t pos = 0;
    while (pos < q.size()) {
        while (pos < q.size() && q[pos] == ' ') ++pos;
        if (pos >= q.size()) break;
        size_t end = q.find(' ', pos);
        if (end == std::string::npos) end = q.size();
        std::string token = q.substr(pos, end - pos);
        if (!token.empty() && hay.find(token) == std::string::npos) return false;
        pos = end;
    }
    return true;
}

void App::rebuildVisible(bool resetSelectionIfMissing) {
    (void)resetSelectionIfMissing;
    auto alphaKey = [&](const LibraryItem &it) { return lowerAsciiRu(displayTitle(it) + "\n" + it.id); };
    auto lastPlayed = [&](const std::string &id) -> uint64_t {
        auto st = config_.items.find(id);
        return st == config_.items.end() ? 0 : st->second.lastPlayed;
    };
    auto isFavorite = [&](const std::string &id) -> bool {
        auto st = config_.items.find(id);
        return st != config_.items.end() && st->second.favorite;
    };
    auto passesFilter = [&](const LibraryItem &it) {
        if (config_.filter == "game") return it.type == ObjType::Game;
        if (config_.filter == "homebrew") return it.type == ObjType::Homebrew;
        if (config_.filter == "widget") return it.type == ObjType::Widget;
        if (config_.filter == "recent") return lastPlayed(it.id) > 0;
        if (config_.filter == "favorites") return isFavorite(it.id);
        return true;
    };

    std::vector<LibraryItem *> list;
    for (auto &kv : items_) {
        LibraryItem &it = kv.second;
        if (!passesFilter(it)) continue;
        if (!itemMatchesQuery(it, libSearch_)) continue;
        list.push_back(&it);
    }
    const std::string sort = config_.filter == "recent" ? std::string("recent") : config_.sort;
    std::sort(list.begin(), list.end(), [&](const LibraryItem *a, const LibraryItem *b) {
        if (sort == "recent") {
            uint64_t ra = lastPlayed(a->id), rb = lastPlayed(b->id);
            if ((ra > 0) != (rb > 0)) return ra > 0;
            if (ra != rb) return ra > rb;
        } else if (sort == "size") {
            if (a->sizeKnown != b->sizeKnown) return a->sizeKnown;
            if (a->sizeKnown && a->sizeBytes != b->sizeBytes) return a->sizeBytes > b->sizeBytes;
        }
        return alphaKey(*a) < alphaKey(*b);
    });

    visible_.clear();
    visible_.reserve(list.size());
    for (const LibraryItem *it : list) visible_.push_back(it->id);

    if (std::find(visible_.begin(), visible_.end(), libSelectedId_) == visible_.end()) {
        libSelectedId_ = visible_.empty() ? std::string() : visible_.front();
        libDetailAction_ = 0;
    }
    if (visible_.empty()) {
        if (libFocus_ == LibFocus::Details) libFocus_ = LibFocus::Grid;
        libDetailAction_ = 0;
        libScrollTargetRow_ = 0;
    } else {
        const LibraryItem *sel = selectedLibraryItem();
        if (sel) {
            int cnt = detailActionCount(*sel);
            if (libDetailAction_ >= cnt) libDetailAction_ = std::max(0, cnt - 1);
        }
        ensureGridVisible();
    }
}

void App::ensureGridVisible() {
    if (visible_.empty()) {
        libScrollTargetRow_ = 0;
        return;
    }
    int idx = selectedLibraryIndex();
    if (idx < 0) idx = 0;
    int row = idx / ui_layout::kLibCols;
    int top = libScrollTargetRow_;
    if (row < top) top = row;
    if (row > top + ui_layout::kLibVisibleRows - 1) top = row - (ui_layout::kLibVisibleRows - 1);
    int rows = (static_cast<int>(visible_.size()) + ui_layout::kLibCols - 1) / ui_layout::kLibCols;
    int maxTop = std::max(0, rows - ui_layout::kLibVisibleRows);
    libScrollTargetRow_ = std::clamp(top, 0, maxTop);
}

void App::ensureSelectionVisible() {
    if (visible_.empty()) return;
    if (std::find(visible_.begin(), visible_.end(), libSelectedId_) == visible_.end()) {
        libSelectedId_ = visible_.front();
        libDetailAction_ = 0;
    }
    ensureGridVisible();
}

const LibraryItem *App::selectedLibraryItem() const {
    auto it = items_.find(libSelectedId_);
    return it == items_.end() ? nullptr : &it->second;
}

int App::selectedLibraryIndex() const {
    for (int i = 0; i < static_cast<int>(visible_.size()); ++i)
        if (visible_[static_cast<size_t>(i)] == libSelectedId_) return i;
    return -1;
}

int App::libraryCount(ObjType t) const {
    int n = 0;
    for (const auto &kv : items_)
        if (kv.second.type == t) ++n;
    return n;
}

std::string App::desktopName(int index) const {
    if (index < 0 || index >= static_cast<int>(config_.desktops.size())) return "";
    return config_.desktops[static_cast<size_t>(index)].name;
}

// ---------------------------------------------------------------------------
// Input
// ---------------------------------------------------------------------------

void App::addNav(uint32_t held, float dt, uint32_t &pressed) {
    const uint32_t dirs[4] = {Btn::Up, Btn::Down, Btn::Left, Btn::Right};
    uint32_t newly = held & ~prevHeld_;
    pressed = 0;
    // Non-direction buttons are strictly edge-triggered.
    pressed |= newly & ~Btn::NavMask;
    for (int i = 0; i < 4; ++i) {
        uint32_t bit = dirs[i];
        if (newly & bit) {
            pressed |= bit;
            holdTime_[i] = 0.0f;
            nextRepeat_[i] = 0.38f;
        } else if ((held & bit) && (prevHeld_ & bit)) {
            holdTime_[i] += dt;
            if (holdTime_[i] >= nextRepeat_[i]) {
                pressed |= bit;
                nextRepeat_[i] += 0.09f;
                if (nextRepeat_[i] < holdTime_[i]) nextRepeat_[i] = holdTime_[i] + 0.09f;
            }
        } else {
            holdTime_[i] = 0.0f;
            nextRepeat_[i] = 0.38f;
        }
    }
    prevHeld_ = held;
}

void App::handleInput(const RawInput &input, float dt) {
    uint32_t pressed = 0;
    addNav(input.held, dt, pressed);
    if (isAlbumPrompt() && !albumManualFocus_) {
        const int focus = (input.held & Btn::Next) ? 0 : 1;
        if (confirm_.focus != focus) {
            confirm_.focus = focus;
            dirty_ = true;
        }
    }
    const bool wasAlbumPrompt = isAlbumPrompt();
    if (touchEdgeCooldown_ > 0.0f) touchEdgeCooldown_ = std::max(0.0f, touchEdgeCooldown_ - dt);

    // Touch gestures:
    //  - desktop cards defer tap activation to release and support long-press / drag
    //    straight into edit mode, plus edge switching while carrying a tile;
    //  - library grid taps are deferred so vertical swipes can scroll;
    //  - edit mode supports direct drag-and-drop from any point on a tile.
    if (input.touchDown) {
        touchTapPending_ = false;
        touchDragging_ = false;
        touchScrollAccum_ = 0.0f;
        desktopTouchPending_ = false;
        desktopTouchIndex_ = -1;
        desktopTouchHold_ = 0.0f;
        desktopSwipeTracking_ = false;
        desktopSwipeActive_ = false;
        editTouchDrag_ = false;
        editTouchMoved_ = false;
        editTouchTapCandidate_ = false;
        const bool contentTouch = input.touchY >= 90.0f && input.touchY <= 628.0f;
        if (overlay_ == Overlay::None && screen_ == Screen::Library && libFocus_ != LibFocus::Toolbar &&
            input.touchX >= 65.0f && input.touchX <= 795.0f && input.touchY >= 152.0f && input.touchY <= 612.0f) {
            touchTapPending_ = true;
            touchPendingX_ = input.touchX;
            touchPendingY_ = input.touchY;
        } else if (overlay_ == Overlay::None && screen_ == Screen::Desktop && contentTouch) {
            if (editMode_) {
                if (heldCard_ >= 0) {
                    editTouchDrag_ = true;
                    editTouchMoved_ = true;
                    updateHeldDragFromTouch(input.touchX, input.touchY, true);
                } else {
                    const int cardIdx = desktopCardAtPoint(input.touchX, input.touchY);
                    if (cardIdx >= 0) {
                        beginHeldCard(cardIdx);
                        editTouchDrag_ = true;
                        editTouchMoved_ = false;
                        editTouchTapCandidate_ = true;
                        editTouchStartX_ = input.touchX;
                        editTouchStartY_ = input.touchY;
                    } else {
                        int col = 0, row = 0;
                        editCellAtPoint(input.touchX, input.touchY, col, row);
                        editCursorCol_ = col;
                        editCursorRow_ = row;
                        deskFocusIndex_ = cardAtCell(col, row);
                        dirty_ = true;
                    }
                }
            } else {
                const int cardIdx = desktopCardAtPoint(input.touchX, input.touchY);
                if (cardIdx >= 0) {
                    desktopTouchPending_ = true;
                    desktopTouchIndex_ = cardIdx;
                    desktopTouchStartX_ = input.touchX;
                    desktopTouchStartY_ = input.touchY;
                    desktopTouchHold_ = 0.0f;
                } else {
                    handleTap(input.touchX, input.touchY);
                }
                // Track every non-edit desktop touch for horizontal swipe paging
                // (unless a tap above already opened an overlay or switched screens).
                if (overlay_ == Overlay::None && screen_ == Screen::Desktop) {
                    desktopSwipeTracking_ = true;
                    desktopSwipeStartX_ = input.touchX;
                    desktopSwipeStartY_ = input.touchY;
                }
            }
        } else {
            handleTap(input.touchX, input.touchY);
        }
    }

    if (input.touchHeld && touchTapPending_) {
        if (!touchDragging_) {
            if (std::fabs(input.touchX - touchPendingX_) > 14.0f || std::fabs(input.touchY - touchPendingY_) > 14.0f) {
                touchDragging_ = true;
                touchScrollAccum_ = 0.0f;
            }
        }
        if (touchDragging_ && screen_ == Screen::Library && overlay_ == Overlay::None && libFocus_ == LibFocus::Grid) {
            touchScrollAccum_ += input.touchDY;
            while (touchScrollAccum_ >= 44.0f) {
                touchScrollAccum_ -= 44.0f;
                moveGridVertical(-1);
            }
            while (touchScrollAccum_ <= -44.0f) {
                touchScrollAccum_ += 44.0f;
                moveGridVertical(1);
            }
        }
    }

    // Desktop swipe paging: a mostly horizontal drag across the desktop content
    // switches to the next (left) or previous (right) desktop on release.
    if (input.touchHeld && desktopSwipeTracking_) {
        const bool swipeContext = overlay_ == Overlay::None && screen_ == Screen::Desktop && !editMode_;
        if (!swipeContext) {
            desktopSwipeTracking_ = false;
            desktopSwipeActive_ = false;
            desktopTouchPending_ = false;
            desktopTouchIndex_ = -1;
            desktopTouchHold_ = 0.0f;
        } else {
            const float dx = input.touchX - desktopSwipeStartX_;
            const float dy = input.touchY - desktopSwipeStartY_;
            if (!desktopSwipeActive_) {
                if (std::fabs(dx) >= kDesktopSwipeThreshold &&
                    std::fabs(dx) > std::fabs(dy) * kDesktopSwipeAxisRatio) {
                    desktopSwipeActive_ = true;
                    desktopTouchPending_ = false;
                    desktopTouchIndex_ = -1;
                    desktopTouchHold_ = 0.0f;
                } else if (std::fabs(dx) > kDesktopTouchSlop || std::fabs(dy) > kDesktopTouchSlop) {
                    // A scrub that is not a tap must not turn into a delayed
                    // long-press edit pickup.
                    desktopTouchPending_ = false;
                    desktopTouchIndex_ = -1;
                    desktopTouchHold_ = 0.0f;
                }
            }
        }
    }

    // Long-press on a desktop tile (2 seconds) starts edit mode and picks it up.
    // A finger resting or sliding slightly before that stays a normal tap, so
    // tiles cannot be picked up accidentally.
    if (input.touchHeld && desktopTouchPending_) {
        desktopTouchHold_ += dt;
        if (desktopTouchHold_ >= kDesktopTouchLongPressSec) {
            const int idx = desktopTouchIndex_;
            desktopTouchPending_ = false;
            desktopTouchIndex_ = -1;
            desktopSwipeTracking_ = false;
            desktopSwipeActive_ = false;
            if (overlay_ == Overlay::None && screen_ == Screen::Desktop && !editMode_ && !config_.desktops.empty()) {
                const Desktop &d = config_.desktops[static_cast<size_t>(config_.activeDesktop)];
                if (idx >= 0 && idx < static_cast<int>(d.cards.size())) {
                    editMode_ = true;
                    heldCard_ = -1;
                    heldOrigDesktop_ = -1;
                    editTouchTapCandidate_ = false;
                    beginHeldCard(idx);
                    editTouchDrag_ = true;
                    editTouchMoved_ = false;
                    updateHeldDragFromTouch(input.touchX, input.touchY, true);
                    dirty_ = true;
                }
            }
        }
    }

    if (input.touchHeld && editTouchDrag_ && overlay_ == Overlay::None && screen_ == Screen::Desktop && editMode_ &&
        heldCard_ >= 0) {
        bool candidateTap = false;
        if (editTouchTapCandidate_) {
            const float dx = input.touchX - editTouchStartX_;
            const float dy = input.touchY - editTouchStartY_;
            if (std::fabs(dx) <= kEditTouchSlop && std::fabs(dy) <= kEditTouchSlop) {
                candidateTap = true;
            } else {
                editTouchTapCandidate_ = false;
            }
        }
        if (!candidateTap) updateHeldDragFromTouch(input.touchX, input.touchY, true);
    }

    if (input.touchUp) {
        if (touchTapPending_) {
            if (!touchDragging_) handleTap(touchPendingX_, touchPendingY_);
            touchTapPending_ = false;
            touchDragging_ = false;
        }
        if (desktopTouchPending_) {
            desktopTouchPending_ = false;
            desktopTouchIndex_ = -1;
            const float moveX = input.touchX - desktopTouchStartX_;
            const float moveY = input.touchY - desktopTouchStartY_;
            // A short swipe/scrub that did not reach the 2 s long-press threshold
            // is not a tap, so it neither launches the tile nor moves it.
            if (std::fabs(moveX) <= kDesktopTouchSlop && std::fabs(moveY) <= kDesktopTouchSlop)
                handleTap(desktopTouchStartX_, desktopTouchStartY_);
        }
        if (desktopSwipeTracking_) {
            const float dx = input.touchX - desktopSwipeStartX_;
            const float dy = input.touchY - desktopSwipeStartY_;
            const bool swipeContext = overlay_ == Overlay::None && screen_ == Screen::Desktop && !editMode_;
            const bool horizontal = std::fabs(dx) >= kDesktopSwipeThreshold &&
                                    std::fabs(dx) > std::fabs(dy) * kDesktopSwipeAxisRatio;
            const bool doSwipe = swipeContext && horizontal;
            desktopSwipeTracking_ = false;
            desktopSwipeActive_ = false;
            if (doSwipe) {
                desktopTouchPending_ = false;
                desktopTouchIndex_ = -1;
                // Finger moves left -> next desktop; right -> previous desktop.
                switchDesktop(dx < 0.0f ? 1 : -1, true);
            }
        }
        if (editTouchDrag_) {
            if (overlay_ == Overlay::None && screen_ == Screen::Desktop && editMode_ && heldCard_ >= 0) {
                const bool moved = editTouchMoved_ && (config_.activeDesktop != heldOrigDesktop_ ||
                                                       editCursorCol_ != heldOrigCol_ || editCursorRow_ != heldOrigRow_);
                const bool tapLike = editTouchTapCandidate_ && !editTouchMoved_ &&
                                     std::fabs(input.touchX - editTouchStartX_) <= kEditTouchSlop &&
                                     std::fabs(input.touchY - editTouchStartY_) <= kEditTouchSlop;
                if (moved) {
                    if (!dropHeldCard()) {
                        showToast(tr("Сюда плитка не помещается", "The tile does not fit here"), 2);
                        editCancelHeld();
                    }
                } else if (tapLike) {
                    // A short tap on a tile in edit mode opens its action menu
                    // (Move/Size live there only in edit mode), so touch-only
                    // players can reach Move and Size too.
                    const int tapIdx = heldCard_;
                    const int tapDesk = heldOrigDesktop_;
                    editCancelHeld();
                    if (!config_.desktops.empty() && tapDesk == config_.activeDesktop && tapIdx >= 0) {
                        Desktop &d = config_.desktops[static_cast<size_t>(config_.activeDesktop)];
                        if (tapIdx < static_cast<int>(d.cards.size())) {
                            const Card &c = d.cards[static_cast<size_t>(tapIdx)];
                            deskFocusIndex_ = tapIdx;
                            editCursorCol_ = c.col;
                            editCursorRow_ = c.row;
                            RectF r = cardScreenRect(c);
                            openCardContext(tapIdx, r.x + r.w * 0.55f, r.y + 40.0f);
                        }
                    }
                } else {
                    editCancelHeld();
                }
            } else {
                heldCard_ = -1;
                heldOrigDesktop_ = -1;
            }
            editTouchDrag_ = false;
            editTouchMoved_ = false;
            editTouchTapCandidate_ = false;
        }
    }
    // A simultaneous tap and R must not also page the desktop after closing.
    if (pressed && wasAlbumPrompt == isAlbumPrompt()) navigate(pressed);
}

bool App::handleTap(float x, float y) {
    for (int i = static_cast<int>(hits_.size()) - 1; i >= 0; --i) {
        const HitRegion &h = hits_[static_cast<size_t>(i)];
        if (h.rect.contains(x, y)) {
            handleAction(h.action);
            return true;
        }
    }
    return false;
}

void App::navigate(uint32_t p) {
    switch (overlay_) {
    case Overlay::Launching:
        return;
    case Overlay::Menu:
        navigateMenu(p);
        return;
    case Overlay::DesktopManager:
        navigateDesktopManager(p);
        return;
    case Overlay::Confirm:
        if (p & Btn::Back) {
            cancelConfirm();
        } else if (p & Btn::Confirm) {
            activateConfirm();
        } else if ((p & Btn::Left) || (p & Btn::Right)) {
            if (confirm_.showCancel) {
                if (isAlbumPrompt()) albumManualFocus_ = true;
                const int nf = (p & Btn::Left) ? 1 : 0;
                if (nf != confirm_.focus) {
                    confirm_.focus = nf;
                    dirty_ = true;
                }
            }
        }
        return;
    case Overlay::Error:
        if (p & (Btn::Confirm | Btn::Back | Btn::Context)) {
            overlay_ = errorReturn_;
            errorReturn_ = Overlay::None;
            dirty_ = true;
        }
        return;
    case Overlay::Details:
        if (p & (Btn::Confirm | Btn::Back | Btn::Context)) {
            overlay_ = Overlay::None;
            dirty_ = true;
        }
        return;
    case Overlay::SteamGrid:
        navigateSteamGrid(p);
        return;
    case Overlay::Profiles:
        navigateProfiles(p);
        return;
    case Overlay::Tools:
        navigateTools(p);
        return;
    case Overlay::QuickSettings:
        navigateQuickSettings(p);
        return;
    case Overlay::AddWidgets:
        navigateAddWidgets(p);
        return;
    case Overlay::Power:
        navigatePowerMenu(p);
        return;
    case Overlay::Diagnostics:
        navigateDiagnostics(p);
        return;
    case Overlay::Wallpapers:
        navigateWallpaperPicker(p);
        return;
    case Overlay::Onboarding:
        navigateOnboarding(p);
        return;
    case Overlay::MenuSetup:
        navigateMenuSetup(p);
        return;
    case Overlay::Update:
        navigateUpdate(p);
        return;
    case Overlay::NetHelp:
        navigateNetworkHelp(p);
        return;
    case Overlay::None:
        break;
    }
    if (p & Btn::Tools) {
        openTools();
        return;
    }
    if (focusArea_ == FocusArea::TopBar) {
        navigateTopBar(p);
        return;
    }
    if (focusArea_ == FocusArea::Dock) {
        navigateDock(p);
        return;
    }
    if (screen_ == Screen::Desktop) navigateDesktop(p);
    else if (screen_ == Screen::Library) navigateLibrary(p);
    else navigateSettings(p);
}

// ---------------------------------------------------------------------------
// Touch action dispatcher
// ---------------------------------------------------------------------------

void App::handleAction(const std::string &action) {
    if (action.empty() || action == "swallow" || action == "noop" || action == "menu:disabled") return;
    if (action == "sgdb:none") return;
    if (startsWith(action, "lock:")) {
        handleLockAction(action.substr(5));
        return;
    }
    if (startsWith(action, "onboarding:")) {
        if (action == "onboarding:panel") return;
        if (action == "onboarding:lang") onboardingChange(0, 1);
        else if (action == "onboarding:theme") onboardingChange(1, 1);
        else if (action == "onboarding:scale") onboardingChange(2, 1);
        else if (action == "onboarding:start") closeOnboarding();
        return;
    }
    if (action == "top:settings") {
        if (screen_ != Screen::Settings) settingsReturn_ = screen_;
        overlay_ = Overlay::None;
        screen_ = Screen::Settings;
        settingsSection_ = 0;
        settingsRow_ = 0;
        settingsTopRow_ = 0;
        settingsScroll_ = 0.0f;
        focusArea_ = FocusArea::Content;
        dirty_ = true;
        return;
    }
    if (action == "top:gallery") {
        requestAlbum();
        return;
    }
    if (action == "top:pads") {
        const bool ok = platform_.openControllersMenu();
        if (!ok) showToast(tr("Меню контроллеров недоступно", "Controllers menu unavailable"), 0);
        dirty_ = true;
        return;
    }
    if (action == "top:tools") {
        openTools();
        return;
    }
    if (action == "top:profile") {
        openProfilePicker();
        return;
    }
    if (action == "profile:panel") return;
    if (action == "profile:outside" || action == "profile:close") {
        overlay_ = Overlay::None;
        dirty_ = true;
        return;
    }
    if (startsWith(action, "profile:")) {
        int idx = 0;
        if (parseIntStrict(action.substr(8), idx)) selectProfile(idx);
        return;
    }
    if (startsWith(action, "tools:")) {
        if (action == "tools:outside" || action == "tools:close") {
            overlay_ = Overlay::None;
            dirty_ = true;
        } else if (action == "tools:panel") {
            return;
        } else if (startsWith(action, "tools:card:")) {
            int idx = 0;
            if (parseIntStrict(action.substr(11), idx) && idx >= 0 && idx < 5) {
                toolsFocus_ = idx;
                activateToolCard(idx);
            }
        }
        return;
    }
    if (startsWith(action, "menusetup:")) {
        if (action == "menusetup:outside") {
            overlay_ = Overlay::None;
            dirty_ = true;
        } else if (action == "menusetup:panel") {
            return;
        } else if (startsWith(action, "menusetup:row:")) {
            int idx = 0;
            if (parseIntStrict(action.substr(14), idx) && idx >= 0 && idx < 5) {
                menuSetupFocus_ = idx;
                activateMenuSetupItem(idx);
            }
        }
        return;
    }
    if (startsWith(action, "qs:")) {
        if (action == "qs:outside" || action == "qs:close") {
            overlay_ = Overlay::None;
            dirty_ = true;
        } else if (action == "qs:panel") {
            return;
        } else if (startsWith(action, "qs:dec:") || startsWith(action, "qs:inc:")) {
            const bool inc = startsWith(action, "qs:inc:");
            int idx = 0;
            if (parseIntStrict(action.substr(7), idx) && idx >= 0 && idx < quickSettingRowCount()) {
                quickSettingsFocus_ = idx;
                quickSettingChange(idx, inc ? 1 : -1);
            }
        } else if (startsWith(action, "qs:row:")) {
            int idx = 0;
            if (parseIntStrict(action.substr(7), idx) && idx >= 0 && idx < quickSettingRowCount()) {
                const auto rows = quickSettingRows();
                const bool was = (quickSettingsFocus_ == idx);
                quickSettingsFocus_ = idx;
                bumpFocus();
                if (idx < static_cast<int>(rows.size())) {
                    const SettingRow &row = rows[static_cast<size_t>(idx)];
                    if (row.enabled && (row.kind == SettingRow::Toggle || row.kind == SettingRow::Action ||
                                        (row.kind == SettingRow::Choice && was))) {
                        quickSettingActivate(idx);
                    }
                }
                dirty_ = true;
            }
        }
        return;
    }
    if (startsWith(action, "addw:")) {
        if (action == "addw:outside" || action == "addw:close") {
            overlay_ = Overlay::None;
            dirty_ = true;
        } else if (action == "addw:panel") {
            return;
        } else if (startsWith(action, "addw:row:")) {
            int idx = 0;
            if (parseIntStrict(action.substr(9), idx) && idx >= 0 && idx < static_cast<int>(WidgetKind::Count)) {
                addWidgetsFocus_ = idx;
                activateAddWidget(idx);
            }
        }
        return;
    }
    if (startsWith(action, "power:")) {
        if (action == "power:outside" || action == "power:close") {
            overlay_ = Overlay::None;
            dirty_ = true;
        } else if (action == "power:panel") {
            return;
        } else if (startsWith(action, "power:row:")) {
            int idx = 0;
            if (parseIntStrict(action.substr(10), idx) && idx >= 0 && idx < powerRowCount()) {
                powerFocus_ = idx;
                activatePowerItem(idx);
            }
        }
        return;
    }
    if (startsWith(action, "diag:")) {
        if (action == "diag:outside" || action == "diag:close") {
            overlay_ = Overlay::None;
            dirty_ = true;
        } else if (action == "diag:clear") {
            diagFocus_ = 0;
            activateDiagAction(0);
        } else if (action == "diag:report") {
            diagFocus_ = 1;
            activateDiagAction(1);
        }
        return;
    }
    if (startsWith(action, "wp:")) {
        if (action == "wp:outside" || action == "wp:close") {
            overlay_ = Overlay::None;
            dirty_ = true;
        } else if (action == "wp:panel") {
            return;
        } else if (startsWith(action, "wp:tab:")) {
            int t = 0;
            if (parseIntStrict(action.substr(7), t) && (t == 0 || t == 1)) {
                wpicker_.tab = t;
                bumpFocus();
                dirty_ = true;
            }
        } else if (startsWith(action, "wp:tile:")) {
            int idx = 0;
            if (parseIntStrict(action.substr(8), idx)) {
                std::string chosen;
                if (wpicker_.tab == 0) {
                    if (idx >= 0 && idx < static_cast<int>(wallpaperDefs().size()))
                        chosen = wallpaperDefs()[static_cast<size_t>(idx)].id;
                } else if (idx >= 0 && idx < static_cast<int>(wpicker_.shots.size())) {
                    chosen = "album:" + wpicker_.shots[static_cast<size_t>(idx)].path;
                }
                if (!chosen.empty()) {
                    setDesktopWallpaper(chosen);
                    const std::string name = wallpaperName(chosen);
                    overlay_ = Overlay::None;
                    dirty_ = true;
                    showToast((ru() ? "Обои: " : "Wallpaper: ") + name, 0);
                }
            }
        }
        return;
    }
    if (action == "update:outside" || action == "update:close") {
        if (overlay_ == Overlay::Update) closeUpdateOverlay();
        return;
    }
    if (action == "update:panel") return;
    if (action == "update:action") {
        if (overlay_ == Overlay::Update) activateUpdateAction();
        return;
    }
    if (action == "sgdb:close") {
        if (sgdb_.busy) platform_.sgdbCancel();
        overlay_ = Overlay::None;
        sgdb_.active = false;
        sgdb_.busy = false;
        dirty_ = true;
        return;
    }
    if (action == "sgdb:back") {
        if (sgdb_.busy) return;
        if (sgdb_.stage == 2) {
            sgdb_.stage = 1;
            sgdb_.error.clear();
        } else {
            overlay_ = Overlay::None;
            sgdb_.active = false;
        }
        dirty_ = true;
        return;
    }
    if (action == "sgdb:retry") {
        if (!sgdb_.busy && sgdb_.stage == 5 && !sgdb_.itemId.empty() && !config_.steamGridDbKey.empty()) {
            openSteamGridPicker(sgdb_.itemId);
        }
        return;
    }
    if (action == "sgdb:apply") {
        if (!sgdb_.busy && sgdb_.stage == 2 && !sgdb_.assets.empty()) {
            sgdb_.stage = 0;
            sgdb_.busy = true;
            sgdb_.busyText = tr("Скачивание обложки…", "Downloading cover…");
            platform_.sgdbApply(sgdb_.itemId, sgdb_.assetIndex);
            dirty_ = true;
        }
        return;
    }
    if (action == "sgdb:prev") {
        if (sgdb_.stage == 2 && !sgdb_.busy) sgdbSelectAsset(sgdb_.assetIndex - 1);
        return;
    }
    if (action == "sgdb:next") {
        if (sgdb_.stage == 2 && !sgdb_.busy) sgdbSelectAsset(sgdb_.assetIndex + 1);
        return;
    }
    if (action == "sgdb:kind") {
        sgdbToggleKind();
        return;
    }
    if (action == "sgdb:clear") {
        sgdbClearCover();
        return;
    }
    if (startsWith(action, "sgdb:match:")) {
        if (!sgdb_.busy && sgdb_.stage == 1) {
            int idx = 0;
            if (parseIntStrict(action.substr(11), idx)) sgdbStartAssets(idx);
        }
        return;
    }

    auto openLibraryScreen = [&]() {
        overlay_ = Overlay::None;
        editMode_ = false;
        heldCard_ = -1;
        focusArea_ = FocusArea::Content;
        if (screen_ != Screen::Library) {
            screen_ = Screen::Library;
            libFocus_ = LibFocus::Grid;
        }
        dirty_ = true;
    };
    auto openSettingsScreen = [&]() {
        if (screen_ != Screen::Settings) {
            settingsReturn_ = screen_ == Screen::Library ? Screen::Library : Screen::Desktop;
            settingsSection_ = 0;
            settingsRow_ = 0;
            settingsTopRow_ = 0;
            settingsScroll_ = 0.0f;
        }
        overlay_ = Overlay::None;
        editMode_ = false;
        heldCard_ = -1;
        focusArea_ = FocusArea::Content;
        screen_ = Screen::Settings;
        dirty_ = true;
    };
    auto openDesktopScreen = [&]() {
        overlay_ = Overlay::None;
        editMode_ = false;
        heldCard_ = -1;
        focusArea_ = FocusArea::Content;
        screen_ = Screen::Desktop;
        dirty_ = true;
    };

    if (action == "dock:desktop") {
        openDesktopScreen();
        return;
    }
    if (action == "dock:library") {
        openLibraryScreen();
        return;
    }
    if (action == "dock:desktops") {
        openDesktopScreen();
        openDesktopManager();
        return;
    }
    if (action == "dock:tools") {
        openTools();
        return;
    }
    if (action == "dock:settings") {
        openSettingsScreen();
        return;
    }
    if (action == "top:prevdesk") {
        if (screen_ == Screen::Desktop && overlay_ == Overlay::None && !editMode_) switchDesktop(-1, true);
        return;
    }
    if (action == "top:nextdesk") {
        if (screen_ == Screen::Desktop && overlay_ == Overlay::None && !editMode_) switchDesktop(1, true);
        return;
    }
    if (action == "top:deskpill") {
        if (screen_ == Screen::Desktop && overlay_ == Overlay::None) openDesktopManager();
        return;
    }

    // ----- overlays -----
    if (startsWith(action, "menu:")) {
        int idx = 0;
        if (stripInt(action, "menu:", idx)) {
            activateMenuItem(idx);
        } else if (action == "menu:outside") {
            closeMenuOrBack();
        }
        return;
    }
    if (action == "confirm:ok") {
        confirm_.focus = 0;
        activateConfirm();
        return;
    }
    if (action == "confirm:cancel") {
        confirm_.focus = 1;
        cancelConfirm();
        return;
    }
    if (action == "error:ok") {
        overlay_ = errorReturn_;
        errorReturn_ = Overlay::None;
        dirty_ = true;
        return;
    }
    if (action == "details:close") {
        overlay_ = Overlay::None;
        dirty_ = true;
        return;
    }
    if (action == "nethelp:close" || action == "nethelp:outside") {
        overlay_ = Overlay::None;
        dirty_ = true;
        return;
    }
    if (action == "nethelp:return") {
        activateNetworkHelpAction(1);
        return;
    }
    if (action == "overlay:outside") {
        if (overlay_ == Overlay::Confirm) {
            cancelConfirm();
        } else if (overlay_ == Overlay::Menu) {
            closeMenuOrBack();
        } else if (overlay_ == Overlay::Details) {
            overlay_ = Overlay::None;
            dirty_ = true;
        } else if (overlay_ == Overlay::Error) {
            overlay_ = errorReturn_;
            errorReturn_ = Overlay::None;
            dirty_ = true;
        } else if (overlay_ == Overlay::DesktopManager) {
            overlay_ = Overlay::None;
            dirty_ = true;
        }
        return;
    }
    if (startsWith(action, "dm:")) {
        if (action == "dm:add") {
            dmAddDesktop();
            return;
        }
        if (action == "dm:delete") {
            dmRequestDelete();
            return;
        }
        if (action == "dm:rename") {
            dmRequestRename();
            return;
        }
        if (action == "dm:close") {
            overlay_ = Overlay::None;
            dirty_ = true;
            return;
        }
        int idx = 0;
        if (stripInt(action, "dm:", idx)) {
            if (idx >= 0 && idx < static_cast<int>(config_.desktops.size())) {
                if (dmFocus_ == idx) {
                    activateDesktopManager();
                } else {
                    dmFocus_ = idx;
                    dirty_ = true;
                }
            }
            return;
        }
        return;
    }

    // ----- settings -----
    if (startsWith(action, "set:")) {
        int v = 0;
        if (stripInt(action, "set:section:", v)) {
            settingsSection_ = std::clamp(v, 0, 5);
            settingsRow_ = 0;
            settingsTopRow_ = 0;
            settingsScroll_ = 0.0f;
            focusArea_ = FocusArea::Content;
            bumpFocus();
            dirty_ = true;
            return;
        }
        if (stripInt(action, "set:row:", v)) {
            int cnt = settingsRowCount();
            if (cnt > 0) {
                settingsRow_ = std::clamp(v, 0, cnt - 1);
                bumpFocus();
                ensureSettingsRowVisible();
            }
            dirty_ = true;
            return;
        }
        if (stripInt(action, "set:inc:", v) || stripInt(action, "set:dec:", v)) {
            int cnt = settingsRowCount();
            if (cnt > 0 && v >= 0 && v < cnt) {
                bool inc = action.find(":inc:") != std::string::npos;
                settingsRow_ = v;
                bumpFocus();
                ensureSettingsRowVisible();
                changeSetting(inc ? 1 : -1);
            }
            return;
        }
        if (stripInt(action, "set:toggle:", v)) {
            int cnt = settingsRowCount();
            if (cnt > 0 && v >= 0 && v < cnt) {
                settingsRow_ = v;
                bumpFocus();
                ensureSettingsRowVisible();
                auto rows = settingRows(settingsSection_);
                if (v < static_cast<int>(rows.size()) && rows[static_cast<size_t>(v)].kind == SettingRow::Toggle &&
                    rows[static_cast<size_t>(v)].enabled) {
                    const bool on = rows[static_cast<size_t>(v)].value == "Вкл" || rows[static_cast<size_t>(v)].value == "On";
                    changeSetting(on ? -1 : 1);
                }
            }
            return;
        }
        if (stripInt(action, "set:activate:", v)) {
            int cnt = settingsRowCount();
            if (cnt > 0 && v >= 0 && v < cnt) {
                settingsRow_ = v;
                bumpFocus();
                ensureSettingsRowVisible();
                activateSetting();
            }
            return;
        }
        if (stripInt(action, "set:theme:", v)) {
            if (v >= 0 && v < static_cast<int>(themeDefs().size())) {
                applyThemeSelection(themeDefs()[static_cast<size_t>(v)].id);
            }
            return;
        }
        if (stripInt(action, "set:wallpaper:", v)) {
            if (v >= 0 && v < static_cast<int>(wallpaperDefs().size()) && !config_.desktops.empty()) {
                config_.desktops[static_cast<size_t>(config_.activeDesktop)].wallpaper =
                    wallpaperDefs()[static_cast<size_t>(v)].id;
                applyWallpaperNow(true);
                saveConfig();
                dirty_ = true;
            }
            return;
        }
        if (stripInt(action, "set:accent:", v)) {
            const auto &accents = accentDefsForTheme(config_.theme);
            if (v >= 0 && v < static_cast<int>(accents.size())) {
                config_.accent = accents[static_cast<size_t>(v)].id;
                applyPalette();
                saveConfig();
                dirty_ = true;
            }
            return;
        }
        if (action == "set:anim") {
            toggleAnimations();
            return;
        }
        if (action == "set:clock24") {
            toggleClock24();
            return;
        }
        if (action == "set:reset") {
            requestResetAppearance();
            return;
        }
        return;
    }

    // ----- library -----
    if (startsWith(action, "lib:")) {
        if (action == "lib:details:panel") return;
        if (action == "lib:details-toggle") {
            const bool open = !config_.libraryDetails;
            setLibraryDetails(open);
            if (open) {
                libFocus_ = LibFocus::Details;
                libDetailAction_ = 0;
                bumpFocus();
            } else {
                libFocus_ = LibFocus::Grid;
                dirty_ = true;
            }
            return;
        }
        if (action == "lib:details-close") {
            setLibraryDetails(false);
            libFocus_ = LibFocus::Grid;
            dirty_ = true;
            return;
        }
        if (action == "lib:search") {
            libFocus_ = LibFocus::Toolbar;
            libToolbarIndex_ = 0;
            openSearch();
            return;
        }
        if (action == "lib:search:clear") {
            if (!libSearch_.empty()) {
                libSearch_.clear();
                rebuildVisible();
                dirty_ = true;
            }
            return;
        }
        if (action == "lib:sort") {
            libFocus_ = LibFocus::Toolbar;
            libToolbarIndex_ = 1;
            cycleSort();
            return;
        }
        if (action == "lib:rescan") {
            libFocus_ = LibFocus::Toolbar;
            libToolbarIndex_ = 2;
            startScan(true);
            return;
        }
        if (action == "lib:empty:reset") {
            libSearch_.clear();
            config_.filter = "all";
            config_.sort = "name";
            rebuildVisible();
            libScrollRow_ = static_cast<float>(libScrollTargetRow_);
            saveConfig();
            dirty_ = true;
            return;
        }
        std::string rest = action.substr(4);
        if (startsWith(rest, "filter:")) {
            std::string f = rest.substr(7);
            if (f == "all" || f == "game" || f == "homebrew" || f == "widget" || f == "favorites" || f == "recent") {
                libFocus_ = LibFocus::Grid;
                setFilterDirect(f);
            }
            return;
        }
        if (startsWith(rest, "more:")) {
            std::string id = rest.substr(5);
            if (items_.count(id)) {
                libSelectedId_ = id;
                libFocus_ = LibFocus::Grid;
                ensureGridVisible();
                openLibItemMenu(id);
            }
            return;
        }
        if (startsWith(rest, "item:")) {
            std::string id = rest.substr(5);
            if (!items_.count(id)) return;
            bool was = (libSelectedId_ == id && libFocus_ == LibFocus::Grid);
            libSelectedId_ = id;
            libFocus_ = LibFocus::Grid;
            libDetailAction_ = 0;
            ensureGridVisible();
            dirty_ = true;
            if (was) activateLibrary(); // double tap/click keeps its primary action (launch/resume, widget add)
            return;
        }
        if (startsWith(rest, "detail:")) {
            int idx = -1;
            if (parseIntStrict(rest.substr(7), idx)) {
                const LibraryItem *sel = selectedLibraryItem();
                if (sel) {
                    int cnt = detailActionCount(*sel);
                    if (idx >= 0 && idx < cnt) {
                        libFocus_ = LibFocus::Details;
                        libDetailAction_ = idx;
                        performDetailAction(idx);
                    }
                }
            }
            return;
        }
        return;
    }

    // ----- desktop cards and edit cells -----
    if (startsWith(action, "card:")) {
        int idx = 0;
        if (stripInt(action, "card:more:", idx)) {
            if (config_.desktops.empty()) return;
            Desktop &d = config_.desktops[static_cast<size_t>(config_.activeDesktop)];
            if (idx >= 0 && idx < static_cast<int>(d.cards.size())) {
                deskFocusIndex_ = idx;
                focusAnim_ = 1.0f;
                focusAnimActive_ = false;
                RectF r = cardScreenRect(d.cards[static_cast<size_t>(idx)]);
                openCardContext(idx, r.x + r.w * 0.55f, r.y + 40.0f);
            }
            return;
        }
        if (stripInt(action, "card:", idx)) {
            if (editMode_ || config_.desktops.empty() || overlay_ != Overlay::None) return;
            Desktop &d = config_.desktops[static_cast<size_t>(config_.activeDesktop)];
            if (idx >= 0 && idx < static_cast<int>(d.cards.size())) {
                bool was = (deskFocusIndex_ == idx);
                deskFocusIndex_ = idx;
                focusAnim_ = 0.0f;
                focusAnimActive_ = config_.animations;
                dirty_ = true;
                if (was) activateDesktop();
            }
            return;
        }
        return;
    }
    int ec = 0, er = 0;
    if (splitPair(action, "edit:cell:", ec, er)) {
        if (!editMode_ || config_.desktops.empty()) return;
        Desktop &d = config_.desktops[static_cast<size_t>(config_.activeDesktop)];
        if (ec < 0 || ec >= kGridCols || er < 0 || er >= kGridRows) return;
        if (heldCard_ >= 0 && heldCard_ < static_cast<int>(d.cards.size())) {
            const Card &c = d.cards[static_cast<size_t>(heldCard_)];
            editCursorCol_ = std::clamp(ec, 0, kGridCols - c.w);
            editCursorRow_ = std::clamp(er, 0, kGridRows - c.h);
            if (cardFits(d, editCursorCol_, editCursorRow_, c.w, c.h, heldCard_)) {
                editPickOrDrop();
            } else {
                showToast(tr("Сюда плитка не помещается", "The tile does not fit here"), 2);
                dirty_ = true;
            }
        } else {
            editCursorCol_ = ec;
            editCursorRow_ = er;
            int idx = cardAtCell(ec, er);
            if (idx >= 0) {
                deskFocusIndex_ = idx;
                const Card &c = d.cards[static_cast<size_t>(idx)];
                editCursorCol_ = c.col;
                editCursorRow_ = c.row;
                heldCard_ = idx;
                heldOrigCol_ = c.col;
                heldOrigRow_ = c.row;
            }
            dirty_ = true;
        }
        return;
    }
}

// ---------------------------------------------------------------------------
// Per-frame update
// ---------------------------------------------------------------------------

void App::applyLifecycle(uint32_t events, const RawInput &input, bool &swallowInput) {
    if (events == 0) return;
    if (events & LifecycleAlbumFailed) {
        prevHeld_ = input.held;
        swallowInput = true;
        showToast(tr("Не удалось открыть Альбом", "Could not open Album"), 2);
    }
    const bool focusLost = (events & LifecycleFocusLost) != 0;
    const bool focusGained = (events & LifecycleFocusGained) != 0;
    const bool docked = (events & LifecycleDocked) != 0;
    const bool handheld = (events & LifecycleHandheld) != 0;
    const bool woke = (events & LifecycleWake) != 0;
    if (focusLost) LOG_INFO("app: lifecycle focus lost");
    if (focusGained) LOG_INFO("app: lifecycle resumed");
    if (woke) LOG_INFO("app: lifecycle wake");
    if (docked) LOG_INFO("app: lifecycle mode=docked");
    if (handheld) LOG_INFO("app: lifecycle mode=handheld");
    if (events & LifecyclePerformanceChanged) LOG_INFO("app: lifecycle performance mode changed");

    const bool inWakeBurst = animTime_ < wakeBurstUntil_;
    if (woke) wakeBurstUntil_ = animTime_ + 0.50f;
    // A tap armed before sleep must not unlock an already-locked screen on
    // wake; a fresh touchDown on this same wake frame re-arms it in updateLock.
    if (woke) lockTouchArmed_ = false;
    const bool resumeEvent = focusGained || docked || handheld || woke;
    // Extra focus/dock events often arrive in separate frames right after a
    // wake (NRO pause + focus state, a second foreground message, dock change).
    // They belong to the same resume: do not swallow a fresh press again and do
    // not run a second full service poll.
    const bool burstFollowup = inWakeBurst && !woke && resumeEvent;
    if (resumeEvent) {
        refreshDate();
        dateTimer_ = 1.0f;
        if (burstFollowup) {
            dirty_ = true;
        } else {
            sysTimer_ = 4.0f;
            gyroBaseValid_ = false;
            gyroSmoothX_ = gyroSmoothY_ = 0.0f;
            gyroInvalidTime_ = 0.0f;
            parallaxAnimating_ = false;
            touchTapPending_ = false;
            touchDragging_ = false;
            touchScrollAccum_ = 0.0f;
            editTouchDrag_ = false;
            editTouchMoved_ = false;
            editTouchTapCandidate_ = false;
            desktopTouchPending_ = false;
            desktopTouchIndex_ = -1;
            desktopTouchHold_ = 0.0f;
            desktopSwipeTracking_ = false;
            desktopSwipeActive_ = false;
            for (int i = 0; i < 4; ++i) {
                holdTime_[i] = 0.0f;
                nextRepeat_[i] = 0.38f;
            }
            if (!locked_) {
                // Unlocked UI: drop stale held input so it cannot activate a
                // tile on the first visible frame. Locked screens handle their
                // own edges in updateLock() and must not lose a fresh press.
                prevHeld_ = input.held;
                swallowInput = true;
            }
            if (woke) {
                // The full service poll can block on slow IPC right after
                // resume; draw the first frame/lock screen with cached values
                // and refresh shortly after instead.
                wakeRefreshPending_ = true;
                wakeRefreshDelay_ = 0.35f;
            } else {
                refreshSystem(true);
            }
            dirty_ = true;
        }
    }
    if (woke && config_.lockScreen && !locked_) lockNow("wake");
    if (focusLost) dirty_ = true;
}

bool App::frame(Canvas &canvas, const RawInput &input, float dt) {
    static bool firstRenderLogged = false;
    static bool firstRenderDone = false;
    const auto workStart = std::chrono::steady_clock::now();
    dt = std::clamp(dt, 0.001f, 0.05f);
    bool swallowInput = false;
    const uint32_t lifecycleEvents = platform_.pollLifecycle();
    const bool wokeThisFrame = (lifecycleEvents & LifecycleWake) != 0;
    applyLifecycle(lifecycleEvents, input, swallowInput);
    animTime_ += dt;
    if (!bootHealthyMarked_) {
        bootHealthyTimer_ += dt;
        if (bootHealthyTimer_ >= 2.0f) {
            platform_.markBootHealthy();
            bootHealthyMarked_ = true;
            LOG_INFO("app: boot healthy marker written");
        }
    }
    const float fpsSample = 1.0f / dt;
    if (fps_ <= 0.0f) {
        fps_ = fpsSample;
        frameMs_ = dt * 1000.0f;
    } else {
        fps_ += (fpsSample - fps_) * 0.06f;
        frameMs_ = dt * 1000.0f;
    }
    if (saveErrorCooldown_ > 0.0f) saveErrorCooldown_ -= dt;

    // Clock update every second.
    dateTimer_ -= dt;
    DateTime oldDate = now_;
    bool dateChanged = false;
    if (dateTimer_ <= 0.0f) {
        refreshDate();
        dateTimer_ = 1.0f;
        dateChanged = oldDate.valid != now_.valid || oldDate.hour != now_.hour || oldDate.minute != now_.minute ||
                      oldDate.day != now_.day || oldDate.month != now_.month || oldDate.wday != now_.wday ||
                      oldDate.year != now_.year;
        if (dateChanged) dirty_ = true;
    }

    // System info refresh (battery, network, memory, storage, controllers).
    sysTimer_ -= dt;
    if (sysTimer_ <= 0.0f) {
        sysTimer_ = 4.0f;
        refreshSystem(false);
    }

    updateParallax(dt);
    const bool userInput = input.held != 0 || input.touchDown || input.touchUp || input.touchHeld;
    const bool uiActive = userInput || transActive_ ||
                          lockExitActive_ || focusAnimActive_ || parallaxAnimating_ || launching_ || scan_.active;
    if (uiActive) inputQuiet_ = 0.0f;
    else inputQuiet_ = std::min(inputQuiet_ + dt, 10.0f);

    updateScan(dt);
    // Decode icons only after the interface has been quiet for a moment, so a
    // 100+ ms JPEG decode never lands in the middle of an animation or scroll.
    if (!transActive_ && !lockExitActive_ && !focusAnimActive_ && inputQuiet_ > 0.30f) updateIcons(dt);
    pollSteamGrid();
    pollUpdate(dt);
    if (overlay_ == Overlay::Wallpapers && wpicker_.tab == 1) updateWallpaperThumbs();

    if (toast_.active) {
        toast_.age += dt;
        if (toast_.age >= toast_.ttl) {
            toast_.active = false;
            dirty_ = true;
        }
    }
    wpFade_ = 1.0f;
    wpFrom_ = wpTo_;

    if (focusAnimActive_) {
        float dur = motionDuration(0.13f);
        if (dur <= 0.001f) {
            focusAnim_ = 1.0f;
            focusAnimActive_ = false;
        } else {
            focusAnim_ += dt / dur;
            if (focusAnim_ >= 1.0f) {
                focusAnim_ = 1.0f;
                focusAnimActive_ = false;
            }
        }
        if (!transActive_) dirty_ = true;
    }
    // Library/settings scrolling snaps instantly: animating it meant re-rendering
    // the whole grid/settings panel on every frame (20-40 ms/frame on the console).
    if (libScrollRow_ != static_cast<float>(libScrollTargetRow_)) {
        libScrollRow_ = static_cast<float>(libScrollTargetRow_);
        dirty_ = true;
    }
    if (settingsScroll_ != static_cast<float>(settingsTopRow_) * ui_layout::kSetRowStep) {
        settingsScroll_ = static_cast<float>(settingsTopRow_) * ui_layout::kSetRowStep;
        dirty_ = true;
    }
    updateCardMorphs(dt);

    const bool wasLockedBeforeUpdate = locked_;
    if (locked_) {
        updateLock(dt, input, swallowInput);
    } else if (launching_) {
        launchElapsed_ += dt;
        dirty_ = true;
        prevHeld_ = input.held;
    } else if (lockExitActive_ && lockExitBaseValid_) {
        // Ignore desktop input while the lock screen is visibly dissolving;
        // keep held buttons from becoming fresh presses when the exit ends.
        prevHeld_ = input.held;
        touchTapPending_ = false;
        touchDragging_ = false;
        touchScrollAccum_ = 0.0f;
        editTouchDrag_ = false;
        editTouchMoved_ = false;
        editTouchTapCandidate_ = false;
        desktopTouchPending_ = false;
        desktopTouchIndex_ = -1;
        desktopTouchHold_ = 0.0f;
        desktopSwipeTracking_ = false;
        desktopSwipeActive_ = false;
    } else if (!swallowInput) {
        handleInput(input, dt);
    }

    // updateLock() may unlock the screen this frame (button, tap, correct
    // password, setup cancel/finish). Capture the last presented lock frame and
    // start the exit animation over the destination screen.
    if (wasLockedBeforeUpdate && !locked_ && !lockExitActive_) {
        if (canvasHoldsLockFrame_ && hasRenderedFrame_) {
            copyCanvasBuffer(lockExitFrom_, canvas);
            lockExitDur_ = config_.animations ? (config_.reduceMotion ? 0.18f : 0.32f) : 0.0f;
            lockExitT_ = 0.0f;
            lockExitBaseValid_ = false;
            lockExitActive_ = lockExitDur_ > 0.004f;
            transActive_ = false;
            if (lockExitActive_) {
                LOG_INFO("app: lock exit start dur_ms=%.0f", lockExitDur_ * 1000.0f);
            }
        }
    }

    // Deferred full service poll after wake: run only once the first frame /
    // lock entry / lock exit is done so it cannot stall an animation.
    if (wakeRefreshPending_) {
        wakeRefreshDelay_ = std::max(0.0f, wakeRefreshDelay_ - dt);
        const bool idleForRefresh =
            !transActive_ && !lockExitActive_ && !launching_ && (!locked_ || lockAnim_ >= 1.0f);
        if (wakeRefreshDelay_ <= 0.0f && idleForRefresh) {
            wakeRefreshPending_ = false;
            refreshSystem(true);
        }
    }

    trackCardGeometry();
    // Slow only glow-driven redraws after inactivity. Background work and
    // incidental dirty frames (clock, icons, parallax) are not user input.
    {
        bool glowVisible = false;
        if (config_.animations && !locked_ && overlay_ == Overlay::None && !transActive_ && !lockExitActive_ && !launching_) {
            if (screen_ == Screen::Desktop && !editMode_ && !config_.desktops.empty()) {
                const int di = std::clamp(config_.activeDesktop, 0, static_cast<int>(config_.desktops.size()) - 1);
                const Desktop &d = config_.desktops[static_cast<size_t>(di)];
                const int cnt = static_cast<int>(d.cards.size());
                glowVisible = deskFocusIndex_ >= 0 && deskFocusIndex_ < cnt;
                const std::string suspendedId = platform_.suspendedHomeAppId();
                if (!suspendedId.empty()) {
                    for (const Card &card : d.cards) {
                        if (card.itemId == suspendedId) {
                            glowVisible = true;
                            break;
                        }
                    }
                }
            } else if (screen_ == Screen::Library) {
                glowVisible = !libSelectedId_.empty();
            }
        }
        const bool resetGlow = userInput || !glowVisible || locked_ || wokeThisFrame ||
                               (lifecycleEvents & LifecycleFocusGained) != 0;
        if (idleGlow_.update(dt, resetGlow)) selectionGlowTimer_ = 0.0f;
        if (glowVisible) {
            selectionGlowTimer_ -= dt;
            if (selectionGlowTimer_ <= 0.0f) {
                selectionGlowTimer_ = idleGlow_.interval(config_.reduceMotion);
                dirty_ = true;
            }
        } else {
            selectionGlowTimer_ = 0.0f;
        }
    }
    const bool stateChanged = detectStateChanges();
    const bool startAnim = stateChanged && hasRenderedFrame_ && config_.animations && pendingTransDur_ > 0.004f &&
                           !lockExitActive_;
    if (startAnim) copyCanvasBuffer(transOld_, canvas);

    const bool lockExitAdvance = lockExitActive_ && lockExitBaseValid_;
    const bool needsRender = (dirty_ || stateChanged) && !lockExitAdvance;
    bool redrawn = needsRender;
    bool pageStartedThisFrame = false;
    if (needsRender) {
        if (!firstRenderLogged) {
            firstRenderLogged = true;
            LOG_INFO("app: first render begin screen=%d overlay=%d", static_cast<int>(screen_),
                     static_cast<int>(overlay_));
        }
        hits_.clear();
        render(canvas);
        hasRenderedFrame_ = true;
        if (startAnim) {
            copyCanvasBuffer(transNew_, canvas);
            transKind_ = pendingTransKind_;
            transDir_ = pendingTransDir_;
            transDur_ = pendingTransDur_;
            transT_ = 0.0f;
            transActive_ = true;
            pageStartedThisFrame =
                (transKind_ == TransitionKind::Slide || transKind_ == TransitionKind::SlideFade) &&
                screen_ == Screen::Desktop && overlay_ == Overlay::None;
        } else if (lockExitActive_ && !lockExitBaseValid_) {
            copyCanvasBuffer(lockExitTo_, canvas);
            lockExitBaseValid_ = true;
        } else if (transActive_ && !stateChanged) {
            copyCanvasBuffer(transNew_, canvas);
        } else if (stateChanged) {
            transActive_ = false;
        }
        dirty_ = false;
        if (!firstRenderDone) {
            firstRenderDone = true;
            LOG_INFO("app: first render done");
        }
    }
    if (transActive_) {
        transT_ += dt / std::max(0.001f, transDur_);
        if (transT_ >= 1.0f) {
            transT_ = 1.0f;
            transActive_ = false;
            copyCanvasBuffer(canvas, transNew_);
        } else {
            compositeTransition(canvas, transT_);
        }
        redrawn = true;
    }
    if (lockExitActive_) {
        if (!lockExitBaseValid_) {
            // Defensive: the destination was not rendered yet (should not happen
            // on normal unlock frames); drop the animation and let the next
            // dirty frame draw the destination cleanly instead of animating
            // lock -> lock.
            lockExitActive_ = false;
            lockExitBaseValid_ = false;
            lockExitT_ = 0.0f;
            transActive_ = false;
            dirty_ = true;
            redrawn = true;
        } else {
            lockExitT_ += dt / std::max(0.001f, lockExitDur_);
            if (lockExitT_ >= 1.0f) {
                lockExitT_ = 1.0f;
                lockExitActive_ = false;
                lockExitBaseValid_ = false;
                copyCanvasBuffer(canvas, lockExitTo_);
                dirty_ = true;
                LOG_INFO("app: lock exit done");
            } else {
                compositeLockExit(canvas);
            }
            redrawn = true;
        }
    }

    if (configSavePending_) {
        configSaveTimer_ -= dt;
        if (configSaveTimer_ <= 0.0f && !redrawn && !transActive_ && !focusAnimActive_ && !launching_ && !scan_.active) {
            flushConfigSave();
        }
    }

    // Wait long enough for the fade into the Launching overlay (max ~0.12 s)
    // to finish so the last buffer presented before the foreground handoff is
    // the complete dark launch screen, never a half-faded desktop frame.
    if (launching_ && launchElapsed_ >= 0.18f) executeLaunch();

    // Frame-work telemetry for diagnostics (excludes the 60 Hz sleep in main).
    const float workMs =
        static_cast<float>(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - workStart).count());
    if (frameSamples_.empty()) frameSamples_.assign(120, 0.0f);
    frameSamples_[frameSampleCursor_] = workMs;
    frameSampleCursor_ = (frameSampleCursor_ + 1) % frameSamples_.size();
    ++totalFrames_;
    if (workMs > 20.0f) ++slowFrames_;
    float sum = 0.0f, mx = 0.0f;
    for (float v : frameSamples_) {
        sum += v;
        if (v > mx) mx = v;
    }
    frameWorkAvgMs_ = sum / static_cast<float>(frameSamples_.size());
    frameWorkMaxMs_ = mx;
    float sorted[120];
    const size_t n = std::min<size_t>(frameSamples_.size(), 120u);
    for (size_t i = 0; i < n; ++i) sorted[i] = frameSamples_[i];
    std::sort(sorted, sorted + n);
    frameWorkP95Ms_ = n ? sorted[static_cast<size_t>(static_cast<float>(n - 1) * 0.95f)] : 0.0f;
    if (pageStartedThisFrame) {
        LOG_INFO("app: page start kind=%s dir=%d dur_ms=%.0f work_ms=%.1f scene_hit=%d bg_hit=%d scene_ms=%.1f bg_ms=%.1f",
                 transKind_ == TransitionKind::SlideFade ? "slidefade" : "slide", transDir_, transDur_ * 1000.0f, workMs,
                 int(pageSceneHit_), int(pageBgHit_), pageSceneMs_, pageBgMs_);
    }
    if (wokeThisFrame) {
        LOG_INFO("app: wake first_frame work_ms=%.1f lock=%d", workMs, locked_ ? 1 : 0);
    }
    return redrawn;
}

// ---------------------------------------------------------------------------
// Launching
// ---------------------------------------------------------------------------

void App::requestLaunch(const std::string &itemId) {
    LibraryItem *it = item(itemId);
    if (!it) {
        showError(tr("Не удалось запустить", "Could not launch"),
                  tr("Объект не найден в библиотеке. Обновите библиотеку.",
                     "The item is missing from the library. Refresh the library."));
        return;
    }
    if (it->pending) {
        showError(tr("Подождите", "Please wait"),
                  tr("Идёт проверка библиотеки. Попробуйте запустить чуть позже.",
                     "The library is still being checked. Try again in a moment."));
        return;
    }
    if (!it->available) {
        std::string reason = it->unavailableReason.empty()
                                 ? std::string(tr("Объект недоступен.", "The item is unavailable."))
                                 : it->unavailableReason;
        showError(tr("Не удалось запустить", "Could not launch"), reason);
        return;
    }
    if (it->type == ObjType::Widget) return;
    if (it->type == ObjType::Homebrew) {
        std::string path = startsWith(it->id, "hb:") ? it->id.substr(3) : std::string();
        if (!isValidHomebrewPath(path)) {
            showError(tr("Не удалось запустить", "Could not launch"),
                      tr("Некорректный путь к Homebrew. Запуск разрешён только из sdmc:/switch.",
                         "Invalid homebrew path. Only files inside sdmc:/switch can be launched."));
            return;
        }
    }
    // Starting another game from the DeskNX HOME menu replaces the suspended
    // application. Ask first, like the stock HOME menu does, and name the app
    // that will be closed. Launching the same game resumes it without closing.
    const std::string suspendedId = platform_.suspendedHomeAppId();
    if (it->type == ObjType::Game && !suspendedId.empty() && suspendedId != it->id) {
        const std::string runningTitle = titleForItemId(suspendedId);
        ConfirmState cs;
        cs.title = tr("Закрыть запущенную игру?", "Close the running game?");
        if (ru())
            cs.message = "Запуск этой игры закроет " + runningTitle + ". Запустить?";
        else
            cs.message = "Launching this game will close " + runningTitle + ". Launch anyway?";
        cs.confirmLabel = tr("Запустить", "Launch");
        cs.cancelLabel = tr("Отмена", "Cancel");
        cs.action = ConfirmAction::LaunchClosingSuspended;
        cs.payloadId = it->id;
        cs.destructive = true;
        cs.showCancel = true;
        cs.focus = 1;
        cs.returnTo = Overlay::None;
        openConfirm(cs);
        return;
    }
    startLaunchPrepared(it->id);
}

void App::startLaunchPrepared(const std::string &itemId) {
    LibraryItem *it = item(itemId);
    if (!it) {
        showError(tr("Не удалось запустить", "Could not launch"),
                  tr("Объект не найден в библиотеке. Обновите библиотеку.",
                     "The item is missing from the library. Refresh the library."));
        return;
    }
    launchId_ = it->id;
    launchTitle_ = displayTitle(*it);
    launchType_ = it->type;
    launching_ = true;
    launchPending_ = true;
    launchElapsed_ = 0.0f;
    overlay_ = Overlay::Launching;
    toast_.active = false;
    dirty_ = true;
}

std::string App::titleForItemId(const std::string &itemId) const {
    auto iit = items_.find(itemId);
    if (iit != items_.end()) {
        const std::string t = displayTitle(iit->second);
        if (!t.empty()) return sanitizeUtf8(t, 80, true);
    }
    auto sit = config_.items.find(itemId);
    if (sit != config_.items.end() && !sit->second.customTitle.empty())
        return sanitizeUtf8(sit->second.customTitle, 80, true);
    for (const Desktop &d : config_.desktops) {
        for (const Card &c : d.cards) {
            if (c.itemId != itemId) continue;
            const std::string snap = sanitizeUtf8(c.snapshotTitle, 80, true);
            if (!snap.empty()) return snap;
        }
    }
    return tr("запущенное приложение", "the running application");
}

void App::updateLaunch(float dt) { (void)dt; }

void App::executeLaunch() {
    if (!launching_) return;
    LOG_INFO("launch: executing id=%s type=%d", launchId_.c_str(), static_cast<int>(launchType_));
    LaunchOutcome out;
    if (launchType_ == ObjType::Homebrew) {
        std::string path = startsWith(launchId_, "hb:") ? launchId_.substr(3) : std::string();
        if (!isValidHomebrewPath(path)) {
            out.ok = false;
            out.error = tr("Некорректный путь к Homebrew.", "Invalid homebrew path.");
        } else {
            out = platform_.launchHomebrew(path);
        }
    } else {
        out = platform_.launchGameAs(launchId_, config_.selectedProfileUid);
    }

    if (!out.ok) {
        LOG_ERROR("launch: failed: %s", out.error.c_str());
        launching_ = false;
        launchPending_ = false;
        overlay_ = Overlay::None;
        std::string msg = out.error.empty() ? std::string(tr("Система отклонила запуск.", "The system rejected the launch."))
                                            : out.error;
        showError(tr("Не удалось запустить", "Could not launch"), msg);
        return;
    }

    LOG_INFO("launch: accepted id=%s", launchId_.c_str());
    uint64_t ts = platform_.unixTime();
    if (ts > 0) config_.items[launchId_].lastPlayed = ts;
    launching_ = false;
    launchPending_ = false;
    overlay_ = Overlay::None;
    saveConfig();
    flushConfigSave();
    rebuildVisible();
    ensureSelectionVisible();
    dirty_ = true;
    if (platform_.exitRequested()) {
        // NRO loader chain-load armed (envSetNextLoad) or an accepted system launch
        // request: exit so the requested title can start. The HOME-menu host keeps
        // running and waits in its background loop instead.
        quitRequested_ = true;
    } else if (platform_.isSimulated()) {
        showToast((ru() ? "Запуск (симуляция): " : "Launch (simulated): ") + launchTitle_, 0);
    }
}
