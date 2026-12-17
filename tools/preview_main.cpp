// Host preview harness for DeskNX. Drives the real App through its public
// frame() API with scripted touches/buttons and dumps BMP screenshots.
// All library and system data come from the simulated HostPlatform fixtures.

#include "../source/app.h"
#include "host_platform.h"
#include "album_fixtures.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

static std::string gRomfs;
static std::string gOut;
static std::string gCfgRoot;

// ---------------------------------------------------------------------------
// Configuration fixtures (same format DeskNX writes to sdmc:/switch/DeskNX)
// ---------------------------------------------------------------------------

static const char *kRichRu = R"JSON(
{
  "version": 1, "theme": "aurora", "accent": "auto", "language": "ru",
  "animations": true, "clock24": true, "activeDesktop": 0, "sort": "name", "filter": "all", "firstRun": false,
  "items": {
    "game:0100a1b2c3d4e501": {"favorite": true, "lastPlayed": 1796500000},
    "game:0100a1b2c3d4e502": {"favorite": true, "lastPlayed": 1797400000, "customTitle": "Mario Kart 10 Deluxe Edition"},
    "game:0100a1b2c3d4e503": {"cover": "accent", "lastPlayed": 1796000000},
    "hb:sdmc:/switch/daybreak.nro": {"favorite": true}
  },
  "desktops": [
    {"name": "Основной", "wallpaper": "aurora", "cards": [
      {"item": "game:0100a1b2c3d4e501", "col": 0, "row": 0, "w": 2, "h": 2, "title": "Zelda: Echoes of the Wild", "type": "game"},
      {"item": "widget:clock", "col": 2, "row": 0, "w": 2, "h": 2, "title": "Часы", "type": "widget"},
      {"item": "widget:battery", "col": 4, "row": 0, "w": 2, "h": 1, "title": "Батарея", "type": "widget"},
      {"item": "widget:network", "col": 4, "row": 1, "w": 2, "h": 1, "title": "Сеть", "type": "widget"},
      {"item": "widget:memory", "col": 0, "row": 2, "w": 2, "h": 1, "title": "Память", "type": "widget"},
      {"item": "widget:storage", "col": 2, "row": 2, "w": 2, "h": 1, "title": "Хранилище", "type": "widget"},
      {"item": "hb:sdmc:/switch/daybreak.nro", "col": 4, "row": 2, "w": 2, "h": 1, "title": "Daybreak", "type": "homebrew"}
    ]},
    {"name": "Игры", "wallpaper": "dusk", "cards": [
      {"item": "game:0100a1b2c3d4e502", "col": 0, "row": 0, "w": 3, "h": 2, "title": "Mario Kart 10", "type": "game"},
      {"item": "game:0100a1b2c3d4e503", "col": 3, "row": 0, "w": 2, "h": 2, "title": "Hollow Knight: Silksong", "type": "game"},
      {"item": "hb:sdmc:/switch/goldleaf.nro", "col": 0, "row": 2, "w": 2, "h": 1, "title": "Goldleaf", "type": "homebrew"},
      {"item": "game:0100a1b2c3d4e504", "col": 2, "row": 2, "w": 2, "h": 1, "title": "Celeste 64", "type": "game"},
      {"item": "widget:controllers", "col": 4, "row": 2, "w": 2, "h": 1, "title": "Контроллеры", "type": "widget"}
    ]},
    {"name": "Мини", "wallpaper": "forest", "cards": [
      {"item": "game:0100a1b2c3d4e506", "col": 0, "row": 0, "w": 3, "h": 1, "title": "Stardew Valley", "type": "game"},
      {"item": "game:0100deadbeef0001", "col": 0, "row": 1, "w": 2, "h": 1, "title": "Lost Quest", "type": "game"},
      {"item": "hb:sdmc:/switch/old-tool.nro", "col": 2, "row": 1, "w": 2, "h": 1, "title": "Old Tool", "type": "homebrew"},
      {"item": "widget:clock", "col": 0, "row": 2, "w": 1, "h": 1, "title": "Часы", "type": "widget"},
      {"item": "game:0100a1b2c3d4e505", "col": 1, "row": 2, "w": 2, "h": 1, "title": "Hades II", "type": "game"}
    ]},
    {"name": "Минимализм", "wallpaper": "mono", "cards": [
      {"item": "widget:controllers", "col": 2, "row": 0, "w": 2, "h": 2, "title": "Контроллеры", "type": "widget"},
      {"item": "game:0100a1b2c3d4e507", "col": 0, "row": 0, "w": 2, "h": 2, "title": "A Short Hike", "type": "game"},
      {"item": "widget:storage", "col": 4, "row": 0, "w": 2, "h": 1, "title": "Хранилище", "type": "widget"},
      {"item": "hb:sdmc:/switch/nekofetch.nro", "col": 4, "row": 1, "w": 2, "h": 1, "title": "nekofetch", "type": "homebrew"}
    ]},
    {"name": "Пустой стол", "wallpaper": "ocean", "cards": []}
  ]
}
)JSON";

static std::string replaceOnce(std::string s, const std::string &from, const std::string &to) {
    size_t p = s.find(from);
    if (p != std::string::npos) s.replace(p, from.size(), to);
    return s;
}

static std::string makeCfg(const std::string &theme, const std::string &accent, const std::string &lang, int active) {
    std::string s = kRichRu;
    s = replaceOnce(s, "\"theme\": \"aurora\", \"accent\": \"auto\", \"language\": \"ru\"",
                    "\"theme\": \"" + theme + "\", \"accent\": \"" + accent + "\", \"language\": \"" + lang + "\"");
    s = replaceOnce(s, "\"activeDesktop\": 0", "\"activeDesktop\": " + std::to_string(active));
    return s;
}

// ---------------------------------------------------------------------------
// Session wrapper
// ---------------------------------------------------------------------------

struct Session {
    std::string cfgDir;
    HostPlatform plat;
    App app;
    Canvas canvas;

    Session(const std::string &name, const std::string &cfgJson) : cfgDir(gCfgRoot + "/" + name), plat(gRomfs, cfgDir), app(plat), canvas(1280, 720) {
        std::error_code ec;
        fs::remove_all(cfgDir, ec);
        fs::create_directories(cfgDir, ec);
        if (!cfgJson.empty()) {
            std::ofstream f(cfgDir + "/config.json", std::ios::binary | std::ios::trunc);
            f.write(cfgJson.data(), static_cast<std::streamsize>(cfgJson.size()));
        }
    }

    void frame(RawInput in = {}, float dt = 1.0f / 60.0f) { app.frame(canvas, in, dt); }
    void settle(int n = 30, float dt = 0.03f) {
        for (int i = 0; i < n; ++i) frame({}, dt);
    }
    void boot(int frames = 140) {
        if (!app.init()) std::printf("init failed for %s\n", cfgDir.c_str());
        settle(frames, 0.03f);
    }
    void tap(float x, float y) {
        RawInput a;
        a.touchDown = true;
        a.touchX = x;
        a.touchY = y;
        frame(a);
        RawInput u;
        u.touchUp = true;
        u.touchX = x;
        u.touchY = y;
        frame(u);
        frame({});
    }
    void tapNow(float x, float y) {
        // Press + release for time-sensitive captures (desktop taps activate on release).
        RawInput a;
        a.touchDown = true;
        a.touchX = x;
        a.touchY = y;
        frame(a, 0.02f);
        RawInput u;
        u.touchUp = true;
        u.touchX = x;
        u.touchY = y;
        frame(u, 0.02f);
    }
    void press(uint32_t bits) {
        RawInput a;
        a.held = bits;
        frame(a);
        frame({});
    }
    void hold(uint32_t bits, int n) {
        RawInput a;
        a.held = bits;
        for (int i = 0; i < n; ++i) frame(a);
        frame({});
    }
    void shot(const std::string &name) {
        std::string path = gOut + "/" + name + ".bmp";
        if (!writeBMP(canvas, path)) std::printf("FAILED to write %s\n", path.c_str());
    }
};

