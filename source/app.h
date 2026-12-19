#pragma once

#include "gfx.h"
#include "icons.h"
#include "model.h"
#include "platform.h"
#include "text.h"
#include "theme.h"
#include "ui_layout.h"
#include "idle_glow.h"
#include "page_cache.h"

#include <map>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

enum class Screen { Desktop, Library, Settings };
enum class Overlay { None, Menu, Details, DesktopManager, Confirm, Error, Launching, SteamGrid, Profiles,
                     Tools, QuickSettings, AddWidgets, Power, Diagnostics, Wallpapers, Onboarding, MenuSetup, Update,
                     NetHelp };
enum class LockEntryMode { Unlock, Make, Again };
enum class FocusArea { Content, TopBar, Dock };
enum class TransitionKind { None, Fade, Slide, SlideFade };
enum class MenuPurpose { CardContext, CardSize, CardCover, CardMove, LibItemMenu, AddToDesktop };
enum class ConfirmAction { None, DeleteDesktop, DeleteLibraryItem, ResetAppearance, ResetAllSettings,
                           InstallHomebrewMenu, RestoreHomebrewMenu, InstallHomeMenu, RestoreHomeMenu,
                           ReturnToSystemLauncher, LaunchClosingSuspended, CloseSuspendedApp,
                           PowerReboot, PowerShutdown, OpenAlbum };

struct LibraryItem {
    std::string id;
    ObjType type = ObjType::Game;
    WidgetKind widget = WidgetKind::Clock;
    std::string title;
    std::string author;
    std::string version;
    std::string path;     // homebrew path
    uint64_t sizeBytes = 0;
    bool sizeKnown = false;
    bool available = false;
    bool pending = true;  // not yet verified by scan
    std::string unavailableReason;
    Image icon;
    int iconState = 0;    // 0 none, 1/2 reserved, 3 failed
};

struct MenuItem {
    std::string label;
    std::string hint;
    bool enabled = true;
    bool danger = false;
    bool current = false;
    Icon icon = Icon::Info;
    bool hasIcon = false;
    int action = 0; // optional menu action id for dynamic context menus
};

struct MenuState {
    MenuPurpose purpose = MenuPurpose::CardContext;
    std::string title;
    std::string subjectId;
    std::vector<MenuItem> items;
    int index = 0;
    float ax = 0, ay = 0;
    bool anchored = false;
};

struct ConfirmState {
    std::string title;
    std::string message;
    std::string confirmLabel;
    std::string cancelLabel;
    ConfirmAction action = ConfirmAction::None;
    int payload = -1;
    std::string payloadId;
    bool destructive = false;
    bool showCancel = true;
    int focus = 1; // 0 = confirm, 1 = cancel
    Overlay returnTo = Overlay::None;
};

struct WallpaperPickerState {
    int tab = 0;             // 0 built-in wallpapers, 1 gallery screenshots
    int focus[2] = {0, 0};   // focused item index per tab
    int topRow[2] = {0, 0};  // first visible row per tab (4 columns x 2 rows)
    std::vector<AlbumScreenshot> shots;
    std::vector<Image> thumbs;
    std::vector<uint8_t> thumbState; // 0 pending, 2 loaded, 3 failed
};

struct Toast {
    std::string text;
    int kind = 0; // 0 info, 1 success, 2 warning/error
    float age = 0.0f;
    float ttl = 2.6f;
    bool active = false;
};

struct ScanState {
    bool active = false;
    bool manual = false;
    int stage = 0; // 1 = settle frame, 2 = incremental scan
    float timer = 0.0f;
    int total = 0;
    int done = 0;
    int gamesFound = 0, hbFound = 0;
    int skipped = 0; // items beyond the per-type library cap (resource_limits.h)
    bool gamesOk = false, hbOk = false;
    bool gamesBegun = false, hbBegun = false;
    bool gamesDone = false, hbDone = false;
    // Localized error strings supplied by the platform.
    std::string gameErr, hbErr;
    std::set<std::string> seen;
};

struct HitRegion {
    RectF rect;
    std::string action;
};

struct HintItem {
    std::string key;
    std::string label;
};

struct SettingRow {
    enum Kind { Action, Info, Choice, Toggle, Danger } kind = Info;
    std::string label;
    std::string value;
    bool enabled = true;
    std::string description;
    bool warn = false; // Info rows: draw the value in the warning colour
};

