#pragma once

// Host (PC) implementation of Platform used only by the developer preview
// harness. All library entries and system values here are simulated fixtures.

#include "../source/platform.h"

#include <deque>
#include <string>
#include <vector>

class HostPlatform : public Platform {
public:
    HostPlatform(std::string resourceDir, std::string cfgDir);

    bool init() override;
    void shutdown() override {}

    bool loadResource(const std::string &path, std::vector<uint8_t> &out) override;
    std::string defaultLanguage() override { return "ru"; }
    bool getDateTime(DateTime &out) override;
    uint64_t unixTime() override { return 1797435727ULL; } // 2026-12-16 15:42:07 UTC
    void setLanguage(const std::string &lang) override { lang_ = lang; }
    SystemInfo querySystemInfo(bool full) override;
    RawInput pollInput() override { return RawInput{}; }
    uint32_t pollLifecycle() override {
        const uint32_t ev = lifecycleQueue;
        lifecycleQueue = 0;
        return ev;
    }
    bool readMotion(MotionSample &out) override {
        if (!motionValid) {
            out = MotionSample{};
            return false;
        }
        out.valid = true;
        out.ax = motionAx;
        out.ay = motionAy;
        out.az = motionAz;
        return true;
    }

    bool loadConfigFile(std::string &out, bool backup) override;
    bool saveConfigFile(const std::string &data, bool rotateBackup) override;
    void quarantineCorruptConfig() override;
    void quarantineConfigAsCrash() override;
    int loadBootAttempt() override;
    void saveBootAttempt(int attempts) override;
    void markBootHealthy() override;
    bool saveDiagnosticsReport(const std::string &text) override;
    std::vector<CacheCategory> queryCacheStats() override;
    bool clearCache(const std::string &category) override;

    bool scanGamesBegin(bool forceRefresh, std::string &error) override;
    ScanStepStatus scanGamesNext(DiscoveredGame &out, std::string &error) override;
    bool scanHomebrewBegin(bool forceRefresh, std::string &error) override;
    ScanStepStatus scanHomebrewNext(DiscoveredHomebrew &out, std::string &error) override;
    bool loadGameIcon(const std::string &gameId, Image &out) override;
    bool loadHomebrewIcon(const std::string &path, Image &out) override;
    std::vector<AlbumScreenshot> listAlbumScreenshots() override;
    bool loadAlbumScreenshot(const std::string &path, int maxWidth, Image &out) override;
    std::vector<CustomFont> listCustomFonts() override;
    bool loadFontFile(const std::string &path, std::vector<uint8_t> &out) override;

    std::string openKeyboard(const std::string &title, const std::string &initial, int maxLen,
                             bool &canceled) override;

    LaunchOutcome launchGame(const std::string &gameId) override;
    LaunchOutcome launchGameAs(const std::string &gameId, const std::string &profileUid) override;
    LaunchOutcome launchHomebrew(const std::string &path) override;
    bool deleteInstalledApplication(const std::string &gameId, std::string &error) override;
    bool deleteHomebrewFile(const std::string &path, std::string &error) override;
    HomebrewMenuState queryHomebrewMenuState() override;
    bool installHomebrewMenu(std::string &error) override;
    bool restoreHomebrewMenu(std::string &error) override;
    HomeMenuState queryHomeMenuState() override;
    bool installHomeMenu(std::string &error) override;
    bool restoreHomeMenu(std::string &error) override;
    bool isHomeMenuHost() const override { return homeMenuHostMode; }
    bool canCachePages(size_t) const override { return pageCacheAllowed; }
    bool pageCacheAllowed = true;
    bool exitRequested() const override { return homebrewExitArmed; }
    std::string suspendedHomeAppId() const override { return suspendedHomeApp; }
    bool closeSuspendedHomeApp(const std::string &expectedId, std::string &error) override;
    std::vector<ConsoleProfile> listProfiles() override;
    std::string defaultProfileUid() override;
    bool profileSelectionApplies() const override { return profileApplies_; }
    bool openGallery() override;
    bool openControllersMenu() override;
    StockAppletResult openSystemSettings() override;
    StockAppletResult openSystemUpdate() override;
    StockAppletResult openStockHomeMenu() override;
    bool openMiiEditor() override;
    bool openUserProfile(const std::string &profileUid) override;
    bool requestReboot() override;
    bool requestShutdown() override;
    bool requestSleep() override;
    void updateCheck() override;
    void updateInstall() override;
    void updateCancel() override;
    UpdateSnapshot updatePoll() override;
    // Progress-only change without touching revision/phase: lets the host test
    // verify the 20 Hz overlay throttle and immediate significant updates.
    void advanceUpdateDownload(uint64_t downloaded, uint64_t speedBps) {
        if (updateSnap_.phase == UpdatePhase::Downloading) {
            updateSnap_.downloaded = downloaded;
            updateSnap_.speedBps = speedBps;
        }
    }