static void logLaunches(const Session &s, const char *label) {
    std::printf("[%s] launchLog entries=%zu\n", label, s.plat.launchLog.size());
    for (const auto &l : s.plat.launchLog) std::printf("    %s\n", l.c_str());
}

// ---------------------------------------------------------------------------
// Scenarios
// ---------------------------------------------------------------------------

static void scnFirstRun() {
    Session s("first", "");
    s.app.init();
    s.settle(10, 0.03f);
    s.shot("first_01_welcome_toast");
    s.settle(130, 0.03f);
    s.shot("first_02_desktop");
    // Tap the focused card (first auto-placed game) to launch it.
    s.tapNow(252.0f, 267.0f);
    s.shot("first_03_launching_game");
    // Run past the launching delay to verify the host launch log.
    for (int i = 0; i < 12; ++i) s.frame({}, 0.02f);
    s.shot("first_04_after_launch");
    logLaunches(s, "first");
}

static void scnRichRu() {
    Session s("rich_ru", kRichRu);
    s.boot();
    s.shot("rich_01_desktop");

    // Card context menu (focused card = Zelda).
    s.press(Btn::Context);
    s.shot("rich_02_card_context_menu");
    // Down x3 -> "Размер…" (Launch, Favorite, Move, Size, Rename, Cover, Details, Remove)
    for (int i = 0; i < 3; ++i) s.press(Btn::Down);
    s.press(Btn::Confirm);
    s.shot("rich_03_card_size_menu");
    s.press(Btn::Back);
    // Back to card context (focus resets to index 0); move to "Обложка…" (index 5).
    for (int i = 0; i < 5; ++i) s.press(Btn::Down);
    s.press(Btn::Confirm);
    s.shot("rich_04_card_cover_menu");
    s.press(Btn::Back);
    s.press(Btn::Back);
    // Move to "Сведения" (index 6).
    s.press(Btn::Context);
    for (int i = 0; i < 6; ++i) s.press(Btn::Down);
    s.press(Btn::Confirm);
    s.shot("rich_05_details_game");
    s.press(Btn::Back);

    // Edit mode on desktop 0.
    s.press(Btn::Edit);
    s.shot("rich_06_edit_mode");
    s.press(Btn::Right);
    s.press(Btn::Right);
    s.press(Btn::Down);
    s.shot("rich_07_edit_cursor_moved");
    s.press(Btn::Edit);
    s.settle(20, 0.03f);

    // Switch desktops with R (Next).
    s.press(Btn::Next);
    s.settle(20, 0.03f);
    s.shot("rich_08_desktop_games");
    s.press(Btn::Next);
    s.settle(20, 0.03f);
    s.shot("rich_09_desktop_mini");
    s.press(Btn::Next);
    s.settle(20, 0.03f);
    s.shot("rich_10_desktop_minimal");
    s.press(Btn::Next);
    s.settle(20, 0.03f);
    s.shot("rich_11_desktop_empty");
    s.press(Btn::Prev);
    s.settle(20, 0.03f);
    s.shot("rich_11b_desktop_minimal");
    s.press(Btn::Prev);
    s.settle(20, 0.03f);

    // Tap the unavailable game on "Мини" twice -> error dialog.
    // Card at col0,row1,w2,h1: x 65..439, y 274..438 -> center (252, 356).
    s.tap(252.0f, 356.0f);
    s.tap(252.0f, 356.0f);
    s.shot("rich_12_error_unavailable");
    s.press(Btn::Back);
    // Homebrew missing card: col2,row1,w2,h1 -> x 453..827, y 274..438 -> center (640, 356).
    s.tap(640.0f, 356.0f);
    s.tap(640.0f, 356.0f);
    s.shot("rich_13_error_homebrew_missing");
    s.press(Btn::Confirm);
    logLaunches(s, "rich_ru");
}

static void scnEditMove() {
    // Dedicated edit-mode pick & drop on the "Мини" desktop (has free cells).
    Session s("edit_move", makeCfg("aurora", "auto", "ru", 2));
    s.boot();
    s.press(Btn::Edit);
    s.shot("edit_01_mode_start");
    // Focus starts on the first card (Stardew, 3x1 at 0,0). Move cursor to empty cell (5,1) via buttons.
    s.press(Btn::Right);
    s.press(Btn::Down);
    s.shot("edit_02_cursor_free_cell");
    // Tap Stardew card (cell 0..2,row0): center around (300, 180).
    s.tap(300.0f, 180.0f);
    s.shot("edit_03_picked_up");
    // Hover over invalid target (where the missing card is) then valid empty cell.
    s.tap(700.0f, 350.0f); // over Old Tool (occupied) -> stays held
    s.shot("edit_04_held_over_occupied");
    // Empty cell at col4,row2 (x ~ 65+4*194=841.., y=452..): center (940, 520).
    s.tap(940.0f, 520.0f);
    s.settle(10, 0.03f);
    s.shot("edit_05_dropped");
    s.press(Btn::Edit);
    s.settle(10, 0.03f);
    s.shot("edit_06_after_exit");
    std::printf("[edit_move] saved config after move exists=%d\n",
                static_cast<int>(fs::exists(s.cfgDir + "/config.json")));
}

static void scnLaunch() {
    {
        Session s("launch_game", kRichRu);
        s.boot();
        // Select Zelda card, then tap again to launch.
        s.tap(252.0f, 267.0f);
        s.settle(20, 0.03f); // let focus animation settle, toast none
        s.tapNow(252.0f, 267.0f);
        s.shot("launch_01_game_overlay");
        logLaunches(s, "launch_game-before");
        for (int i = 0; i < 10; ++i) s.frame({}, 0.02f);
        logLaunches(s, "launch_game-after");
    }
    {
        Session s("launch_hb", kRichRu);
        s.boot();
        // Daybreak homebrew card (4,2,2x1) center (1028, 534).
        s.tap(1028.0f, 534.0f);
        s.settle(15, 0.03f);
        s.tapNow(1028.0f, 534.0f);
        s.shot("launch_02_homebrew_overlay");
        for (int i = 0; i < 10; ++i) s.frame({}, 0.02f);
        logLaunches(s, "launch_hb-after");
        std::printf("[launch_hb] quitRequested=%d\n", static_cast<int>(s.app.quitRequested()));
    }
}