struct SgdbUiState {
    bool active = false;
    std::string itemId;
    std::string title;
    int stage = 0; // 0 busy, 1 matches, 2 assets, 5 error
    int kind = 0;  // 0 grids (covers), 1 heroes (backgrounds)
    int matchIndex = 0;
    int assetIndex = 0;
    int previewToken = -1;
    bool busy = false;
    std::string busyText;
    std::string error;
    std::string info;
    std::vector<SgdbMatch> matches;
    std::vector<SgdbAsset> assets;
    Image preview;
    uint64_t lastRevision = 0;
};

class App {
public:
    explicit App(Platform &platform);
    ~App();

    bool init();
    // Processes one frame. Returns true when the canvas was redrawn.
    bool frame(Canvas &canvas, const RawInput &input, float dt);
    void shutdown();

    bool quitRequested() const { return quitRequested_; }
    bool isLocked() const { return locked_; }
    // Lightweight test/diagnostic accessors (read-only).
    bool isNetHelpOpen() const { return overlay_ == Overlay::NetHelp; }
    bool isAlbumPrompt() const { return overlay_ == Overlay::Confirm && confirm_.action == ConfirmAction::OpenAlbum; }
    bool albumOpenSelected() const { return isAlbumPrompt() && confirm_.focus == 0; }
    bool isLockExitActive() const { return lockExitActive_; }
    bool isTransitionActive() const { return transActive_; }
    const UpdateSnapshot &updateSnapshot() const { return update_; }
    uint64_t sampledHeapBytes() const { return sysInfo_.memoryKnown ? sysInfo_.memUsed : 0; }
    unsigned pageReuseCount() const { return pageReuseCount_; }
    std::string dnsStatusText() const;

    // Layout constants.
    static constexpr float kW = 1280.0f;
    static constexpr float kH = 720.0f;

private:
    // ----- core state -----
    Platform &platform_;
    TextRenderer text_;
    Palette pal_;
    Config config_;
    SystemInfo sysInfo_;
    DateTime now_;
    float sysTimer_ = 0.0f;
    float dateTimer_ = 0.0f;
    bool dirty_ = true;
    bool renderTrace_ = true;
    bool quitRequested_ = false;
    bool skipRotateOnce_ = false;
    float saveErrorCooldown_ = 0.0f;
    float animTime_ = 0.0f;
    std::string pendingToastText_;
    int pendingToastKind_ = 0;

    Screen screen_ = Screen::Desktop;
    Screen settingsReturn_ = Screen::Desktop;
    Overlay overlay_ = Overlay::None;

    // ----- library -----
    std::map<std::string, LibraryItem> items_;
    std::vector<std::string> visible_;
    ScanState scan_;
    float scanRetryTimer_ = 0.0f;
    int iconCooldown_ = 0;

    // library UI state
    enum class LibFocus { Grid, Toolbar, Details };
    LibFocus libFocus_ = LibFocus::Grid;
    std::string libSelectedId_;
    std::string libSearch_;
    int libToolbarIndex_ = 0;
    int libDetailAction_ = 0;
    int libScrollTargetRow_ = 0;
    float libScrollRow_ = 0.0f;

