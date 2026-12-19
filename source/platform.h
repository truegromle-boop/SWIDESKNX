#pragma once

#include "gfx.h"
#include "serial_check.h"

#include <cstdint>
#include <string>
#include <vector>

namespace Btn {
constexpr uint32_t Up = 1u << 0;
constexpr uint32_t Down = 1u << 1;
constexpr uint32_t Left = 1u << 2;
constexpr uint32_t Right = 1u << 3;
constexpr uint32_t Confirm = 1u << 4;  // A
constexpr uint32_t Back = 1u << 5;     // B
constexpr uint32_t Context = 1u << 6;  // X
constexpr uint32_t Favorite = 1u << 7; // Y
constexpr uint32_t Prev = 1u << 8;     // L
constexpr uint32_t Next = 1u << 9;     // R
constexpr uint32_t Edit = 1u << 10;    // ZL
constexpr uint32_t Rescan = 1u << 11;  // ZR
constexpr uint32_t Plus = 1u << 12;    // +
constexpr uint32_t Minus = 1u << 13;   // -
constexpr uint32_t Tools = 1u << 14;   // L3 / R3 stick click
// HOME button/applet request and other controller buttons (SL/SR, extra
// controller-specific buttons). UI navigation does not use these bits; the
// lock screen counts them as "any button" for passwordless unlock.
constexpr uint32_t Home = 1u << 15;
constexpr uint32_t Extra = 1u << 16;
constexpr uint32_t NavMask = Up | Down | Left | Right;
} // namespace Btn

struct DateTime {
    int year = 0, month = 0, day = 0, hour = 0, minute = 0, second = 0, wday = 0;
    bool valid = false;
};

struct RawInput {
    uint32_t held = 0; // bits from namespace Btn
    bool touchDown = false;
    bool touchUp = false;
    bool touchHeld = false; // finger is still on the screen
    float touchX = 0.0f, touchY = 0.0f;
    float touchDX = 0.0f, touchDY = 0.0f; // movement since the previous frame while touchHeld
};

// Raw accelerometer sample (gravity + motion, in g) used for the optional
// wallpaper parallax. Not every platform/session provides a sensor.
struct MotionSample {
    bool valid = false;
    float ax = 0.0f, ay = 0.0f, az = 0.0f;
};

// NRO asset metadata read directly from the file header (name/author/version/icon).
struct DiscoveredGame {
    std::string id;      // game:<16 hex>
    std::string title;
    std::string author;
    std::string version;
    uint64_t size = 0;
    bool sizeKnown = false;
};

struct DiscoveredHomebrew {
    std::string path; // sdmc:/switch/...nro
    std::string title;
    std::string author;
    std::string version;
    uint64_t size = 0;
    bool sizeKnown = false;
    bool hasIcon = false;
};

struct JoyConPower {
    bool connected = false;
    int batteryLevel = -1; // Horizon reports 0..4, not an exact percent.
    bool charging = false;
};

struct ControllerPower {
    std::string name;
    int batteryLevel = -1; // 0..4
    bool charging = false;
};

// Read-only view of the active network profile's DNS configuration (nifm:u).
// Used by the network/DNS help overlay and diagnostics; DeskNX never writes it.
struct DnsSettingsInfo {
    bool known = false;
    bool automatic = true;
    std::string profileName;
    std::string primary;
    std::string secondary;
};

struct SystemInfo {
    bool batteryKnown = false;
    int batteryPercent = 0;
    bool charging = false;
    JoyConPower joyconLeft;
    JoyConPower joyconRight;
    std::vector<ControllerPower> controllerPower;

    bool netKnown = false;
    bool netConnected = false;
    bool wirelessEnabled = false;
    int wifiStrength = 0; // 0..3 when known
    int netType = 0;      // 0 unknown, 1 Wi-Fi, 2 Ethernet
    std::string ip;

    bool memoryKnown = false;
    uint64_t memUsed = 0, memTotal = 0;

    bool storageKnown = false;
    uint64_t sdFree = 0, sdTotal = 0;

    bool controllersKnown = false;
    int controllerCount = 0;
    std::string controllerNames;