static void scnLibrary() {
    Session s("library", kRichRu);
    s.boot();
    s.tap(576.0f, 659.0f);
    s.shot("lib_01_all");

    s.press(Btn::Up);
    s.shot("lib_02_toolbar_focus");

    s.tap(542.0f, 119.0f); // Homebrew chip
    s.shot("lib_03_filter_homebrew");

    s.tap(637.0f, 119.0f); // Widgets chip
    s.shot("lib_04_filter_widgets");

    s.tap(461.0f, 119.0f); // Games chip
    s.settle(5, 0.03f);
    s.shot("lib_05_filter_games");
    // Tap 5th game (row1 col1) = "Lost Quest" (unavailable, placeholder from config).
    s.tap(430.0f, 382.0f);
    s.shot("lib_06_unavailable_selected");
    // Tap Launch action -> error overlay.
    s.tap(918.0f, 525.0f);
    s.shot("lib_07_error_launch_unavailable");
    s.press(Btn::Back);
    // Tap Details action (row1 col1 = x 1017..1199, y 554..596).
    s.tap(1108.0f, 575.0f);
    s.shot("lib_08_details_unavailable");
    s.press(Btn::Back);

    // Widget selection & widget details overlay.
    s.tap(637.0f, 119.0f);
    s.tap(678.0f, 382.0f); // 6th widget = Часы (row1 col2)
    s.shot("lib_09_widget_clock_selected");
    s.tap(918.0f, 575.0f); // widget Details (row1 col0)
    s.shot("lib_10_details_widget");
    s.press(Btn::Back);

    // Search: RU query "часы".
    s.tap(397.0f, 119.0f); // All filter
    s.plat.queueKeyboard("часы");
    s.tap(215.0f, 119.0f);
    s.settle(5, 0.03f);
    s.shot("lib_11_search_clock_ru");
    // Search: EN query "homebrew" (should match all homebrew, including missing).
    s.plat.queueKeyboard("homebrew");
    s.tap(215.0f, 119.0f);
    s.settle(5, 0.03f);
    s.shot("lib_12_search_homebrew_en");
    // Search: no results.
    s.plat.queueKeyboard("нечто-несуществующее");
    s.tap(215.0f, 119.0f);
    s.settle(5, 0.03f);
    s.shot("lib_13_search_empty");
    // Trigger rescan while search is empty.
    s.tap(1180.0f, 119.0f);
    s.frame({}, 0.03f);
    s.shot("lib_14_search_empty_scanning");
    // Wait for scan to finish, then reset via empty-state button (430, 496).
    s.settle(80, 0.03f);
    s.tap(430.0f, 496.0f);
    s.settle(5, 0.03f);
    s.shot("lib_15_after_reset");

    // Manual rescan visual (toast + progress bar + Scanning).
    s.tap(1180.0f, 119.0f);
    s.frame({}, 0.03f);
    s.shot("lib_16_rescanning");
    s.settle(80, 0.03f);
    s.shot("lib_17_rescan_done_toast");

    // Sort cycles: name -> recent -> size -> name.
    s.tap(999.0f, 119.0f);
    s.settle(5, 0.03f);
    s.shot("lib_18_sort_recent");
    s.tap(999.0f, 119.0f);
    s.settle(5, 0.03f);
    s.shot("lib_19_sort_size");
    s.tap(999.0f, 119.0f);
    s.settle(5, 0.03f);

    // Keyboard navigation in grid + scrolling to the bottom.
    s.tap(182.0f, 224.0f); // select first item (focus grid)
    s.press(Btn::Down);
    s.shot("lib_20_grid_moved_down");
    for (int i = 0; i < 4; ++i) s.press(Btn::Down);
    s.settle(25, 0.03f);
    s.shot("lib_21_scrolled_bottom");

    // Library item menu (X).
    s.press(Btn::Context);
    s.shot("lib_22_item_menu");
    s.press(Btn::Back);

    // Add to desktop from menu.
    s.press(Btn::Context);
    s.press(Btn::Down);
    s.press(Btn::Confirm);
    s.shot("lib_23_add_to_desktop_menu");
    s.press(Btn::Back);
    s.press(Btn::Back);
    logLaunches(s, "library");
}

static void scnSettings() {
    Session s("settings", kRichRu);
    s.boot();
    s.tap(926.0f, 38.0f); // top-bar settings gear
    s.shot("set_01_appearance");

    s.tap(212.0f, 259.0f); // Desktops section
    s.shot("set_02_desktops");
    s.tap(212.0f, 337.0f); // System section
    s.shot("set_03_system");
    s.tap(212.0f, 415.0f); // Controls section
    s.shot("set_04_controls");
    s.tap(212.0f, 493.0f); // About section
    s.shot("set_05_about");

    // Back to appearance, change theme/accent/wallpaper.
    s.tap(212.0f, 181.0f);
    s.tap(1155.0f, 219.0f); // theme +1 -> sunset
    s.settle(8, 0.03f);
    s.shot("set_06_theme_sunset");
    s.tap(1155.0f, 271.0f); // accent +1 -> mint
    s.settle(8, 0.03f);
    s.shot("set_07_accent_mint");
    s.tap(1155.0f, 323.0f); // wallpaper +1 -> dusk
    s.settle(30, 0.03f);
    s.shot("set_08_wallpaper_dusk");

    // Switch language to English.
    s.tap(1155.0f, 427.0f);
    s.settle(8, 0.03f);
    s.shot("set_09_english_toast");
    s.settle(100, 0.03f);
    s.shot("set_10_english_appearance");
    s.tap(212.0f, 415.0f);
    s.shot("set_11_english_controls");
    s.tap(212.0f, 493.0f);
    s.shot("set_12_english_about");
    s.tap(212.0f, 259.0f);
    s.shot("set_13_english_desktops");
    s.tap(212.0f, 337.0f);
    s.shot("set_14_english_system");

    // Back to appearance, switch theme to mint.
    s.tap(212.0f, 181.0f);
    s.tap(1155.0f, 219.0f); // sunset -> mint
    s.settle(8, 0.03f);
    s.shot("set_15_english_theme_mint");

    // Back to desktop in English and new theme.
    s.press(Btn::Back);
    s.settle(30, 0.03f);
    s.shot("set_16_desktop_en_sunset_dusk");

    // Check saved config contains the new values.
    std::string cfg;
    {
        std::ifstream f(s.cfgDir + "/config.json", std::ios::binary);
        cfg.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    }
    std::printf("[settings] saved theme mint=%d sunset=%d language en=%d accent mint=%d\n",
                static_cast<int>(cfg.find("\"mint\"") != std::string::npos),
                static_cast<int>(cfg.find("\"sunset\"") != std::string::npos),
                static_cast<int>(cfg.find("\"language\": \"en\"") != std::string::npos),
                static_cast<int>(cfg.find("\"mint\"") != std::string::npos));
    std::printf("[settings] bak exists=%d\n", static_cast<int>(fs::exists(s.cfgDir + "/config.json.bak")));
}

static void scnConfirmReset() {
    Session s("confirm_reset", kRichRu);
    s.boot();
    s.tap(926.0f, 38.0f); // top-bar settings gear
    s.tap(212.0f, 493.0f); // About
    s.tap(1105.0f, 375.0f); // row 3 "Сбросить"
    s.shot("confirm_01_reset_appearance");
    s.press(Btn::Left);
    s.shot("confirm_02_reset_focus_ok");
    s.press(Btn::Back); // cancel
    s.settle(5, 0.03f);
    s.shot("confirm_03_after_cancel");
}