    // ----- desktop -----
    int deskFocusIndex_ = -1;
    bool editMode_ = false;
    int editCursorCol_ = 0, editCursorRow_ = 0;
    int heldCard_ = -1;
    int heldOrigCol_ = 0, heldOrigRow_ = 0;
    float focusAnim_ = 1.0f;
    bool focusAnimActive_ = false;
    FocusArea focusArea_ = FocusArea::Content;
    int topBarFocus_ = 0;
    int dockFocus_ = 0;
    // Lock-screen exit (unlock) animation state. The old lock frame lifts a few
    // pixels and dissolves over the already rendered destination screen.
    Canvas lockExitFrom_;
    Canvas lockExitTo_;
    bool lockExitActive_ = false;
    bool lockExitBaseValid_ = false;
    float lockExitT_ = 0.0f;
    float lockExitDur_ = 0.0f;
    bool canvasHoldsLockFrame_ = false;
    // Wake coalescing / deferred full refresh. A wake can be followed by extra
    // focus/dock events in the next frames; they must not swallow fresh input or
    // re-run the full service query on the first frame.
    float wakeBurstUntil_ = 0.0f;
    bool wakeRefreshPending_ = false;
    float wakeRefreshDelay_ = 0.0f;
    struct CardMorph {
        RectF from;
        float t = 0.0f;
    };
    std::unordered_map<std::string, CardMorph> cardMorphs_;
    std::unordered_map<std::string, RectF> seenCardRects_;
    int seenCardDesktop_ = -1;
    Canvas transOld_;
    Canvas transNew_;
    bool transActive_ = false;
    TransitionKind transKind_ = TransitionKind::Fade;
    int transDir_ = 1;
    float transT_ = 0.0f;
    float transDur_ = 0.16f;
    TransitionKind pendingTransKind_ = TransitionKind::Fade;
    int pendingTransDir_ = 1;
    float pendingTransDur_ = 0.0f;
    int pendingSlideDir_ = 1;
    bool hasRenderedFrame_ = false;
    int viewScreen_ = -1;
    int viewOverlay_ = -1;
    int viewDesktop_ = -1;
    std::string viewTheme_;
    std::string viewWallpaper_;
    std::string viewAccent_;
    bool viewEffects_ = true;
    Canvas desktopSceneCache_;
    std::string desktopSceneKey_;
    bool desktopSceneValid_ = false;
    int sceneDesktop_ = -1;
    desknx::PageHistory sceneHistory_, bgHistory_;
    unsigned pageReuseCount_ = 0;
    bool pageSceneHit_ = false, pageBgHit_ = false;
    float pageSceneMs_ = 0, pageBgMs_ = 0;
    void invalidatePageHistory();
    void trimPageHistory();
    std::unordered_map<std::string, Canvas> libCardSprites_;
    std::unordered_map<std::string, std::string> libCardSpriteKeys_;
    float inputQuiet_ = 0.0f;
    bool configSavePending_ = false;
    float configSaveTimer_ = 0.0f;
    float fps_ = 0.0f;
    float frameMs_ = 0.0f;
    std::vector<float> frameSamples_;
    size_t frameSampleCursor_ = 0;
    float frameWorkAvgMs_ = 0.0f;
    float frameWorkP95Ms_ = 0.0f;
    float frameWorkMaxMs_ = 0.0f;
    uint32_t slowFrames_ = 0;
    uint32_t totalFrames_ = 0;
    int bootAttempts_ = 0;
    float bootHealthyTimer_ = 0.0f;
    bool bootHealthyMarked_ = false;
    bool safeModeActive_ = false;
    // Touch gesture state.
    bool touchTapPending_ = false;
    bool touchDragging_ = false;
    float touchPendingX_ = 0.0f, touchPendingY_ = 0.0f;
    float touchScrollAccum_ = 0.0f;
    bool editTouchDrag_ = false;
    bool editTouchMoved_ = false;
    bool editTouchTapCandidate_ = false;
    float editTouchStartX_ = 0.0f, editTouchStartY_ = 0.0f;
    bool desktopTouchPending_ = false;
    int desktopTouchIndex_ = -1;
    float desktopTouchStartX_ = 0.0f, desktopTouchStartY_ = 0.0f;
    float desktopTouchHold_ = 0.0f;
    bool desktopSwipeTracking_ = false;
    bool desktopSwipeActive_ = false;
    float desktopSwipeStartX_ = 0.0f, desktopSwipeStartY_ = 0.0f;
    float touchEdgeCooldown_ = 0.0f;
    int heldOrigDesktop_ = -1;
    Card heldSnapshot_;
    std::string wpFrom_ = "aurora";
    std::string wpTo_ = "aurora";
    float wpFade_ = 1.0f;
    Canvas bgCache_;
    std::string bgCacheKey_;
    bool bgCacheValid_ = false;
    // Cached raw wallpaper for the lock screen so a wake redraw does not
    // rescale the 640x360 procedural image with bilinear filtering every tick.
    Canvas lockBgCache_;
    std::string lockBgKey_;
    bool lockBgCacheValid_ = false;
    // Gyroscope wallpaper parallax state (smoothed tilt + current pixel offset).
    bool gyroBaseValid_ = false;
    float gyroBaseX_ = 0.0f, gyroBaseY_ = 0.0f, gyroBaseZ_ = 0.0f;
    float gyroSmoothX_ = 0.0f, gyroSmoothY_ = 0.0f;
    float gyroInvalidTime_ = 0.0f;
    float parallaxX_ = 0.0f, parallaxY_ = 0.0f;
    bool parallaxAnimating_ = false;
    float selectionGlowTimer_ = 0.0f;
    desknx::IdleGlow idleGlow_;
    Canvas topbarCache_;
    std::string topbarCacheKey_;
    bool topbarCacheValid_ = false;
    Canvas libGridScratch_;
    std::unordered_map<std::string, Canvas> widgetSprites_;