    // Bluetooth adapter state / controllers currently linked over Bluetooth.
    bool btKnown = false;
    bool btEnabled = false;
    bool btControllersKnown = false;
    int btControllerCount = 0;

    bool firmwareKnown = false;
    std::string firmware;
    bool nicknameKnown = false;
    std::string nickname;

    // Console serial number check (PRODINFO/cal0 blanking detection).
    desknx::serial::Status serialStatus = desknx::serial::Status::Unknown;
    std::string serialDisplay; // masked serial or placeholder, never full serial

    bool atmosphere = false;
    bool fullApplication = false; // false in applet (album) mode

    DnsSettingsInfo dns; // read-only active-profile DNS (nifm:u); may stay unknown
};

enum class ScanStepStatus {
    Working, // step completed, nothing produced yet
    Item,    // out contains a discovered item
    Done,    // scan finished, no more items
    Error,   // scan failed; error contains a message
};

// Platform lifecycle transitions observed between frames (bitmask returned by
// Platform::pollLifecycle). The app uses them to recentre motion, refresh
// system info and drop stale held input after sleep/HOME or dock changes.
enum LifecycleEvent : uint32_t {
    LifecycleFocusLost = 1u << 0,
    LifecycleFocusGained = 1u << 1,
    LifecycleHandheld = 1u << 2,
    LifecycleDocked = 1u << 3,
    LifecyclePerformanceChanged = 1u << 4,
    LifecycleWake = 1u << 5,
    LifecycleAlbumFailed = 1u << 6,
};

// Result of trying to open a stock Switch system screen. On retail Switch 1
// System Settings and System Update are built into qlaunch and cannot be
// launched as separate applets; DeskNX reports the real limitation instead of
// pretending they opened.
enum class StockAppletResult : uint8_t {
    Opened,               // request accepted by the running stock qlaunch/applet
    HomeMenuHost,         // DeskNX is the HOME menu; stock launcher is not running
    RequiresAppletMode,   // title-override (Application) cannot push SAMS requests
    Unavailable,          // service refused or not present
};

// Status of the Homebrew Menu integration: Atmosphère's hbloader chain-loads
// /hbmenu.nro for title override (hold R while starting a game), so copying
// DeskNX there makes it the menu opened by that shortcut. This does not and
// cannot replace the system HOME menu (qlaunch) from an NRO.
struct HomebrewMenuState {
    bool supported = false;
    bool targetPresent = false;    // sdmc:/hbmenu.nro exists
    bool sourceAvailable = false;  // a DeskNX NRO copy was found to install from
    bool installed = false;        // hbmenu.nro is DeskNX
    bool upToDate = false;         // hbmenu.nro matches the source DeskNX NRO
    bool backupAvailable = false;  // sdmc:/hbmenu.nro.bak exists
    std::string sourcePath;
};

// Status of the optional HOME-menu (qlaunch) replacement: DeskNX can be
// installed as the ExeFS override at atmosphere/contents/0100000000001000.
// This is an optional package (desknx_qlaunch.nsp) and requires Atmosphère's
// hbl.nsp for applet-mode Homebrew launches. Recovery: delete the override.
struct HomeMenuState {
    bool supported = false;
    bool targetPresent = false;   // atmosphere/contents/0100000000001000/exefs.nsp exists
    bool sourceAvailable = false; // desknx_qlaunch.nsp found on the SD card
    bool installed = false;       // qlaunch override exefs.nsp is DeskNX
    bool upToDate = false;        // installed override matches the source NSP
    bool hblReady = false;        // fonts/hbmenu loader/hbl-applet helper files present
    std::string sourcePath;
};

struct LaunchOutcome {
    bool ok = false;
    std::string error;
};

struct ConsoleProfile {
    std::string uid;      // 32 hex characters (AccountUid u64 pair)
    std::string nickname;
    Image avatar;         // optional profile JPEG decoded to RGBA
    bool avatarValid = false;
};

// Nintendo Switch Album screenshot usable as a desktop wallpaper.
struct AlbumScreenshot {
    std::string path; // full path, e.g. sdmc:/Nintendo/Album/2026-12/20261216-1842.jpg
    std::string name; // file name without extension
};