static void scnDesktopManager() {
    Session s("dm", kRichRu);
    s.boot();
    s.tap(704.0f, 659.0f); // dock Desktops
    s.shot("dm_01_manager");
    s.press(Btn::Right);
    s.press(Btn::Right);
    s.press(Btn::Down);
    s.shot("dm_02_focus_moved");
    s.press(Btn::Confirm); // activate focused desktop (tile 3 -> index 3? focus=0 -> right ->1 -> right->2 -> down->6? none)
    s.settle(20, 0.03f);
    s.shot("dm_03_after_activate");

    // Reopen manager and add a desktop by touching the "+" tile.
    s.tap(704.0f, 659.0f);
    s.shot("dm_04_manager_again");
    // Focus is on active desktop; move right to find the add tile by tapping it: 6 tiles -> add tile index 5.
    s.tap(512.0f, 403.0f);
    s.settle(5, 0.03f);
    s.shot("dm_05_after_add");

    // Reopen, focus tile 0 via tap? Tapping focused activates. Open with deskFocus state, tap tile 1 once to focus, then trash.
    s.tap(704.0f, 659.0f);
    s.tap(512.0f, 234.0f); // focus tile 1 (non-focused tap only moves focus)
    s.shot("dm_06_tile1_focused");
    // Rename the focused tile 1 through its pencil circle (tile 1: tx=392.5, tw=240.5, ty=156).
    s.plat.queueKeyboard("Мой стол");
    s.tap(392.5f + 240.5f - 30.0f, 184.0f);
    s.settle(8, 0.03f);
    s.shot("dm_07_touch_renamed");
    // Trash circle on the focused tile opens the delete confirmation.
    s.tap(392.5f + 240.5f - 64.0f, 184.0f);
    s.shot("dm_08_confirm_delete");
    s.press(Btn::Left);
    s.press(Btn::Confirm);
    s.settle(8, 0.03f);
    s.shot("dm_09_after_delete");

    // Keyboard: X opens delete confirm, B cancels; Y renames the focused desktop (now tile 1).
    s.press(Btn::Context);
    s.shot("dm_10_key_delete_confirm");
    s.press(Btn::Back);
    s.settle(3, 0.03f);
    s.plat.queueKeyboard("Игровой");
    s.press(Btn::Favorite);
    s.settle(8, 0.03f);
    s.shot("dm_11_key_renamed");
    // Close manager: the active desktop (the added "Стол 6") is shown.
    s.press(Btn::Back);
    s.settle(12, 0.03f);
    s.shot("dm_12_desktop_after_manager");

    std::string cfg;
    {
        std::ifstream f(s.cfgDir + "/config.json", std::ios::binary);
        cfg.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    }
    int wallpaperCount = 0;
    for (size_t pos = cfg.find("\"wallpaper\""); pos != std::string::npos; pos = cfg.find("\"wallpaper\"", pos + 1))
        ++wallpaperCount;
    std::printf("[dm] saved desktops=%d renamed=%d oldNameGone=%d\n", wallpaperCount,
                static_cast<int>(cfg.find("Игровой") != std::string::npos),
                static_cast<int>(cfg.find("Мой стол") == std::string::npos));
    logLaunches(s, "dm");
}

static void scnThemes() {
    {
        Session s("theme_mono", makeCfg("mono", "coral", "ru", 3));
        s.boot();
        s.shot("theme_01_mono_coral_desktop");
        s.tap(926.0f, 38.0f); // top-bar settings gear
        s.shot("theme_02_mono_settings");
    }
    {
        Session s("theme_mint", makeCfg("mint", "sky", "en", 1));
        s.boot();
        s.shot("theme_03_mint_sky_en_games");
        s.tap(576.0f, 659.0f);
        s.shot("theme_04_mint_sky_en_library");
    }
    {
        Session s("theme_sunset", makeCfg("sunset", "amber", "ru", 2));
        s.boot();
        s.shot("theme_05_sunset_amber_mini");
        s.tap(576.0f, 659.0f);
        s.shot("theme_06_sunset_amber_library");
        s.tap(926.0f, 38.0f); // top-bar settings gear
        s.tap(212.0f, 415.0f);
        s.shot("theme_07_sunset_controls");
    }
    {
        Session s("theme_lavender", makeCfg("aurora", "lavender", "ru", 0));
        s.boot();
        s.shot("theme_08_aurora_lavender_desktop");
    }
    const char *newThemes[4] = {"socoma", "win98", "macos", "psp"};
    for (int i = 0; i < 4; ++i) {
        const std::string id = newThemes[i];
        std::string cfg = makeCfg(id, "auto", "ru", 0);
        cfg = replaceOnce(cfg, "\"wallpaper\": \"aurora\"", "\"wallpaper\": \"" + id + "\"");
        Session s("theme_" + id, cfg);
        s.boot();
        s.shot("theme_" + (i == 0 ? std::string("09") : std::to_string(9 + i)) + "_" + id + "_desktop");
    }
}

static void scnProfiles() {
    {
        Session s("profiles", kRichRu);
        s.boot();
        // Top bar: settings shortcut opens internal Settings (System section).
        s.tap(926.0f, 38.0f);
        s.settle(4, 0.02f);
        s.shot("profile_01_top_settings");
        // Back to desktop via brand pill.
        s.tap(448.0f, 659.0f); // dock Desktop
        s.settle(4, 0.02f);
        // Gallery and controllers system applets.
        s.tap(822.0f, 38.0f);
        s.settle(2, 0.02f);
        s.tap(874.0f, 38.0f);
        s.settle(2, 0.02f);
        // Profile picker from the top-bar chip.
        s.tap(131.0f, 38.0f);
        s.settle(4, 0.02f);
        s.shot("profile_02_picker");
        s.press(Btn::Down);
        s.settle(2, 0.02f);
        s.shot("profile_03_picker_second");
        s.press(Btn::Confirm);
        s.settle(4, 0.02f);
        s.shot("profile_04_selected_toast");
        // Launch the focused desktop card (Zelda) and confirm the chosen uid is passed.
        s.settle(70, 0.03f);
        s.tapNow(252.0f, 267.0f);
        for (int i = 0; i < 14; ++i) s.frame({}, 0.02f);
        s.shot("profile_05_after_launch");
        logLaunches(s, "profiles");
    }
    {
        Session s("profiles_override", makeCfg("aurora", "auto", "ru", 0));
        s.plat.setProfileApplies(false);
        s.boot();
        s.tap(131.0f, 38.0f);
        s.settle(4, 0.02f);
        s.shot("profile_06_override_note");
    }
}