    // ----- overlays -----
    MenuState menu_;
    ConfirmState confirm_;
    SgdbUiState sgdb_;
    WallpaperPickerState wpicker_;
    std::string inspectId_;
    std::string errorTitle_, errorMessage_;
    Overlay errorReturn_ = Overlay::None;
    int dmFocus_ = 0;
    Toast toast_;

    // launch
    bool launching_ = false;
    bool launchPending_ = false;
    float launchElapsed_ = 0.0f;
    std::string launchId_;
    std::string launchTitle_;
    ObjType launchType_ = ObjType::Game;
    std::vector<ConsoleProfile> profiles_;
    std::vector<CustomFont> customFonts_;
    int profileIndex_ = 0;

    // overlays: tools & quick settings
    int toolsFocus_ = 0;
    int quickSettingsFocus_ = 0;
    int addWidgetsFocus_ = 0;
    int powerFocus_ = 0;
    int diagFocus_ = 2; // 0 clear cache, 1 save report, 2 close
    std::vector<CacheCategory> cacheStats_;
    int onboardingFocus_ = 0; // 0 language, 1 theme, 2 UI scale, 3 start
    int netHelpFocus_ = 0;    // 0 close, 1 return to system launcher (host only)
    // Homebrew Menu (hbmenu.nro) + HOME-menu (qlaunch) integration overlay state.
    int menuSetupFocus_ = 0; // 0 hbmenu install, 1 hbmenu restore, 2 HOME install, 3 HOME restore/return, 4 close
    HomebrewMenuState menuState_;
    HomeMenuState homeMenuState_;
    // GitHub updater overlay state.
    UpdateSnapshot update_;
    float updatePollAccum_ = 0.0f; // throttled 20 Hz busy-overlay progress/spinner refresh

    // Lock screen (boot/wake/manual; optional D-pad gesture password).
    bool locked_ = false;
    bool lockSetup_ = false;
    LockEntryMode lockMode_ = LockEntryMode::Unlock;
    std::string lockPresses_, lockFirst_, lockNote_;
    float lockWrong_ = 0.0f;
    float lockAnim_ = 0.0f;
    float lockIdle_ = 0.0f;
    bool lockSleepTried_ = false;
    bool lockTouchArmed_ = false;
    int lockSecond_ = -1;
    uint64_t lockSaltCounter_ = 0;

    // settings
    int settingsSection_ = 0;
    int settingsRow_ = 0;
    int settingsTopRow_ = 0;
    float settingsScroll_ = 0.0f;

    // input
    uint32_t prevHeld_ = 0;
    float holdTime_[4] = {0, 0, 0, 0};
    float nextRepeat_[4] = {0.38f, 0.38f, 0.38f, 0.38f};

    // hit regions from the last rendered frame
    std::vector<HitRegion> hits_;

    // ----- helpers: core -----
    const char *tr(const char *ru, const char *en) const;
    bool ru() const { return config_.language == "ru"; }
    void showToast(const std::string &text, int kind = 0);
    void showError(const std::string &title, const std::string &message, Overlay returnTo = Overlay::None);
    bool saveConfig();
    bool flushConfigSave();
    bool loadInitialConfig();
    void applyPalette();
    void refreshDate();
    void refreshSystem(bool full);
    void applyLifecycle(uint32_t events, const RawInput &input, bool &swallowInput);
    void handleInput(const RawInput &input, float dt);
    bool handleTap(float x, float y);
    void handleAction(const std::string &action);
    void addNav(uint32_t held, float dt, uint32_t &pressed);
    void navigate(uint32_t pressed);
    bool overlayOpen() const { return overlay_ != Overlay::None; }