// User-supplied interface font (TTF file dropped into DeskNX/fonts on SD).
struct CustomFont {
    std::string id;   // file name, stored in config (e.g. Roboto-Regular.ttf)
    std::string name; // display name without extension
    std::string path; // full path used to load the file
};

// SteamGridDB artwork picker support.
struct SgdbMatch {
    uint64_t id = 0;
    std::string name;
    float matchScore = 0.0f;
};

struct SgdbAsset {
    uint64_t id = 0;
    std::string url;
    std::string thumb;
    std::string mime;
    int width = 0;
    int height = 0;
    int score = 0;
};

enum class SgdbPhase : uint8_t {
    Idle,
    Searching,
    MatchesReady,
    LoadingAssets,
    AssetsReady,
    LoadingPreview,
    PreviewReady,
    Applying,
    Applied,
    Error,
};

struct SgdbSnapshot {
    SgdbPhase phase = SgdbPhase::Idle;
    int request = 0; // 1 search, 2 assets, 3 preview, 4 apply
    int kind = 0;    // 0 grids (covers), 1 heroes (backgrounds)
    int assetIndex = -1;
    int previewToken = 0;
    uint64_t revision = 0;
    std::string error;
    // Stable machine-readable error code for UI localization. Empty on success.
    // Examples: cancelled, key_rejected, response_too_large, timeout, http_500,
    // network, parse, image_too_large, image_invalid, save_failed.
    std::string errorCode;
    std::string previewPath;
    std::vector<SgdbMatch> matches;
    std::vector<SgdbAsset> assets;
};

// GitHub release updater state (asynchronous; the Switch backend downloads on
// a background worker and publishes progress/results through updatePoll()).
enum class UpdatePhase : uint8_t {
    Idle,
    Checking,
    UpToDate,
    Available,
    Downloading,
    Installing,
    Done,
    Error,
};

struct UpdateSnapshot {
    UpdatePhase phase = UpdatePhase::Idle;
    std::string currentVersion;
    std::string latestVersion;
    std::string releaseUrl;
    std::string notes;
    std::string error;
    // Machine-readable codes: cancelled, network, timeout, rate_limited,
    // http_error, parse, unsupported_url, too_large, download_failed,
    // size_mismatch, digest_mismatch, invalid_nro, invalid_nsp, write_failed,
    // worker_start_failed, unsupported.
    std::string errorCode;
    uint64_t downloaded = 0;
    uint64_t total = 0;
    uint64_t speedBps = 0; // smoothed current-asset transfer speed while Downloading
    uint64_t revision = 0;
    bool hasNro = false;
    bool hasNsp = false;
    bool updateAvailable = false; // newer release known (stays true after install failure)
    bool updatedNro = false;
    bool updatedNsp = false;
    bool updatedHbmenu = false;
    bool updatedQlaunch = false;
};

struct CacheCategory {
    std::string id;   // icons, thumbs, previews, metadata, covers
    std::string label;
    uint64_t bytes = 0;
    size_t files = 0;
};

class Platform {
public:
    virtual ~Platform() = default;

    virtual bool init() = 0;
    virtual void shutdown() = 0;

    virtual bool loadResource(const std::string &path, std::vector<uint8_t> &out) = 0;
    virtual std::string defaultLanguage() = 0; // "ru" or "en"

    virtual bool getDateTime(DateTime &out) = 0;
    virtual uint64_t unixTime() = 0;
    virtual void setLanguage(const std::string &lang) { (void)lang; }
    virtual SystemInfo querySystemInfo(bool full) = 0;
    virtual RawInput pollInput() = 0;
    // Bitmask of LifecycleEvent transitions since the previous call (0 if none).
    virtual uint32_t pollLifecycle() { return 0; }
    virtual bool readMotion(MotionSample &out) {
        (void)out;
        return false;
    }