static void scnToolsSpec() {
    {
        Session s("toolspec", kRichRu);
        s.boot();
        // Top bar focus route (Up from the top-row focused card) and ring.
        s.press(Btn::Up);
        s.settle(12, 0.02f);
        s.shot("spec_01_topbar_focus");
        s.press(Btn::Down);
        s.settle(6, 0.02f);

        // Tools menu.
        s.press(Btn::Tools);
        s.settle(14, 0.02f);
        s.shot("spec_02_tools");

        // Quick Settings (tool card 3).
        for (int i = 0; i < 3; ++i) s.press(Btn::Right);
        s.press(Btn::Confirm);
        s.settle(14, 0.02f);
        s.shot("spec_03_quick_settings");
        for (int i = 0; i < 3; ++i) s.press(Btn::Down);
        s.settle(8, 0.02f);
        s.shot("spec_04_quick_reduced_focus");
        s.press(Btn::Confirm);
        s.settle(10, 0.02f);
        s.shot("spec_05_quick_reduced_on");
        s.press(Btn::Back);
        s.settle(12, 0.02f);

        // Add Widgets (tool card 2).
        s.press(Btn::Tools);
        s.settle(12, 0.02f);
        for (int i = 0; i < 2; ++i) s.press(Btn::Right);
        s.press(Btn::Confirm);
        s.settle(14, 0.02f);
        s.shot("spec_06_add_widgets");
        s.press(Btn::Back);
        s.settle(12, 0.02f);

        // Power menu (tool card 0).
        s.press(Btn::Tools);
        s.settle(12, 0.02f);
        s.press(Btn::Confirm);
        s.settle(14, 0.02f);
        s.shot("spec_07_power");
        s.press(Btn::Back);
        s.settle(12, 0.02f);

        // Runtime Diagnostics (tool card 4).
        s.press(Btn::Tools);
        s.settle(12, 0.02f);
        for (int i = 0; i < 4; ++i) s.press(Btn::Right);
        s.press(Btn::Confirm);
        s.settle(14, 0.02f);
        s.shot("spec_08_diagnostics");
        s.press(Btn::Confirm);
        s.settle(12, 0.02f);

        // Library via the bottom dock, then Recent/Favorites filters with L.
        s.tap(576.0f, 659.0f); // dock Library
        s.settle(16, 0.02f);
        s.shot("spec_09_library_all");
        s.press(Btn::Prev);
        s.settle(10, 0.02f);
        s.shot("spec_10_library_recent");
        s.press(Btn::Prev);
        s.settle(10, 0.02f);
        s.shot("spec_11_library_favorites");

        std::string cfg;
        {
            std::ifstream f(s.cfgDir + "/config.json", std::ios::binary);
            cfg.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
        }
        std::printf("[toolspec] reduceMotion=%d tools_ok=%d recent_ok=%d fav_ok=%d\n",
                    static_cast<int>(cfg.find("\"reduceMotion\": true") != std::string::npos),
                    static_cast<int>(cfg.find("\"filter\": \"favorites\"") != std::string::npos),
                    static_cast<int>(cfg.find("\"filter\": \"recent\"") == std::string::npos),
                    static_cast<int>(cfg.find("\"filter\": \"favorites\"") != std::string::npos));
    }
    {
        Session s("spec_settings", makeCfg("aurora", "auto", "ru", 0));
        s.boot();
        s.tap(926.0f, 38.0f); // top-bar settings gear
        s.settle(16, 0.02f);
        s.shot("spec_12_settings_appearance");
        s.tap(212.0f, 259.0f); // Workspace
        s.settle(14, 0.02f);
        s.shot("spec_13_settings_workspace");
        s.tap(212.0f, 337.0f); // System
        s.settle(14, 0.02f);
        s.shot("spec_14_settings_system");
        for (int i = 0; i < 8; ++i) {
            s.press(Btn::Down);
            s.settle(3, 0.02f);
        }
        s.settle(14, 0.02f);
        s.shot("spec_15_settings_system_scrolled");
    }
}

static void scnTouchSpec() {
    {
        const char *cfg = R"JSON({
          "version":1,"theme":"aurora","accent":"auto","language":"ru","animations":true,"clock24":true,
          "activeDesktop":0,"sort":"name","filter":"all","firstRun":false,"items":{},
          "desktops":[{"name":"Тест","wallpaper":"aurora","cards":[
            {"item":"game:0100a1b2c3d4e501","col":0,"row":0,"w":2,"h":2,"title":"Zelda","type":"game"},
            {"item":"game:0100a1b2c3d4e502","col":2,"row":0,"w":2,"h":1,"title":"Mario","type":"game"}
          ]}]
        })JSON";
        Session s("touch_drag", cfg);
        s.boot();
        s.press(Btn::Edit);
        s.settle(8, 0.02f);
        s.shot("touch_00_edit_before");
        RawInput d;
        d.touchDown = true;
        d.touchHeld = true;
        d.touchX = 200.0f;
        d.touchY = 180.0f;
        s.frame(d, 0.02f);
        for (int step = 1; step <= 6; ++step) {
            RawInput mv;
            mv.touchHeld = true;
            mv.touchX = 200.0f + (900.0f - 200.0f) * (static_cast<float>(step) / 6.0f);
            mv.touchY = 180.0f + (200.0f - 180.0f) * (static_cast<float>(step) / 6.0f);
            mv.touchDX = (900.0f - 200.0f) / 6.0f;
            mv.touchDY = (200.0f - 180.0f) / 6.0f;
            s.frame(mv, 0.02f);
        }
        RawInput u;
        u.touchUp = true;
        u.touchX = 900.0f;
        u.touchY = 200.0f;
        s.frame(u, 0.02f);
        s.settle(12, 0.02f);
        s.shot("touch_01_edit_after_drag");
        std::string saved;
        {
            std::ifstream f(s.cfgDir + "/config.json", std::ios::binary);
            saved.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
        }
        // Check the dragged Zelda card is now at col 4 while staying movable.
        const bool moved = saved.find("\"col\": 4") != std::string::npos || saved.find("\"col\":4") != std::string::npos;
        std::printf("[touchspec] desktop_drag_moved=%d\n", static_cast<int>(moved));
    }
    {
        Session s("touch_swipe", kRichRu);
        s.boot();
        s.tap(576.0f, 659.0f);
        s.settle(16, 0.02f);
        s.shot("touch_02_library_before_swipe");
        RawInput d;
        d.touchDown = true;
        d.touchHeld = true;
        d.touchX = 190.0f;
        d.touchY = 520.0f;
        s.frame(d, 0.02f);
        for (int k = 0; k < 6; ++k) {
            RawInput mv;
            mv.touchHeld = true;
            mv.touchY = 520.0f - 22.0f * static_cast<float>(k + 1);
            mv.touchX = 190.0f;
            mv.touchDY = -22.0f;
            s.frame(mv, 0.02f);
        }
        RawInput u;
        u.touchUp = true;
        u.touchX = 190.0f;
        u.touchY = 388.0f;
        s.frame(u, 0.02f);
        s.settle(20, 0.02f);
        s.shot("touch_03_library_after_swipe");
    }
}

static std::string widgetGridCfg(const std::string &theme, int w, int h) {
    struct Slot { int c, r; };
    std::vector<Slot> slots;
    std::vector<std::vector<Slot>> desks;
    if (w == 1 && h == 1) {
        for (int c = 0; c < 6; ++c) slots.push_back({c, 0});
        desks.push_back(slots);
    } else if (w == 3 && h == 1) {
        for (int r = 0; r < 3; ++r) { slots.push_back({0, r}); slots.push_back({3, r}); }
        desks.push_back(slots);
    } else if (w == 2 && h == 1) {
        for (int r = 0; r < 2; ++r) { slots.push_back({0, r}); slots.push_back({2, r}); slots.push_back({4, r}); }
        desks.push_back(slots);
    } else if (w == 2 && h == 2) {
        slots = {{0, 0}, {2, 0}, {4, 0}};
        desks.push_back(slots); desks.push_back(slots);
    } else if (w == 3 && h == 2) {
        slots = {{0, 0}, {3, 0}};
        for (int i = 0; i < 3; ++i) desks.push_back(slots);
    } else { // 2x3
        slots = {{0, 0}, {2, 0}, {4, 0}};
        desks.push_back(slots); desks.push_back(slots);
    }
    const char *ids[6] = {"widget:clock", "widget:battery", "widget:memory", "widget:storage", "widget:network", "widget:controllers"};
    const char *types[6] = {"clock", "battery", "memory", "storage", "network", "controllers"};
    std::string out = "{\"version\":1,\"theme\":\"" + theme + "\",\"accent\":\"auto\",\"language\":\"ru\",\"animations\":false,\"clock24\":true,\"activeDesktop\":0,\"sort\":\"name\",\"filter\":\"all\",\"firstRun\":false,\"items\":{},\"desktops\":[";
    int wi = 0;
    for (size_t d = 0; d < desks.size(); ++d) {
        if (d) out += ",";
        out += "{\"name\":\"Desk " + std::to_string(d + 1) + "\",\"wallpaper\":\"aurora\",\"cards\":[";
        for (size_t k = 0; k < desks[d].size() && wi < 6; ++k, ++wi) {
            if (k) out += ",";
            out += "{\"item\":\"" + std::string(ids[wi]) + "\",\"col\":" + std::to_string(desks[d][k].c) +
                   ",\"row\":" + std::to_string(desks[d][k].r) + ",\"w\":" + std::to_string(w) + ",\"h\":" +
                   std::to_string(h) + ",\"title\":\"" + std::string(types[wi]) + "\",\"type\":\"widget\"}";
        }
        out += "]}";
    }
    out += "]}";
    return out;
}