    // ----- core: scanning & icons -----
    void startScan(bool manual);
    void updateScan(float dt);
    void updateIcons(float dt);
    void finishScan();
    void rebuildVisible(bool resetSelectionIfMissing = true);
    void ensureSelectionVisible();
    LibraryItem *item(const std::string &id);
    LibraryItem *ensurePlaceholder(const std::string &id, ObjType type, const std::string &title);
    void buildCatalog();
    void buildPlaceholders();
    void ensureFirstRunWidgets();
    void autoPopulateFirstRun();
    std::string displayTitle(const LibraryItem &it) const;
    std::string typeName(ObjType t) const;
    std::string widgetName(WidgetKind k) const;
    std::string widgetDescription(WidgetKind k) const;
    std::string cardTitle(const Card &c) const;
    bool itemMatchesQuery(const LibraryItem &it, const std::string &query) const;
    int libraryCount(ObjType t) const;
    std::string desktopName(int index) const;

    // ----- input actions: desktop -----
    void switchDesktop(int delta, bool wrap);
    void onEnterDesktop();
    bool moveDesktopFocus(int dx, int dy);
    int cardAtCell(int col, int row) const;
    void enterEditMode();
    void exitEditMode();
    void toggleEditMode();
    void editPickOrDrop();
    void editCancelHeld();
    void editMoveHeld(int dx, int dy);
    void beginHeldCard(int index);
    bool dropHeldCard();
    void switchDesktopWhileHolding(int delta, bool wrap);
    void updateHeldDragFromTouch(float x, float y, bool allowEdgeSwitch);
    int desktopCardAtPoint(float x, float y) const;
    void editCellAtPoint(float x, float y, int &col, int &row) const;
    void navigateDesktop(uint32_t pressed);
    void activateDesktop();
    void removeFocusedCard();
    void dropHeldIfNeeded();

    // ----- input actions: library -----
    void navigateLibrary(uint32_t pressed);
    void activateLibrary();
    void switchFilter(int delta);
    void cycleSort();
    void openSearch();
    void setFilterDirect(const std::string &filter);
    void setSortDirect(const std::string &sort);
    const LibraryItem *selectedLibraryItem() const;
    int selectedLibraryIndex() const;
    int detailActionCount(const LibraryItem &it) const;
    void performDetailAction(int index);
    void moveGridCursor(int delta);
    void moveGridVertical(int dir);
    void setLibraryDetails(bool open);
    void ensureGridVisible();
    void toggleFavorite(const std::string &id);

    // ----- input actions: settings -----
    int settingsRowCount() const;
    std::vector<SettingRow> settingRows(int section) const;
    void navigateSettings(uint32_t pressed);
    void changeSetting(int delta);
    void activateSetting();
    void applyThemeSelection(const std::string &themeId);
    void changeTheme(int delta);
    void changeWallpaper(int delta);
    void setDesktopWallpaper(const std::string &id);
    void ensureAlbumWallpapersLoaded();
    void openWallpaperPicker();
    void navigateWallpaperPicker(uint32_t pressed);
    void updateWallpaperThumbs();
    void drawWallpapersOverlay(Canvas &c);
    void changeAccent(int delta);
    void changeFont(int delta);
    std::string fontName(const std::string &id) const;
    bool loadTextFont(const std::string &fontId);
    void changeLanguage(int delta);
    void toggleUiScale();
    void toggleAnimations();
    void toggleReduceMotion();
    void toggleWallpaperEffects();
    void toggleClock24();
    void changeBehaviorSetting(int index);
    void applyWallpaperNow(bool animate);
    void ensureSettingsRowVisible();
    void openSectionShortcut(int section);
    // Stock Switch functions hub / system settings access (1.8.3).
    void openSwitchSystemSettings();
    void openSwitchSystemUpdate();
    void openSwitchStockHome();
    void requestAlbum();
    bool albumManualFocus_ = false;
    void requestStockAccessViaLauncher(Overlay returnTo = Overlay::None);
    void handleStockResult(StockAppletResult res, const char *failRu, const char *failEn);
    void activateSwitchFunction(int index);
    // Network/DNS help overlay (read-only current DNS + path to stock settings).
    void openNetworkHelp();
    void navigateNetworkHelp(uint32_t p);
    void activateNetworkHelpAction(int index);
    void drawNetworkHelpOverlay(Canvas &c);
    // Lock screen (lock_ui.cpp).
    void lockNow(const char *reason);
    void startLockPasswordSetup();
    void clearLockPassword();
    void toggleLockScreen();
    bool lockPasswordSet() const;
    void updateLock(float dt, const RawInput &input, bool swallowInput);
    bool handleLockAction(const std::string &action);
    void pressLockDir(char dir);
    void lockConfirmKey();
    void lockBackKey();
    void unlockNow(const char *reason);
    void finishLockSetup();
    void drawLockScreen(Canvas &c);
    void drawLockBackdrop(Canvas &c, const std::string &wpId);
    void drawLockAvatar(Canvas &c, float cx, float cy, float r, RGBA fallbackA, RGBA fallbackB, bool ring, RGBA ringCol);