    bool isSimulated() const override { return true; }
    void logLine(const std::string &line) override;

    // Test hooks.
    void setUnknownInfo(bool u) { unknownInfo_ = u; }
    void setProfileApplies(bool v) { profileApplies_ = v; }
    void queueKeyboard(const std::string &s) { kbQueue_.push_back(s); }
    bool scanGamesOk = true;
    bool scanHomebrewOk = true;
    // Optional synthetic accelerometer tilt for host parallax tests.
    bool motionValid = false;
    float motionAx = 0.0f, motionAy = -1.0f, motionAz = 0.0f;
    std::vector<DiscoveredGame> fakeGames;
    std::vector<DiscoveredHomebrew> fakeHb;
    std::vector<std::string> launchLog;
    std::vector<std::string> menuLog;
    int systemInfoCalls = 0;
    // Lifecycle events returned once by the next pollLifecycle() call.
    uint32_t lifecycleQueue = 0;
    // Simulated Homebrew Menu (hbmenu.nro) installation state.
    bool hbmenuInstalled = false;
    bool hbmenuUpToDate = false;
    bool hbmenuTargetPresent = true;
    bool hbmenuBackupAvailable = true;
    bool hbmenuSourceAvailable = true;
    bool hbmenuInstallFails = false;
    int hbmenuInstallCalls = 0;
    int hbmenuRestoreCalls = 0;
    // Simulated HOME-menu (qlaunch) state and host mode.
    bool homeMenuSupported = true;
    bool homeMenuTargetPresent = false;
    bool homeMenuSourceAvailable = true;
    bool homeMenuInstalled = false;
    bool homeMenuUpToDate = false;
    bool homeMenuHblReady = true;
    bool homeMenuInstallFails = false;
    bool homeMenuRestoreFails = false;
    int homeMenuInstallCalls = 0;
    int homeMenuRestoreCalls = 0;
    bool homeMenuHostMode = false;
    bool homebrewExitArmed = false; // NRO loader chain-load armed after Homebrew launch
    std::string suspendedHomeApp;
    bool closeSuspendedFails = false;
    int closeSuspendedCalls = 0;
    int sleepCalls = 0;
    bool sleepSucceeds = true;
    // Simulated stock Switch system applets / SAMS requests.
    StockAppletResult stockSettingsResult = StockAppletResult::Opened;
    StockAppletResult stockUpdateResult = StockAppletResult::Opened;
    StockAppletResult stockHomeMenuResult = StockAppletResult::Opened;
    int openSystemSettingsCalls = 0;
    int openSystemUpdateCalls = 0;
    int openStockHomeMenuCalls = 0;
    int openMiiCalls = 0;
    int openUserProfileCalls = 0;
    std::string lastUserProfileUid;
    // Simulated read-only DNS profile (nifm:u) for the network/DNS help overlay.
    bool dnsKnown = true;
    bool dnsAutomatic = true;
    std::string dnsPrimary = "192.168.1.1";
    std::string dnsSecondary;
    std::string dnsProfileName = "Home Wi-Fi";
    // Simulated console serial (PRODINFO blanking check).
    std::string fakeSerial = "XAW10075273452";
    // Simulated GitHub updater.
    bool updateAvailable = true;
    std::string updateLatestVersion = "1.8.12";
    bool updateCheckFails = false;
    bool updateInstallFails = false;
    bool updateInstallSimulateDownloading = false; // leave a busy Downloading phase with speed
    bool updateAutoComplete = true; // false: updateCheck leaves a busy Checking phase
    int updateCheckCalls = 0;
    int updateInstallCalls = 0;
    int updateCancelCalls = 0;

private:
    std::string cfgPath(const char *file) const;
    bool makeCover(Image &out, const std::string &seed, bool homebrew) const;

    std::string resourceDir_;
    std::string cfgDir_;
    std::string lang_ = "ru";
    bool unknownInfo_ = false;
    bool profileApplies_ = true;
    std::deque<std::string> kbQueue_;
    std::deque<DiscoveredGame> scanGameQueue_;
    std::deque<DiscoveredHomebrew> scanHbQueue_;
    std::string scanGameError_;
    std::string scanHbError_;
    bool scanGameErrorState_ = false;
    bool scanHbErrorState_ = false;
    UpdateSnapshot updateSnap_;
    uint64_t updateRevision_ = 0;
};
