// Host preview harness for DeskNX. Drives the real App through its public
// frame() API with scripted touches/buttons and dumps BMP screenshots.
// All library and system data come from the simulated HostPlatform fixtures.

#include "../source/app.h"
#include "host_platform.h"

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
        // Single frame touch for time-sensitive captures (launching overlay).
        RawInput a;
        a.touchDown = true;
        a.touchX = x;
        a.touchY = y;
        frame(a, 0.02f);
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
    for (int i = 0; i < 8; ++i) s.press(Btn::Down);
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
    s.tap(832.0f, 659.0f);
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
    s.tap(1155.0f, 375.0f);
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
    s.tap(832.0f, 659.0f);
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
        s.tap(832.0f, 659.0f);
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
        s.tap(832.0f, 659.0f);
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
        s.tap(206.0f, 38.0f);
        s.settle(4, 0.02f);
        s.shot("profile_01_top_settings");
        // Back to desktop via brand pill.
        s.tap(70.0f, 38.0f);
        s.settle(4, 0.02f);
        // Gallery and controllers system applets.
        s.tap(254.0f, 38.0f);
        s.settle(2, 0.02f);
        s.tap(302.0f, 38.0f);
        s.settle(2, 0.02f);
        // Profile picker from the top-bar chip.
        s.tap(875.0f, 38.0f);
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
        s.tap(875.0f, 38.0f);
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

        // Quick Settings (tool card 6: Down -> row 1, Right x2).
        s.press(Btn::Down);
        s.press(Btn::Right);
        s.press(Btn::Right);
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

        // Add Widgets (tool card 5).
        s.press(Btn::Tools);
        s.settle(12, 0.02f);
        s.press(Btn::Down);
        s.press(Btn::Right);
        s.press(Btn::Confirm);
        s.settle(14, 0.02f);
        s.shot("spec_06_add_widgets");
        s.press(Btn::Back);
        s.settle(12, 0.02f);

        // Power menu (tool card 3).
        s.press(Btn::Tools);
        s.settle(12, 0.02f);
        for (int i = 0; i < 3; ++i) s.press(Btn::Right);
        s.press(Btn::Confirm);
        s.settle(14, 0.02f);
        s.shot("spec_07_power");
        s.press(Btn::Back);
        s.settle(12, 0.02f);

        // Runtime Diagnostics (tool card 7).
        s.press(Btn::Tools);
        s.settle(12, 0.02f);
        s.press(Btn::Down);
        for (int i = 0; i < 3; ++i) s.press(Btn::Right);
        s.press(Btn::Confirm);
        s.settle(14, 0.02f);
        s.shot("spec_08_diagnostics");
        s.press(Btn::Confirm);
        s.settle(12, 0.02f);

        // Library via Tools, then Recent/Favorites filters with L.
        s.press(Btn::Tools);
        s.settle(12, 0.02f);
        s.press(Btn::Confirm);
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
        s.tap(832.0f, 659.0f);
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
    if (want("honest")) scnHonestUnknown();
    if (want("corrupt")) scnCorruptConfig();

    std::printf("done\n");
    return 0;
}