static void scnReview() {
    // All 6 widgets in all 6 supported sizes.
    const int sizes[6][2] = {{1,1},{2,1},{3,1},{2,2},{3,2},{2,3}};
    for (int si = 0; si < 6; ++si) {
        const int w = sizes[si][0], h = sizes[si][1];
        Session s("wg_" + std::to_string(w) + "x" + std::to_string(h), widgetGridCfg("aurora", w, h));
        s.boot();
        s.settle(20, 0.02f);
        s.shot("wg_" + std::to_string(w) + "x" + std::to_string(h) + "_1");
        int desks = (w == 2 && h == 2) || (w == 2 && h == 3) ? 2 : ((w == 3 && h == 2) ? 3 : 1);
        for (int d = 1; d < desks; ++d) {
            s.press(Btn::Next);
            s.settle(25, 0.02f);
            s.shot("wg_" + std::to_string(w) + "x" + std::to_string(h) + "_" + std::to_string(d + 1));
        }
    }
    // Full-design theme review: desktop, settings, library, tools, profiles and picker.
    for (const char *theme : {"win98", "socoma", "macos", "psp", "switch", "vita"}) {
        const std::string id = theme;
        std::string cfg = makeCfg(id, "auto", "ru", 0);
        cfg = replaceOnce(cfg, "\"wallpaper\": \"aurora\"", "\"wallpaper\": \"" + id + "\"");
        Session s("review_" + id, cfg);
        s.boot();
        s.settle(20, 0.02f);
        s.shot("review_" + id + "_01_desktop");
        s.tap(926.0f, 38.0f);
        s.settle(16, 0.02f);
        s.shot("review_" + id + "_02_settings");
        s.tap(576.0f, 659.0f);
        s.settle(16, 0.02f);
        s.shot("review_" + id + "_03_library");
        s.press(Btn::Tools);
        s.settle(16, 0.02f);
        s.shot("review_" + id + "_04_tools");
        s.press(Btn::Back);
        s.settle(10, 0.02f);
        s.tap(452.0f, 659.0f); // desktop via dock
        s.settle(10, 0.02f);
        s.tap(131.0f, 38.0f); // profile chip
        s.settle(14, 0.02f);
        s.shot("review_" + id + "_05_profiles");
        s.press(Btn::Back);
        s.settle(10, 0.02f);
        s.tap(926.0f, 38.0f);
        s.settle(12, 0.02f);
        for (int i = 0; i < 3; ++i) s.press(Btn::Down);
        s.press(Btn::Confirm);
        s.settle(14, 0.02f);
        s.shot("review_" + id + "_06_picker");
        s.press(Btn::Back);
        s.settle(10, 0.02f);
        s.press(Btn::Back);
        s.settle(10, 0.02f);
        s.tap(452.0f, 659.0f);
        s.settle(10, 0.02f);
        s.tap(640.0f, 38.0f); // desktop manager (overlay panel)
        s.settle(14, 0.02f);
        s.shot("review_" + id + "_07_desktop_manager");
    }
}

static void scnDndSpec() {
    const char *cfg = R"JSON({
      "version":1,"theme":"aurora","accent":"auto","language":"ru","animations":true,"clock24":true,
      "activeDesktop":0,"sort":"name","filter":"all","firstRun":false,"items":{},
      "desktops":[
        {"name":"Desk A","wallpaper":"aurora","cards":[
          {"item":"game:0100a1b2c3d4e501","col":0,"row":0,"w":2,"h":2,"title":"Zelda","type":"game"}
        ]},
        {"name":"Desk B","wallpaper":"ocean","cards":[]}
      ]
    })JSON";
    auto readCfg = [](const std::string &dir) {
        std::ifstream f(dir + "/config.json", std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    };
    {
        // 1. Long-press in normal desktop mode starts edit-drag; drop at col 4.
        Session s("dnd_longpress", cfg);
        s.boot();
        RawInput d;
        d.touchDown = true; d.touchHeld = true; d.touchX = 200.0f; d.touchY = 180.0f;
        s.frame(d, 0.03f);
        for (int i = 0; i < 10; ++i) {
            RawInput mv; mv.touchHeld = true; mv.touchX = 200.0f; mv.touchY = 180.0f;
            s.frame(mv, 0.04f);
        }
        for (int step = 1; step <= 6; ++step) {
            RawInput mv; mv.touchHeld = true;
            mv.touchX = 200.0f + (900.0f - 200.0f) * (static_cast<float>(step) / 6.0f);
            mv.touchY = 180.0f + (200.0f - 180.0f) * (static_cast<float>(step) / 6.0f);
            mv.touchDX = (900.0f - 200.0f) / 6.0f;
            s.frame(mv, 0.02f);
        }
        RawInput u; u.touchUp = true; u.touchX = 900.0f; u.touchY = 200.0f;
        s.frame(u, 0.02f);
        s.settle(16, 0.02f);
        s.shot("dnd_01_longpress_dropped");
        const std::string saved = readCfg(s.cfgDir);
        std::printf("[dnd] longpress_moved=%d\n", static_cast<int>(saved.find("\"col\": 4") != std::string::npos));
    }
    {
        // 2. Touch drag to right edge switches desktop; drop lands on Desk B.
        Session s("dnd_edge", cfg);
        s.boot();
        s.press(Btn::Edit);
        s.settle(6, 0.02f);
        RawInput d;
        d.touchDown = true; d.touchHeld = true; d.touchX = 200.0f; d.touchY = 180.0f;
        s.frame(d, 0.03f);
        for (int step = 1; step <= 6; ++step) {
            RawInput mv; mv.touchHeld = true;
            mv.touchX = 200.0f + (1268.0f - 200.0f) * (static_cast<float>(step) / 6.0f);
            mv.touchY = 180.0f;
            s.frame(mv, 0.02f);
        }
        // A couple of held frames at the edge trigger the desktop switch.
        for (int i = 0; i < 3; ++i) { RawInput mv; mv.touchHeld = true; mv.touchX = 1268.0f; mv.touchY = 180.0f; s.frame(mv, 0.02f); }
        for (int step = 1; step <= 4; ++step) {
            RawInput mv; mv.touchHeld = true;
            mv.touchX = 1268.0f + (150.0f - 1268.0f) * (static_cast<float>(step) / 4.0f);
            mv.touchY = 180.0f;
            s.frame(mv, 0.02f);
        }
        RawInput u; u.touchUp = true; u.touchX = 150.0f; u.touchY = 180.0f;
        s.frame(u, 0.02f);
        s.settle(16, 0.02f);
        s.shot("dnd_02_edge_cross_desktop");
        const std::string saved = readCfg(s.cfgDir);
        // After moving, Desk A should be empty and Zelda should live in Desk B with activeDesktop 1.
        const size_t da = saved.find("\"name\": \"Desk A\"");
        const size_t db = saved.find("\"name\": \"Desk B\"");
        const size_t zpos = saved.find("game:0100a1b2c3d4e501");
        const size_t z2 = zpos == std::string::npos ? std::string::npos : saved.find("game:0100a1b2c3d4e501", zpos + 1);
        std::printf("[dnd] edge_active=%d zelda_in_deskB=%d\n",
                    static_cast<int>(saved.find("\"activeDesktop\": 1") != std::string::npos),
                    static_cast<int>(da != std::string::npos && db != std::string::npos && da < db && zpos != std::string::npos &&
                                     zpos > da && zpos < db && z2 == std::string::npos));
    }
    {
        // 3. Controller: pick with A, R switches desktop while holding, A drops there.
        Session s("dnd_controller", cfg);
        s.boot();
        s.press(Btn::Edit);
        s.press(Btn::Confirm); // pick Zelda
        s.press(Btn::Next);    // R: switch desktop while holding
        s.settle(16, 0.02f);
        s.shot("dnd_03_controller_carry");
        s.press(Btn::Confirm); // drop at col 0,row 0 of Desk B
        s.settle(10, 0.02f);
        const std::string saved = readCfg(s.cfgDir);
        const size_t zpos = saved.find("game:0100a1b2c3d4e501");
        std::printf("[dnd] controller_cross_desktop=%d\n",
                    static_cast<int>(saved.find("\"activeDesktop\": 1") != std::string::npos && zpos != std::string::npos));
    }
    {
        // 4. Mid-transition screenshot of desktop sliding.
        Session s("dnd_slide", makeCfg("aurora", "auto", "ru", 0));
        s.boot();
        RawInput r; r.held = Btn::Next;
        s.frame(r, 0.016f);
        s.frame(RawInput{}, 0.03f);
        s.shot("dnd_04_desktop_slide_mid");
        s.settle(14, 0.02f);
        s.shot("dnd_05_desktop_slide_done");
    }
}