    // ----- motion & transitions -----
    float motionDuration(float base) const;
    float focusPhase() const;
    void bumpFocus();
    void updateParallax(float dt);
    bool detectStateChanges();
    void compositeTransition(Canvas &canvas, float t);
    void compositeLockExit(Canvas &canvas);
    void copyCanvasBuffer(Canvas &dst, const Canvas &src);
    void updateCardMorphs(float dt);
    void trackCardGeometry();
    RectF morphRectFor(const std::string &itemId, const RectF &target) const;
    bool cardMorphing(const std::string &itemId) const;

    // ----- focus navigation: top bar & dock -----
    std::vector<std::string> topBarFocusItems() const;
    RectF topBarItemRect(const std::string &action) const;
    bool isTopBarAction(const std::string &action) const;
    void enterTopBar();
    void enterDock();
    void navigateTopBar(uint32_t p);
    void navigateDock(uint32_t p);
    void activateTopBarItem();

    // ----- tool menu, quick settings, widgets, power, diagnostics -----
    void openTools();
    void navigateTools(uint32_t p);
    void activateToolCard(int index);
    std::string toolCardState(int index) const;
    void drawToolsOverlay(Canvas &c);
    void openQuickSettings();
    void navigateQuickSettings(uint32_t p);
    int quickSettingRowCount() const;
    void quickSettingChange(int row, int delta);
    void quickSettingActivate(int row);
    std::vector<SettingRow> quickSettingRows() const;
    void drawQuickSettingsOverlay(Canvas &c);
    void openAddWidgets();
    void navigateAddWidgets(uint32_t p);
    void activateAddWidget(int index);
    void drawAddWidgetsOverlay(Canvas &c);
    void openPowerMenu();
    int powerRowCount() const;
    void navigatePowerMenu(uint32_t p);
    void activatePowerItem(int index);
    void requestReturnToSystemLauncher(Overlay returnTo);
    void drawPowerOverlay(Canvas &c);
    void openDiagnostics();
    void navigateDiagnostics(uint32_t p);
    void activateDiagAction(int index);
    void drawDiagnosticsOverlay(Canvas &c);
    std::string buildDiagnosticsReport() const;
    // Homebrew Menu (hbmenu.nro) integration overlay.
    void openMenuSetup();
    void refreshMenuState();
    void navigateMenuSetup(uint32_t p);
    void activateMenuSetupItem(int index);
    void drawMenuSetupOverlay(Canvas &c);
    // GitHub release updater overlay + settings helpers.
    void openUpdateOverlay();
    void closeUpdateOverlay();
    void navigateUpdate(uint32_t p);
    void pollUpdate(float dt);
    void activateUpdateAction();
    void drawUpdateOverlay(Canvas &c);
    std::string updateErrorText() const;
    std::string updateSettingValue() const;
    std::string serialStatusValue() const;
    bool serialStatusWarn() const;