    // Homebrew Menu (hbmenu) integration. The Switch backend copies the DeskNX
    // NRO to sdmc:/hbmenu.nro (backing up the previous file) and restores it.
    virtual HomebrewMenuState queryHomebrewMenuState() { return HomebrewMenuState{}; }
    virtual bool installHomebrewMenu(std::string &error) {
        (void)error;
        return false;
    }
    virtual bool restoreHomebrewMenu(std::string &error) {
        (void)error;
        return false;
    }

    // HOME-menu (qlaunch) replacement package.
    virtual HomeMenuState queryHomeMenuState() { return HomeMenuState{}; }
    virtual bool installHomeMenu(std::string &error) {
        (void)error;
        return false;
    }
    virtual bool restoreHomeMenu(std::string &error) {
        (void)error;
        return false;
    }
    // True when DeskNX is running as the system HOME menu (qlaunch).
    virtual bool isHomeMenuHost() const { return false; }
    // Optional extra page layers are disabled unless heap headroom is known.
    virtual bool canCachePages(size_t) const { return false; }
    // Library id (game:<hex>) of an installed application suspended in the
    // background while the HOME menu is visible, or empty.
    virtual std::string suspendedHomeAppId() const { return ""; }
    // Close an application suspended behind the HOME menu. expectedId is the
    // library id observed when the user asked (empty accepts any current app).
    virtual bool closeSuspendedHomeApp(const std::string &expectedId, std::string &error) {
        (void)expectedId;
        (void)error;
        return false;
    }
    // qlaunch host loop hooks used by the NSO entry point.
    virtual void menuHostPoll() {}
    virtual bool menuHostShouldRender() const { return true; }
    virtual void menuHostWaitBackground() {}

    // Persistent config primitives. saveConfigFile must be atomic (tmp + fsync + rename) and rotate .bak.
    virtual bool loadConfigFile(std::string &out, bool backup) = 0;
    virtual bool saveConfigFile(const std::string &data, bool rotateBackup) = 0;
    virtual void quarantineCorruptConfig() = 0;

    // Incremental library discovery. begin() prepares a scan (lists installed
    // titles / opens caches); next() performs a small bounded step and either
    // produces one item, reports Working, Done or Error. Persistent metadata
    // caches are bypassed when forceRefresh is true.
    virtual bool scanGamesBegin(bool forceRefresh, std::string &error) = 0;
    virtual ScanStepStatus scanGamesNext(DiscoveredGame &out, std::string &error) = 0;
    virtual bool scanHomebrewBegin(bool forceRefresh, std::string &error) = 0;
    virtual ScanStepStatus scanHomebrewNext(DiscoveredHomebrew &out, std::string &error) = 0;
    virtual bool loadGameIcon(const std::string &gameId, Image &out) = 0;
    virtual bool loadHomebrewIcon(const std::string &path, Image &out) = 0;