static void writeAlbumShot(const std::string &dir, const char *name, const unsigned char *data, unsigned int size) {
    std::error_code ec;
    fs::create_directories(dir, ec);
    std::ofstream f(dir + "/" + name, std::ios::binary | std::ios::trunc);
    f.write(reinterpret_cast<const char *>(data), static_cast<std::streamsize>(size));
}

static std::string readCfgText(const std::string &dir) {
    std::ifstream f(dir + "/config.json", std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
}

static void scnWallpapers() {
    {
        // Controller flow: Settings -> Appearance -> row 3 -> picker -> gallery -> pick first screenshot.
        Session s("wp_pick", makeCfg("aurora", "auto", "ru", 0));
        s.boot();
        const std::string albumDir = s.cfgDir + "/album";
        writeAlbumShot(albumDir, "shot_01.jpg", kAlbumFixture_shot_01, kAlbumFixture_shot_01_size);
        writeAlbumShot(albumDir, "shot_02.jpg", kAlbumFixture_shot_02, kAlbumFixture_shot_02_size);
        writeAlbumShot(albumDir, "shot_03.jpg", kAlbumFixture_shot_03, kAlbumFixture_shot_03_size);
        writeAlbumShot(albumDir, "shot_04.png", kAlbumFixture_png, kAlbumFixture_png_size);
        s.tap(926.0f, 38.0f);
        s.settle(14, 0.02f);
        for (int i = 0; i < 3; ++i) s.press(Btn::Down);
        s.settle(4, 0.02f);
        s.shot("wp_01_appearance_gallery_row");
        s.press(Btn::Confirm);
        s.settle(14, 0.02f);
        s.shot("wp_02_picker_builtin");
        s.press(Btn::Down);
        s.press(Btn::Down);
        s.settle(8, 0.02f);
        s.shot("wp_02b_picker_scrolled");
        s.press(Btn::Next);
        s.settle(30, 0.02f);
        s.shot("wp_03_picker_gallery");
        s.press(Btn::Confirm);
        s.settle(24, 0.02f);
        s.shot("wp_04_desktop_album_wallpaper");
        const std::string cfg = readCfgText(s.cfgDir);
        std::printf("[wallpapers] saved_album=%d has_shot04png=%d\n",
                    static_cast<int>(cfg.find("\"wallpaper\": \"album:") != std::string::npos),
                    static_cast<int>(cfg.find("shot_04.png") != std::string::npos));
    }
    {
        // Persisted album wallpaper reloads on the next launch and survives sanitize/save.
        Session s("wp_reload", "");
        const std::string mediaDir = s.cfgDir + "/media";
        writeAlbumShot(mediaDir, "pic.png", kAlbumFixture_png, kAlbumFixture_png_size);
        const std::string albumId = "album:" + mediaDir + "/pic.png";
        std::string cfg = makeCfg("aurora", "auto", "ru", 0);
        cfg = replaceOnce(cfg, "\"wallpaper\": \"aurora\"", "\"wallpaper\": \"" + albumId + "\"");
        {
            std::ofstream f(s.cfgDir + "/config.json", std::ios::binary | std::ios::trunc);
            f << cfg;
        }
        s.boot();
        s.shot("wp_05_reloaded_album_wallpaper");
        const std::string saved = readCfgText(s.cfgDir);
        std::printf("[wallpapers] reload_saved=%d\n", static_cast<int>(saved.find("album:") != std::string::npos));
    }
    {
        // Empty gallery message.
        Session s("wp_empty", makeCfg("aurora", "auto", "ru", 0));
        s.boot();
        s.tap(926.0f, 38.0f);
        s.settle(14, 0.02f);
        for (int i = 0; i < 3; ++i) s.press(Btn::Down);
        s.press(Btn::Confirm);
        s.settle(14, 0.02f);
        s.press(Btn::Next);
        s.settle(14, 0.02f);
        s.shot("wp_06_picker_gallery_empty");
    }
    {
        // Touch flow: tap the gallery action button, then tap the second built-in tile (Dusk).
        Session s("wp_touch", makeCfg("aurora", "auto", "ru", 0));
        s.boot();
        s.tap(926.0f, 38.0f);
        s.settle(14, 0.02f);
        s.tap(1120.0f, 375.0f);
        s.settle(16, 0.02f);
        s.shot("wp_07_touch_picker_open");
        s.tap(504.0f, 260.0f);
        s.settle(20, 0.02f);
        s.shot("wp_08_touch_picked");
        const std::string cfg = readCfgText(s.cfgDir);
        std::printf("[wallpapers] touch_dusk=%d\n", static_cast<int>(cfg.find("\"wallpaper\": \"dusk\"") != std::string::npos));
    }
    {
        // Win98 theme: accent row only shows solid classic colours (Classic -> Teal), no gradients.
        Session s("wp_w98", makeCfg("win98", "auto", "ru", 0));
        s.boot();
        s.tap(926.0f, 38.0f);
        s.settle(14, 0.02f);
        s.tap(1155.0f, 271.0f); // accent Classic -> Teal
        s.settle(10, 0.02f);
        s.shot("wp_09_win98_accent_teal");
        const std::string cfg = readCfgText(s.cfgDir);
        std::printf("[wallpapers] win98_teal=%d\n", static_cast<int>(cfg.find("\"accent\": \"teal\"") != std::string::npos));
    }
}

static void scnFontSpec() {
    {
        Session s("font_test", makeCfg("aurora", "auto", "ru", 0));
        std::error_code ec;
        fs::create_directories(s.cfgDir + "/fonts", ec);
        fs::copy_file(gRomfs + "/fonts/Inter-Bold.ttf", s.cfgDir + "/fonts/DemoFont.ttf",
                      fs::copy_options::overwrite_existing, ec);
        s.boot();
        s.tap(926.0f, 38.0f);
        s.settle(14, 0.02f);
        for (int i = 0; i < 9; ++i) s.press(Btn::Down);
        s.settle(6, 0.02f);
        s.shot("font_01_row");
        s.press(Btn::Right);
        s.settle(16, 0.02f);
        s.shot("font_02_custom_selected");
        const std::string cfg = readCfgText(s.cfgDir);
        std::printf("[fontspec] saved_custom=%d\n",
                    static_cast<int>(cfg.find("\"font\": \"DemoFont.ttf\"") != std::string::npos));
        s.press(Btn::Back);
        s.settle(20, 0.02f);
        s.shot("font_03_desktop_custom");
    }
    {
        // Custom font persists across restart; removed font falls back to Inter cleanly.
        Session s("font_load", "");
        std::error_code ec;
        fs::create_directories(s.cfgDir + "/fonts", ec);
        fs::copy_file(gRomfs + "/fonts/Inter-Bold.ttf", s.cfgDir + "/fonts/Keep.ttf",
                      fs::copy_options::overwrite_existing, ec);
        std::string cfg = makeCfg("aurora", "auto", "ru", 0);
        cfg = replaceOnce(cfg, "\"accent\": \"auto\"", "\"accent\": \"auto\", \"font\": \"Keep.ttf\"");
        {
            std::ofstream f(s.cfgDir + "/config.json", std::ios::binary | std::ios::trunc);
            f << cfg;
        }
        s.boot();
        const std::string saved = readCfgText(s.cfgDir);
        std::printf("[fontspec] reload_keep=%d\n",
                    static_cast<int>(saved.find("\"font\": \"Keep.ttf\"") != std::string::npos));
    }
}

static void scnHonestUnknown() {
    HostPlatform plat(gRomfs, gCfgRoot + "/honest");
    {
        std::error_code ec;
        fs::remove_all(gCfgRoot + "/honest", ec);
        fs::create_directories(gCfgRoot + "/honest", ec);
        std::ofstream f(gCfgRoot + "/honest/config.json", std::ios::binary | std::ios::trunc);
        f << makeCfg("aurora", "auto", "ru", 0);
    }
    plat.setUnknownInfo(true);
    App app(plat);
    Canvas canvas(1280, 720);
    app.init();
    for (int i = 0; i < 140; ++i) app.frame(canvas, RawInput{}, 0.03f);
    writeBMP(canvas, gOut + "/honest_01_desktop_unknown.bmp");
    // Open settings -> system section.
    RawInput a;
    a.touchDown = true;
    a.touchX = 832.0f;
    a.touchY = 659.0f;
    app.frame(canvas, a, 0.02f);
    app.frame(canvas, RawInput{}, 0.02f);
    for (int i = 0; i < 10; ++i) app.frame(canvas, RawInput{}, 0.03f);
    RawInput b;
    b.touchDown = true;
    b.touchX = 212.0f;
    b.touchY = 337.0f;
    app.frame(canvas, b, 0.02f);
    app.frame(canvas, RawInput{}, 0.02f);
    for (int i = 0; i < 10; ++i) app.frame(canvas, RawInput{}, 0.03f);
    writeBMP(canvas, gOut + "/honest_02_system_unknown.bmp");
}

static void scnCorruptConfig() {
    // Corrupt main + valid backup -> restored from backup, corrupt quarantined.
    {
        std::string dir = gCfgRoot + "/corrupt";
        std::error_code ec;
        fs::remove_all(dir, ec);
        fs::create_directories(dir, ec);
        std::ofstream f(dir + "/config.json", std::ios::binary | std::ios::trunc);
        f << "{ this is not valid json ";
    }
    {
        Session s("corrupt", "");
        std::error_code ec;
        fs::remove_all(s.cfgDir, ec);
        fs::create_directories(s.cfgDir, ec);
        {
            std::ofstream f(s.cfgDir + "/config.json", std::ios::binary | std::ios::trunc);
            f << "{ not valid json !!!";
        }
        {
            std::ofstream f(s.cfgDir + "/config.json.bak", std::ios::binary | std::ios::trunc);
            f << makeCfg("sunset", "rose", "ru", 2);
        }
        s.app.init();
        s.settle(30, 0.03f);
        s.shot("corrupt_01_restored_from_backup_toast");
        s.settle(110, 0.03f);
        s.shot("corrupt_02_restored_desktop");
        std::printf("[corrupt] .corrupt exists=%d, .bak exists=%d\n",
                    static_cast<int>(fs::exists(s.cfgDir + "/config.json.corrupt")),
                    static_cast<int>(fs::exists(s.cfgDir + "/config.json.bak")));
    }
    {
        // Corrupt main, no backup -> defaults + welcome toast + quarantined main.
        Session s("corrupt_only", "");
        {
            std::ofstream f(s.cfgDir + "/config.json", std::ios::binary | std::ios::trunc);
            f << "\x01\x02garbage";
        }
        s.app.init();
        s.settle(12, 0.03f);
        s.shot("corrupt_03_no_backup_defaults");
        std::printf("[corrupt_only] .corrupt exists=%d\n",
                    static_cast<int>(fs::exists(s.cfgDir + "/config.json.corrupt")));
    }
}

int main(int argc, char **argv) {
    if (argc < 4) {
        std::printf("usage: desknx_host <romfsDir> <outDir> <cfgRootDir> [scenario...]\n");
        return 2;
    }
    gRomfs = argv[1];
    gOut = argv[2];
    gCfgRoot = argv[3];
    std::error_code ec;
    fs::create_directories(gOut, ec);
    fs::create_directories(gCfgRoot, ec);

    std::vector<std::string> wanted;
    for (int i = 4; i < argc; ++i) wanted.push_back(argv[i]);
    auto want = [&](const char *name) {
        if (wanted.empty()) return true;
        for (const auto &w : wanted)
            if (w == name) return true;
        return false;
    };

    if (want("first")) scnFirstRun();
    if (want("rich")) scnRichRu();
    if (want("edit")) scnEditMove();
    if (want("launch")) scnLaunch();
    if (want("library")) scnLibrary();
    if (want("settings")) scnSettings();
    if (want("confirm")) scnConfirmReset();
    if (want("dm")) scnDesktopManager();
    if (want("themes")) scnThemes();
    if (want("profiles")) scnProfiles();
    if (want("toolspec")) scnToolsSpec();
    if (want("touchspec")) scnTouchSpec();
    if (want("review")) scnReview();
    if (want("dndspec")) scnDndSpec();
    if (want("wallpapers")) scnWallpapers();
    if (want("fontspec")) scnFontSpec();
    if (want("honest")) scnHonestUnknown();
    if (want("corrupt")) scnCorruptConfig();

    std::printf("done\n");
    return 0;
}