    // ----- overlays: menus & actions -----
    template <class F> void buildMenu(MenuPurpose p, const std::string &subjectId, F fill, bool anchored, float ax, float ay);
    void openCardContext(int cardIndex, float ax, float ay);
    void applyCardSize(const std::string &itemId, int w, int h);
    void openCardSizeMenu(const std::string &itemId, float ax, float ay, bool anchored);
    void openCardCoverMenu(const std::string &itemId, float ax, float ay, bool anchored);
    void openCardMoveMenu(const std::string &itemId, float ax, float ay, bool anchored);
    void openLibItemMenu(const std::string &itemId);
    void openAddToDesktopMenu(const std::string &itemId);
    bool addItemToDesktop(const std::string &itemId, int desktopIndex);
    void rebuildMenuForReturn(MenuPurpose p, const std::string &subjectId);
    void closeMenuOrBack();
    void activateMenuItem(int index);
    void navigateMenu(uint32_t pressed);
    void moveCardToDesktop(int cardIndex, int targetDesktop);
    void openCardDetails(const std::string &itemId);
    void openSteamGridPicker(const std::string &itemId);
    void loadProfiles();
    const ConsoleProfile *selectedProfile() const;
    void openProfilePicker();
    void navigateProfiles(uint32_t p);
    void selectProfile(int index);
    void drawProfilesOverlay(Canvas &c);
    void pollSteamGrid();
    void navigateSteamGrid(uint32_t p);
    void sgdbStartAssets(int index);
    void sgdbSelectAsset(int index);
    void sgdbToggleKind();
    void sgdbClearCover();
    void requestSteamGridDbKey();
    void openDesktopManager();
    void navigateDesktopManager(uint32_t pressed);
    void activateDesktopManager();
    void dmAddDesktop();
    void dmRequestDelete();
    void dmRequestRename();
    void requestDeleteLibraryItem(const std::string &itemId);
    void performDeleteLibraryItem(const std::string &itemId);
    void requestResetAppearance();
    void requestResetAllSettings();
    void openConfirm(const ConfirmState &cs);
    void activateConfirm();
    void cancelConfirm();
    void performConfirm();
    // keyboard wrappers
    void requestRenameCard(const std::string &itemId);
    void requestRenameDesktop(int index);
    // launching
    void requestLaunch(const std::string &itemId);
    void startLaunchPrepared(const std::string &itemId);
    std::string titleForItemId(const std::string &itemId) const;
    void requestCloseSuspendedApp(const std::string &itemId);
    void updateLaunch(float dt);
    void executeLaunch();

    // ----- hit regions -----
    void addHit(const std::string &action, float x, float y, float w, float h);

    // ----- rendering (render_*.cpp) -----
    void render(Canvas &canvas);
    void drawBackground(Canvas &c);
    void drawTopBar(Canvas &c);
    void drawTopBarCached(Canvas &c);
    void addTopBarHits();
    void drawDock(Canvas &c);
    void drawHints(Canvas &c, const std::vector<HintItem> &left, const std::vector<HintItem> &right);
    void drawToast(Canvas &c);
    void drawGlass(Canvas &c, float x, float y, float w, float h, float r, bool strong = false, bool shadow = true);
    void drawTrafficLights(Canvas &c, float x, float y);
    void drawChip(Canvas &c, float x, float y, float w, float h, const std::string &label, const TextStyle &st, RGBA fill, RGBA stroke, RGBA textColor);
    float drawChipAuto(Canvas &c, float x, float y, float h, const std::string &label, bool active, bool focused);
    float keyHintWidth(const std::string &key, const std::string &label) const;
    void drawKeyHint(Canvas &c, float x, float y, const std::string &key, const std::string &label);
    RGBA keyColor(const std::string &key) const;
    void textVC(Canvas &c, float cx, float y, float h, const TextStyle &st, const std::string &t) const;
    void textVL(Canvas &c, float x, float y, float h, const TextStyle &st, const std::string &t) const;
    void textVR(Canvas &c, float right, float y, float h, const TextStyle &st, const std::string &t) const;
    void drawSpinner(Canvas &c, float cx, float cy, float r, float thickness, float phase, RGBA color);
    void drawBatteryGlyph(Canvas &c, float x, float cy, float scale, bool known, int percent, bool charging);