    // SteamGridDB artwork (asynchronous; the Switch backend runs network jobs
    // on a low-priority worker and publishes results through sgdbPoll()).
    virtual void sgdbSearch(const std::string &apiKey, const std::string &title) {
        (void)apiKey;
        (void)title;
    }
    virtual void sgdbLoadAssets(const std::string &apiKey, uint64_t gameId, int kind) {
        (void)apiKey;
        (void)gameId;
        (void)kind;
    }
    // Permanently remove a library entry from storage: an installed game
    // (uninstall application) or a homebrew .nro file on the SD card.
    virtual bool deleteInstalledApplication(const std::string &gameId, std::string &error) {
        (void)gameId;
        error = "Unsupported";
        return false;
    }
    virtual bool deleteHomebrewFile(const std::string &path, std::string &error) {
        (void)path;
        error = "Unsupported";
        return false;
    }
    virtual void sgdbLoadPreview(int assetIndex) { (void)assetIndex; }
    virtual void sgdbApply(const std::string &itemId, int assetIndex) {
        (void)itemId;
        (void)assetIndex;
    }
    // Request cooperative cancellation of the current network job (non-blocking;
    // the backend joins the worker before shutdown or starting a superseding job).
    virtual void sgdbCancel() {}
    virtual SgdbSnapshot sgdbPoll() { return SgdbSnapshot{}; }
    // GitHub release updates (asynchronous; updateCheck/updateInstall start a
    // background job, updateCancel is non-blocking, updatePoll returns the
    // latest state/progress).
    virtual void updateCheck() {}
    virtual void updateInstall() {}
    virtual void updateCancel() {}
    virtual UpdateSnapshot updatePoll() { return UpdateSnapshot{}; }
    // Cache inventory / cleanup (harness and Switch backends).
    virtual std::vector<CacheCategory> queryCacheStats() { return {}; }
    virtual bool clearCache(const std::string &category) {
        (void)category;
        return false;
    }
    virtual int loadBootAttempt() { return 0; }
    virtual void saveBootAttempt(int) {}
    virtual void markBootHealthy() {}
    virtual void quarantineConfigAsCrash() {}
    virtual bool saveDiagnosticsReport(const std::string &) { return false; }
    virtual bool loadImageFile(const std::string &path, Image &out) {
        (void)path;
        (void)out;
        return false;
    }
    // Gallery (Nintendo Switch Album) screenshots for desktop wallpapers.
    // listAlbumScreenshots returns entries newest first; loadAlbumScreenshot
    // decodes a JPEG and scales it down to maxWidth (preserving aspect ratio).
    virtual std::vector<AlbumScreenshot> listAlbumScreenshots() { return {}; }
    virtual bool loadAlbumScreenshot(const std::string &path, int maxWidth, Image &out) {
        (void)path;
        (void)maxWidth;
        (void)out;
        return false;
    }
    // Custom interface fonts (TTF files placed in DeskNX/fonts on the SD card).
    virtual std::vector<CustomFont> listCustomFonts() { return {}; }
    virtual bool loadFontFile(const std::string &path, std::vector<uint8_t> &out) {
        (void)path;
        (void)out;
        return false;
    }
    virtual void sgdbClearCover(const std::string &itemId) { (void)itemId; }

    // Modal keyboard. Returns edited text; canceled=true when the user backed out.
    virtual std::string openKeyboard(const std::string &title, const std::string &initial, int maxLen,
                                     bool &canceled) = 0;

    // Launching. Both must be called after the launching frame has been presented.
    virtual LaunchOutcome launchGame(const std::string &gameId) = 0;
    virtual LaunchOutcome launchGameAs(const std::string &gameId, const std::string &profileUid) {
        (void)profileUid;
        return launchGame(gameId);
    }
    virtual LaunchOutcome launchHomebrew(const std::string &path) = 0;

    // Console account profiles and system applets.
    virtual std::vector<ConsoleProfile> listProfiles() { return {}; }
    virtual std::string defaultProfileUid() { return ""; }
    // Whether the selected profile is actually applied when launching a game in the current mode.
    virtual bool profileSelectionApplies() const { return true; }
    virtual bool openGallery() { return false; }
    virtual bool openControllersMenu() { return false; }
    // Stock Switch system processes/library applets.
    virtual StockAppletResult openSystemSettings() { return StockAppletResult::Unavailable; }
    virtual StockAppletResult openSystemUpdate() { return StockAppletResult::Unavailable; }
    virtual StockAppletResult openStockHomeMenu() { return StockAppletResult::Unavailable; }
    virtual bool openMiiEditor() { return false; }
    virtual bool openUserProfile(const std::string &profileUid) {
        (void)profileUid;
        return false;
    }
    // System power requests. Return true when the system accepted the request.
    virtual bool requestReboot() { return false; }
    virtual bool requestShutdown() { return false; }
    virtual bool requestSleep() { return false; }

    virtual bool isSimulated() const { return false; }
    virtual bool exitRequested() const { return false; } // e.g. a successful game launch on Switch
    virtual void logLine(const std::string &) {}
};

// NRO entry helper (Switch builds): when DeskNX is installed as hbmenu.nro and
// hbloader starts it for the HOME-menu Homebrew handoff, chain-load the NRO
// requested in sdmc:/switch/DeskNX/qlaunch_next.txt and exit when it finishes.
// Returns true when main() must exit without starting the UI.
bool desknxQlaunchLoaderHandoff();