    void renderDesktop(Canvas &c);
    void renderDesktopVisuals(Canvas &c);
    void renderDesktopHitsAndHints(Canvas &c, const Desktop &d);
    std::string desktopSceneCacheKey(int di) const;
    void drawDesktopFocusHighlight(Canvas &c, const Desktop &d) const;
    RectF cellRect(int col, int row, int w, int h) const;
    RectF cardScreenRect(const Card &card, float grow = 0.0f) const;
    void drawDesktopCard(Canvas &c, int index, const Card &card, const RectF &r, float opacity, bool focused, bool held, bool invalid);
    void drawWidgetCardVisual(Canvas &c, const Card &card, const LibraryItem *it, const RectF &r, float opacity, bool focused, bool held, bool invalid);
    std::string widgetSpriteKey(const Card &card, const LibraryItem *it, const RectF &r, bool focused) const;
    void drawVitaArtwork(Canvas &c, const RectF &r, float radius, float opacity, uint32_t seed, bool homebrew,
                          const Image *icon, WidgetKind widgetKind, bool isWidget, const std::string &style = "auto");
    void drawCardCover(Canvas &c, const Card &card, const LibraryItem *it, const RectF &r, float radius, float opacity, bool compact);
    void drawFallbackCover(Canvas &c, const Card &card, const RectF &r, float radius, float opacity, bool compact);
    void drawWidget(Canvas &c, const LibraryItem *it, const Card &card, const RectF &r, float opacity);
    void drawEditGuide(Canvas &c);
    void renderLibrary(Canvas &c);
    void drawLibraryGrid(Canvas &c, const RectF &area);
    void drawLibraryDetails(Canvas &c, const RectF &panel);
    void drawItemBadge(Canvas &c, const LibraryItem &it, float x, float y, float h);
    void drawEmptyState(Canvas &c, const RectF &area);
    void renderSettings(Canvas &c);
    void drawSettingRows(Canvas &c, float x, float y, float w, int section, float descY = -1.0f);
    void drawSettingsSidebar(Canvas &c, float x, float y, float w, float h);
    void drawAppearanceSection(Canvas &c, float x, float y, float w, float h);
    void drawDesktopsSection(Canvas &c, float x, float y, float w, float h);
    void drawSystemSection(Canvas &c, float x, float y, float w, float h);
    void drawControlsSection(Canvas &c, float x, float y, float w, float h);
    void drawAboutSection(Canvas &c, float x, float y, float w, float h);
    void drawSwitchSection(Canvas &c, float x, float y, float w, float h);
    void renderOverlays(Canvas &c);
    void drawMenuOverlay(Canvas &c);
    void drawDetailsOverlay(Canvas &c);
    void drawDesktopManager(Canvas &c);
    void drawConfirmOverlay(Canvas &c);
    void drawErrorOverlay(Canvas &c);
    void drawLaunchingOverlay(Canvas &c);
    void drawSteamGridOverlay(Canvas &c);
    void drawOnboardingOverlay(Canvas &c);
    void navigateOnboarding(uint32_t p);
    void onboardingChange(int row, int delta);
    void closeOnboarding();

    // shared drawing helpers
    void drawWidgetGlyph(Canvas &c, WidgetKind kind, float cx, float cy, float size, RGBA color);
    void drawSelectionGlow(Canvas &c, const RectF &r, float radius, RGBA colA, RGBA colB, float intensity,
                           float spread = 14.0f) const;
    void drawSuspendedGlow(Canvas &c, const RectF &r, float radius, float spread = 22.0f) const;
    void drawDesktopSuspendedGlow(Canvas &c, const Desktop &d) const;
    void drawSparkline(Canvas &c, float x, float y, float w, float h, const std::vector<float> &vals, RGBA color);
    void drawBar(Canvas &c, float x, float y, float w, float h, float t, RGBA track, RGBA fill);
    void drawRing(Canvas &c, float cx, float cy, float r, float t, float thickness, RGBA track, RGBA fill);
    std::string formatTime(const DateTime &dt, bool withSeconds) const;
    std::string formatDateShort(const DateTime &dt) const;
    std::string formatDateLong(const DateTime &dt) const;
    std::string formatSize(uint64_t bytes) const;
    std::string statusText(bool known, const std::string &value) const;
    std::string themeName(const std::string &id) const;
    std::string wallpaperName(const std::string &id) const;
    std::string accentName(const std::string &id) const;
    std::string coverStyleName(const std::string &style) const;
    std::string sortName(const std::string &sort) const;
    std::string filterName(const std::string &filter) const;
    std::string moveDirection(int dx, int dy) const;
};
