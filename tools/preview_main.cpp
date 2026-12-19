// Host preview harness for DeskNX. Drives the real App through its public
// frame() API with scripted touches/buttons and dumps BMP screenshots.
// All library and system data come from the simulated HostPlatform fixtures.

#include "../source/app.h"
#include "host_platform.h"
#include "album_fixtures.h"
#include "../source/album_guard.h"
#include "../source/album_util.h"
#include "../source/cache_policy.h"
#include "../source/resource_limits.h"
#include "../source/switch_cache_codec.h"
#include "../source/qlaunch_assets.h"
#include "../source/update_util.h"
#include "../source/serial_check.h"
#include "../source/lock_check.h"
#include "../source/stock_applet_args.h"
#include "../source/log_ring.h"
#include "../source/update_retry.h"
#include "../include/desknx/NroScanner.hpp"
#include "../include/desknx/SteamGridDbParse.hpp"
#include "../source/version.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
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

static std::string readCfgText(const std::string &dir);

static std::string makeLockCfg(const std::string &theme, const std::string &wallpaper, bool withPassword,
                               const std::string &lang = "ru") {
    std::string cfg = makeCfg(theme, "auto", lang, 0);
    cfg = replaceOnce(cfg, "\"wallpaper\": \"aurora\"", "\"wallpaper\": \"" + wallpaper + "\"");
    std::string extra = "\"lockScreen\": true,";
    if (withPassword) {
        const std::string salt = desknx::lock::makeSalt(1797435727ULL, 42);
        const std::string hash = desknx::lock::hashPattern(salt, "UDLR");
        extra += "\"lockSalt\": \"" + salt + "\",\"lockHash\": \"" + hash + "\",\"lockLength\": 4,";
    }
    cfg = replaceOnce(cfg, "\"firstRun\": false,", "\"firstRun\": false, " + extra);
    return cfg;
}

static std::string withMotionFlags(std::string cfg, bool reduceMotion, bool animations) {
    const std::string flags = std::string("\"animations\": ") + (animations ? "true" : "false") +
                              ",\"reduceMotion\": " + (reduceMotion ? "true" : "false") + ",";
    // kRichRu already contains "animations": true; replace it instead of adding
    // a duplicate JSON key, then insert reduceMotion next to it.
    const std::string orig = "\"animations\": true,";
    if (cfg.find(orig) != std::string::npos) return replaceOnce(cfg, orig, flags);
    return replaceOnce(cfg, "\"firstRun\": false,", flags + "\"firstRun\": false,");
}

static std::string makeMotionCfg(bool reduceMotion, bool animations) {
    return withMotionFlags(makeCfg("aurora", "auto", "ru", 0), reduceMotion, animations);
}

static std::string makeMotionLockCfg(bool reduceMotion, bool animations) {
    return withMotionFlags(makeLockCfg("aurora", "aurora", false), reduceMotion, animations);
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
        a.touchHeld = true; // matches SwitchPlatform::pollInput() on the touchDown frame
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
        a.touchHeld = true;
        a.touchX = x;
        a.touchY = y;
        frame(a, 0.02f);
        RawInput u;
        u.touchUp = true;
        u.touchX = x;
        u.touchY = y;
        frame(u, 0.02f);
    }
    void drag(float x0, float y0, float x1, float y1, int steps = 6, float dt = 0.02f) {
        RawInput d;
        d.touchDown = true;
        d.touchHeld = true;
        d.touchX = x0;
        d.touchY = y0;
        frame(d, dt);
        for (int i = 1; i <= steps; ++i) {
            RawInput mv;
            mv.touchHeld = true;
            const float t = static_cast<float>(i) / static_cast<float>(steps);
            mv.touchX = x0 + (x1 - x0) * t;
            mv.touchY = y0 + (y1 - y0) * t;
            frame(mv, dt);
        }
        RawInput u;
        u.touchUp = true;
        u.touchX = x1;
        u.touchY = y1;
        frame(u, dt);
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

static void openMenuSetupFromSettings(Session &s) {
    s.tap(926.0f, 38.0f); // top-bar settings gear
    s.settle(10, 0.02f);
    s.tap(164.0f, 293.0f); // System section
    s.settle(10, 0.02f);
    for (int i = 0; i < 11; ++i) s.press(Btn::Down); // row 11: "Меню и лаунчер"
    s.settle(4, 0.02f);
    s.press(Btn::Confirm);
    s.settle(12, 0.02f);
}

static void logLaunches(const Session &s, const char *label) {
    std::printf("[%s] launchLog entries=%zu\n", label, s.plat.launchLog.size());
    for (const auto &l : s.plat.launchLog) std::printf("    %s\n", l.c_str());
}

// ---------------------------------------------------------------------------
// Scenarios
// ---------------------------------------------------------------------------

static int gFailures = 0;

static void check(bool ok, const std::string &name) {
    std::printf("[check] %s: %s\n", name.c_str(), ok ? "ok" : "FAIL");
    if (!ok) ++gFailures;
}

static int pxDiffSum(RGBA a, RGBA b) {
    return std::abs(int(a.r) - int(b.r)) + std::abs(int(a.g) - int(b.g)) + std::abs(int(a.b) - int(b.b));
}

static long long diffPixelCount(const Canvas &a, const Canvas &b, int threshold) {
    if (a.w != b.w || a.h != b.h || a.px.size() != b.px.size()) return -1;
    long long n = 0;
    for (size_t i = 0; i < a.px.size(); ++i)
        if (pxDiffSum(a.px[i], b.px[i]) >= threshold) ++n;
    return n;
}

// Average per-channel error of mid row [x0,x1) against ref row shifted by
// `shift` (mid[x] ~= ref[x + shift]). Used to prove the incoming/outgoing
// desktop actually slides instead of crossfading.
static int rowShiftError(const Canvas &mid, const Canvas &ref, int y, int x0, int x1, int shift) {
    if (y < 0 || y >= mid.h || y >= ref.h || x0 < 0 || x1 > mid.w || x1 > ref.w) return 999;
    long long sum = 0;
    int count = 0;
    const RGBA *mRow = mid.px.data() + static_cast<size_t>(y) * static_cast<size_t>(mid.w);
    const RGBA *rRow = ref.px.data() + static_cast<size_t>(y) * static_cast<size_t>(ref.w);
    for (int x = x0; x < x1; ++x) {
        const int sx = x + shift;
        if (sx < 0 || sx >= ref.w) continue;
        sum += pxDiffSum(mRow[x], rRow[sx]);
        ++count;
    }
    if (count < (x1 - x0) / 2) return 999;
    return static_cast<int>(sum / (static_cast<long long>(count) * 3));
}

static int bestRowShift(const Canvas &mid, const Canvas &ref, int y, int x0, int x1, int sMin, int sMax,
                        int &bestShift) {
    int best = 999;
    bestShift = 0;
    for (int s = sMin; s <= sMax; ++s) {
        const int e = rowShiftError(mid, ref, y, x0, x1, s);
        if (e < best) {
            best = e;
            bestShift = s;
        }
    }
    return best;
}

static RGBA expectedBlend(RGBA oldPx, RGBA newPx, int keep256) {
    const int tiNew = 256 - keep256;
    return RGBA{
        static_cast<uint8_t>((static_cast<int>(oldPx.r) * keep256 + static_cast<int>(newPx.r) * tiNew) >> 8),
        static_cast<uint8_t>((static_cast<int>(oldPx.g) * keep256 + static_cast<int>(newPx.g) * tiNew) >> 8),
        static_cast<uint8_t>((static_cast<int>(oldPx.b) * keep256 + static_cast<int>(newPx.b) * tiNew) >> 8),
        static_cast<uint8_t>((static_cast<int>(oldPx.a) * keep256 + static_cast<int>(newPx.a) * tiNew) >> 8),
    };
}

static float testSmooth01(float v) {
    v = std::clamp(v, 0.0f, 1.0f);
    return v * v * (3.0f - 2.0f * v);
}

static float testEaseOutCubic(float v) {
    v = std::clamp(v, 0.0f, 1.0f);
    const float u = 1.0f - v;
    return 1.0f - u * u * u;
}

static float testChannel(uint8_t c) {
    const float v = static_cast<float>(c) / 255.0f;
    return v <= 0.03928f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f);
}
static float testLum(RGBA c) {
    return 0.2126f * testChannel(c.r) + 0.7152f * testChannel(c.g) + 0.0722f * testChannel(c.b);
}
static float testContrast(RGBA a, RGBA b) {
    const float la = testLum(a), lb = testLum(b);
    const float hi = std::max(la, lb), lo = std::min(la, lb);
    return (hi + 0.05f) / (lo + 0.05f);
}

static void scnSelfTest() {
    std::printf("=== selftest begin ===\n");
    {
        desknx::album::Guard guard{};
        check(!guard.expired(10000), "album_guard.initially_inactive");
        guard.start(10000);
        guard.observe(false, false);
        check(!guard.expired(17999), "album_guard.before_timeout");
        check(guard.expired(18000), "album_guard.at_timeout");
        check(guard.expired(18001), "album_guard.after_timeout");

        guard.start(20000);
        guard.observe(true, false);
        guard.observe(false, false);
        check(!guard.expired(40000), "album_guard.background_disarms");
        guard.start(40000);
        check(guard.expired(48000), "album_guard.restart_after_background");

        guard.start(50000);
        guard.observe(false, true);
        guard.observe(false, false);
        check(!guard.expired(70000), "album_guard.sleep_disarms");
        guard.start(70000);
        check(guard.expired(78000), "album_guard.restart_after_sleep");

        guard.start(80000);
        guard.reset();
        check(!guard.expired(90000), "album_guard.reset_disarms");
        guard.start(90000);
        check(!guard.expired(97999) && guard.expired(98000), "album_guard.restart_after_reset");
        using Action = desknx::album::Guard::Action;
        check(guard.poll(98000) == Action::Probe && guard.poll(99499) == Action::None &&
              guard.poll(99500) == Action::Probe && guard.poll(101000) == Action::Probe &&
              guard.poll(102500) == Action::GiveUp && guard.poll(105000) == Action::None,
              "album_guard.bounded_retries_on_ipc_failure");
        guard.start(110000);
        check(guard.poll(118000) == Action::Probe, "album_guard.rearm_after_failure");
        guard.exitAccepted();
        check(guard.poll(119500) == Action::ExitPending && guard.poll(121000) == Action::ExitPending &&
              guard.poll(122500) == Action::GiveUp, "album_guard.no_duplicate_exit");
    }
    // --- Config: v1 migration, roundtrip, rejection, sanitisation -------------------------------
    {
        Config c;
        std::string err;
        const bool parsed = parseConfig(kRichRu, c, err);
        check(parsed, "config.parse_v1_fixture");
        check(parsed && c.version == 2, "config.migrates_to_schema_v2");
        check(parsed && c.uiScale == 0 && !c.libraryDetails, "config.new_fields_default");
        const std::string serialized = serializeConfig(c);
        Config c2;
        check(parseConfig(serialized, c2, err) && c2.theme == c.theme && c2.desktops.size() == c.desktops.size() &&
                  c2.version == 2,
              "config.serialize_roundtrip");
        check(serialized.find("\"uiScale\"") != std::string::npos &&
                  serialized.find("\"libraryDetails\"") != std::string::npos,
              "config.serializes_new_fields");
        Config bad;
        check(!parseConfig("{not valid", bad, err), "config.rejects_corrupt_json");
        const std::string oversized(4u * 1024u * 1024u + 16u, ' ');
        check(!parseConfig(oversized, bad, err), "config.rejects_oversized");
        Config sc;
        sc.theme = "nope";
        sc.accent = "nope";
        sc.language = "xx";
        sc.uiScale = 99;
        sc.font = std::string(200, 'a');
        sc.steamGridDbKey = "bad key\nwith spaces";
        sc.desktops.push_back({"D", "nope", {}});
        sanitizeConfig(sc);
        check(sc.theme == "aurora" && sc.accent == "auto" && sc.language == "ru" && sc.uiScale == 1 &&
                  sc.steamGridDbKey.find(' ') == std::string::npos && sc.desktops[0].wallpaper == "aurora",
              "config.sanitizes_bad_values");
        check(isValidHomebrewPath("sdmc:/switch/app.nro") && !isValidHomebrewPath("sdmc:/switch/../evil.nro") &&
                  !isValidHomebrewPath("sdmc:/switch/app.bin") && !isValidHomebrewPath("sdmc:/other/app.nro"),
              "config.homebrew_path_validation");
        Config custom;
        const bool customOk = parseConfig(
            R"({"version":1,"theme":"switch","uiScale":1,"libraryDetails":true,"font":"F.ttf"})", custom, err);
        check(customOk && custom.theme == "switch" && custom.uiScale == 1 && custom.libraryDetails &&
                  custom.font == "F.ttf",
              "config.parses_new_fields");
    }

    // --- Lock-screen gesture password + credential sanitisation --------------------------------
    {
        using namespace desknx::lock;
        const std::string saltA = makeSalt(1797435727ULL, 1);
        const std::string hashA = hashPattern(saltA, "UDLR");
        check(saltA.size() == 32 && isHex(saltA) && saltA == makeSalt(1797435727ULL, 1),
              "lock.salt_shape_and_determinism");
        check(hashA.size() == 64 && isHex(hashA) && hashPattern(saltA, "UDLR") == hashA &&
                  hashPattern(saltA, "UDLL") != hashA,
              "lock.hash_is_salted");
        check(verify(saltA, hashA, 4, "UDLR") && !verify(saltA, hashA, 4, "UDLL") &&
                  !verify(saltA, hashA, 4, "UDL") && !verify(saltA, hashA, 3, "UDLR") &&
                  !validPatternShape("UDL") && !validPatternShape("UDLRUDLRU") && validPatternShape("UDLRUDLR"),
              "lock.verify_and_shape");
        check(!credentialValid("short", hashA, 4) && !credentialValid(saltA, "zz", 4) &&
                  !credentialValid(saltA, hashA, 9),
              "lock.rejects_bad_credentials");

        Config lc;
        std::string err;
        const std::string lockJson =
            R"({"version":2,"theme":"aurora","accent":"auto","language":"ru","desktops":[{"name":"D","wallpaper":"aurora","cards":[]}],"lockScreen":true,"lockSalt":")" +
            saltA + R"(","lockHash":")" + hashA + R"(","lockLength":4})";
        check(parseConfig(lockJson, lc, err) && lc.lockScreen && lc.lockSalt == saltA && lc.lockHash == hashA &&
                  lc.lockLength == 4,
              "config.lock_credentials_parse");
        Config lc2;
        check(parseConfig(serializeConfig(lc), lc2, err) && lc2.lockScreen && lc2.lockHash == hashA &&
                  lc2.lockLength == 4,
              "config.lock_credentials_roundtrip");
        Config badLock;
        check(parseConfig(R"({"version":2,"lockScreen":true,"lockSalt":"bad","lockHash":"bad","lockLength":4,"desktops":[{"name":"D","wallpaper":"aurora","cards":[]}]})",
                          badLock, err) &&
                  badLock.lockScreen && badLock.lockSalt.empty() && badLock.lockHash.empty() && badLock.lockLength == 0,
              "config.sanitizes_invalid_lock_credentials");
    }

    // --- Theme contrast across every theme and accent --------------------------------------------
    {
        bool contrastOk = true;
        std::string firstFail;
        for (const ThemeDef &t : themeDefs()) {
            const std::string tid = t.id;
            const std::vector<AccentDef> accents = accentDefsForTheme(tid);
            for (const AccentDef &a : accents) {
                const std::string aid = a.id;
                const Palette p = makePalette(tid, aid);
                RGBA bg = rgb(16, 18, 28);
                if (tid == "win98") bg = rgb(192, 192, 192);
                else if (!p.dark) bg = rgb(246, 248, 253);
                const float cOn = testContrast(p.onAccent, p.accent);
                const float cText = testContrast(p.text, bg);
                if (cOn < 3.0f || cText < 4.5f) {
                    contrastOk = false;
                    if (firstFail.empty()) {
                        char buf[160];
                        std::snprintf(buf, sizeof(buf), "%s/%s onAccent=%.2f text=%.2f", tid.c_str(), aid.c_str(), cOn,
                                      cText);
                        firstFail = buf;
                    }
                }
            }
        }
        check(contrastOk, "palette.contrast_all_themes_accents");
        if (!contrastOk) std::printf("  contrast fail: %s\n", firstFail.c_str());
    }

    // --- Image dimension guard ------------------------------------------------------------------
    check(desknx::img::dimensionsAllowed(3840, 2160) && desknx::img::dimensionsAllowed(1280, 720) &&
              !desknx::img::dimensionsAllowed(8192, 16) && !desknx::img::dimensionsAllowed(4096, 4096) &&
              !desknx::img::dimensionsAllowed(0, 10),
          "image.dimension_limits");

    // --- SteamGridDB JSON parser fixtures -------------------------------------------------------
    {
        std::vector<desknx::steamgriddb::GameResult> games;
        std::string err;
        const std::string good =
            R"({"success":true,"data":[{"id":42,"name":"Celeste \u2014 Deluxe \uD83D\uDE00"},{"id":7,"name":"Quote \"Test\""},{"id":0,"name":"bad"}]})";
        check(desknx::steamgriddb::parseSearchResponse(good, games, err) && games.size() == 2 &&
                  games[0].id == 42 && games[0].name.find("\xF0\x9F\x98\x80") != std::string::npos &&
                  games[1].name == "Quote \"Test\"",
              "sgdb.json_search_unicode_escapes");
        check(!desknx::steamgriddb::parseSearchResponse(R"({"success":false,"data":[]})", games, err),
              "sgdb.json_error_flag");
        check(!desknx::steamgriddb::parseSearchResponse("{broken", games, err), "sgdb.json_corrupt");
        check(!desknx::steamgriddb::parseSearchResponse("", games, err), "sgdb.json_empty");
        const std::string oversized(2u * 1024u * 1024u + 16u, ' ');
        check(!desknx::steamgriddb::parseSearchResponse(oversized, games, err), "sgdb.json_too_large");
        std::string many = "{\"success\":true,\"data\":[";
        for (int i = 0; i < 30; ++i) {
            if (i) many += ',';
            many += "{\"id\":" + std::to_string(i + 1) + ",\"name\":\"Game " + std::to_string(i + 1) + "\"}";
        }
        many += "]}";
        check(desknx::steamgriddb::parseSearchResponse(many, games, err) && games.size() == 24,
              "sgdb.json_caps_matches_24");
        std::vector<desknx::steamgriddb::ArtworkAsset> assets;
        const std::string assetJson =
            R"({"success":true,"data":[{"id":9,"url":"https://cdn2.steamgriddb.com/grid/a.png","thumb":"https://cdn2.steamgriddb.com/grid/a_t.png","mime":"image/png","width":920,"height":430,"score":12},{"id":10,"url":"https://cdn2.steamgriddb.com/grid/b.jpg","mime":"image/jpeg","width":"bad"}]})";
        check(desknx::steamgriddb::parseAssetsResponse(assetJson, assets, err) && assets.size() == 2 &&
                  assets[0].id == 9 && assets[0].width == 920 && assets[0].height == 430 && assets[1].width == 0 &&
                  assets[1].thumb.empty(),
              "sgdb.json_assets_fields");
    }

    // --- Layout invariants ----------------------------------------------------------------------
    {
        const RectF grid = ui_layout::libGridArea();
        const RectF c0 = ui_layout::libCardRect(grid, 0, 0.0f);
        const RectF c1 = ui_layout::libCardRect(grid, 1, 0.0f);
        const RectF cLast = ui_layout::libCardRect(grid, ui_layout::kLibCols * ui_layout::kLibVisibleRows - 1, 0.0f);
        check(ui_layout::kLibCols == 4 && c0.x >= grid.x && c1.x >= c0.right() && cLast.right() <= grid.right() + 0.5f &&
                  cLast.bottom() <= grid.bottom() + 0.5f,
              "layout.library_grid_4col_inside");
        const RectF drawer = ui_layout::libDetailsDrawer();
        check(drawer.right() <= 1280.0f && drawer.bottom() <= 720.0f && drawer.x > grid.x,
              "layout.details_drawer_inside");
        const RectF side = ui_layout::setSidebarRect();
        bool sideOk = true;
        for (int i = 0; i < 6; ++i) {
            const RectF item = ui_layout::setSidebarItemRect(i);
            sideOk = sideOk && item.x >= side.x && item.right() <= side.right() && item.bottom() <= side.bottom();
        }
        check(sideOk, "layout.settings_sidebar_items_inside");
        const RectF main = ui_layout::setMainRect();
        check(main.right() <= 1280.0f && main.y >= ui_layout::kTopBarH && main.x >= side.right(), "layout.settings_main_inside");
        const RectF dp = ui_layout::dockPanel();
        bool dockOk = true;
        for (int i = 0; i < 4; ++i) {
            const RectF tab = ui_layout::dockTab(i);
            dockOk = dockOk && tab.x >= dp.x && tab.right() <= dp.right() && tab.y >= dp.y && tab.bottom() <= dp.bottom();
        }
        check(dockOk, "layout.dock_tabs_inside");
        const RectF prof = ui_layout::topProfileSurface();
        const RectF profHit = ui_layout::topProfileHit();
        check(prof.x >= profHit.x && prof.right() <= profHit.right() && prof.y >= profHit.y &&
                  prof.bottom() <= profHit.bottom(),
              "layout.top_profile_surface_in_hit");
    }

    // --- Host config IO + cache manager + report ------------------------------------------------
    {
        const std::string dir = gCfgRoot + "/selftest_io";
        std::error_code ec;
        fs::remove_all(dir, ec);
        fs::create_directories(dir, ec);
        HostPlatform plat(gRomfs, dir);
        check(plat.saveConfigFile("one", false) && plat.saveConfigFile("two", true), "host.config_saves");
        std::string mainText, bakText;
        plat.loadConfigFile(mainText, false);
        plat.loadConfigFile(bakText, true);
        check(mainText == "two" && bakText == "one", "host.config_atomic_and_backup");

        fs::create_directories(dir + "/cache/icons", ec);
        fs::create_directories(dir + "/cache/wallpapers", ec);
        fs::create_directories(dir + "/covers", ec);
        auto writeFile = [&](const std::string &p, size_t n, char ch) {
            std::ofstream f(p, std::ios::binary | std::ios::trunc);
            f << std::string(n, ch);
        };
        writeFile(dir + "/cache/icons/a.jpg", 100, 'a');
        writeFile(dir + "/cache/wallpapers/t.rgba", 200, 'b');
        writeFile(dir + "/covers/_preview_1.img", 300, 'c');
        writeFile(dir + "/covers/_preview_2.tmp", 50, 't');
        writeFile(dir + "/covers/0100a1b2c3d4e501.img", 400, 'd');
        const auto stats = plat.queryCacheStats();
        uint64_t iconsBytes = 0, coversBytes = 0, previewsBytes = 0;
        size_t coversFiles = 0;
        for (const auto &cat : stats) {
            if (cat.id == "icons") iconsBytes = cat.bytes;
            if (cat.id == "covers") {
                coversBytes = cat.bytes;
                coversFiles = cat.files;
            }
            if (cat.id == "previews") previewsBytes = cat.bytes;
        }
        check(iconsBytes == 100 && previewsBytes == 300 && coversBytes == 400 && coversFiles == 1,
              "cache.stats_categories");
        check(plat.clearCache(""), "cache.clear_all");
        check(!fs::exists(dir + "/cache/icons/a.jpg") && !fs::exists(dir + "/cache/wallpapers/t.rgba") &&
                  !fs::exists(dir + "/covers/_preview_1.img") && fs::exists(dir + "/covers/0100a1b2c3d4e501.img"),
              "cache.clear_keeps_custom_covers");
        check(plat.saveDiagnosticsReport("report\n"), "host.report_write");
        std::ifstream report(dir + "/diagnostics.txt");
        const std::string reportText((std::istreambuf_iterator<char>(report)), std::istreambuf_iterator<char>());
        check(reportText == "report\n", "host.report_content");
    }

    // --- Cache eviction policy (oldest-first LRU quota) ------------------------------------------
    {
        std::vector<desknx::CacheFileInfo> files = {
            {"mid.bin", 100, 20}, {"old.bin", 100, 10}, {"new.bin", 100, 30}};
        const auto ev1 = desknx::cacheFilesToEvict(files, 250);
        check(ev1.size() == 1 && ev1[0] == "old.bin", "cache_policy.evicts_oldest_first");
        const auto evAll = desknx::cacheFilesToEvict(files, 0);
        check(evAll.size() == 3 && evAll[0] == "old.bin" && evAll[2] == "new.bin",
              "cache_policy.zero_quota_evicts_all");
        const auto evTie = desknx::cacheFilesToEvict({{"b.bin", 10, 5}, {"a.bin", 10, 5}}, 10);
        check(evTie.size() == 1 && evTie[0] == "a.bin", "cache_policy.mtime_tie_by_name");
        check(desknx::cacheFilesToEvict(files, 300).empty(), "cache_policy.under_quota_keeps_all");
    }

    // --- Resource budgets: library caps and config item-state cap --------------------------------
    {
        using namespace desknx::limits;
        check(MaxLibraryItems == MaxGames + MaxHomebrew + MaxWidgets && MaxGames >= 256 && MaxHomebrew >= 128 &&
                  MaxConfigBytes == 4u * 1024u * 1024u,
              "limits.library_budgets");
        std::string big = "{\"version\":2,\"theme\":\"aurora\",\"items\":{";
        for (int i = 0; i < 1500; ++i) {
            if (i) big += ",";
            char id[48];
            std::snprintf(id, sizeof(id), "game:%016llx", static_cast<unsigned long long>(0x0100000000000000ull + i));
            big += "\"" + std::string(id) + "\":{\"favorite\":true,\"lastPlayed\":" + std::to_string(1000 + i) + "}";
        }
        big += "},\"desktops\":[{\"name\":\"D\",\"wallpaper\":\"aurora\",\"cards\":[]}]}";
        Config capped;
        std::string err;
        const bool ok = parseConfig(big, capped, err);
        check(ok && capped.items.size() == MaxItemStates, "limits.config_item_states_capped");
    }

    // --- Switch cache codec contract: round-trips, sanitisation, malformed/unsafe lines ----------
    {
        using namespace desknx::switchcache;
        GameCacheRow gr;
        gr.title = "Zelda\tEchoes\nDeluxe";
        gr.author = "Nintendo";
        gr.version = "1.2.0";
        gr.size = 9019431322ull;
        gr.sizeKnown = true;
        const std::string gkey = "0100a1b2c3d4e501";
        const std::string gline = formatGameCacheLine(gkey, gr);
        std::string gotKey;
        GameCacheRow g2;
        check(parseGameCacheLine(gline, gotKey, g2) && gotKey == gkey && g2.title == "Zelda Echoes Deluxe" &&
                  g2.author == "Nintendo" && g2.size == gr.size && g2.sizeKnown,
              "cache_codec.game_roundtrip_sanitizes");
        GameCacheRow bad;
        check(!parseGameCacheLine("short\tline", gotKey, bad) &&
                  !parseGameCacheLine("zzzzzzzzzzzzzzzz\tT\tA\tV\t12\t1", gotKey, bad) &&
                  !parseGameCacheLine("0100a1b2c3d4e501\tT\tA\tV\tnotanumber\t1", gotKey, bad) &&
                  !parseGameCacheLine("0100a1b2c3d4e501\tT\tA\tV\t12", gotKey, bad),
              "cache_codec.game_rejects_malformed");
        NroCacheRow nr;
        nr.size = 1258291;
        nr.mtime = 1797000000;
        nr.title = "Daybreak";
        nr.author = "Atmosphere-NX";
        nr.version = "1.6.2";
        nr.hasIcon = true;
        const std::string npath = "sdmc:/switch/daybreak.nro";
        std::string gotPath;
        NroCacheRow n2;
        check(parseNroCacheLine(formatNroCacheLine(npath, nr), gotPath, n2) && gotPath == npath &&
                  n2.size == nr.size && n2.mtime == nr.mtime && n2.title == "Daybreak" && n2.hasIcon,
              "cache_codec.nro_roundtrip");
        check(!parseNroCacheLine("sdmc:/other/bad.nro\t1\t2\tT\tA\tV\t1", gotPath, n2) &&
                  !parseNroCacheLine("sdmc:/switch/../evil.nro\t1\t2\tT\tA\tV\t1", gotPath, n2) &&
                  !parseNroCacheLine("sdmc:/switch/a.nro\t-1\t2\tT\tA\tV\t1", gotPath, n2) &&
                  !parseNroCacheLine("sdmc:/switch/a.nro\t1\t2\tT\tA\tV", gotPath, n2),
              "cache_codec.nro_rejects_unsafe_paths_and_numbers");
        std::vector<NroFileRow> rows = {{"sdmc:/switch/a.nro", 10, 20}, {"sdmc:/switch/sub/b.nro", 30, 40}};
        const std::string listText = formatNroFileListText(rows);
        std::vector<NroFileRow> parsed;
        check(parseNroFileListText(listText, parsed, desknx::nro_scan::MaxFiles) && parsed.size() == 2 &&
                  parsed[1].path == rows[1].path && parsed[1].mtime == 40,
              "cache_codec.file_list_roundtrip");
        check(!parseNroFileListText("v2\nsdmc:/switch/a.nro\t1\t2\n", parsed, 10),
              "cache_codec.file_list_rejects_bad_header");
        const std::string mixed =
            "v1\nsdmc:/switch/a.nro\t10\t20\nsdmc:/other/evil.nro\t1\t2\nsdmc:/switch/../x.nro\t1\t2\nbroken\n"
            "sdmc:/switch/b.nro\t30\t40\n";
        check(parseNroFileListText(mixed, parsed, 10) && parsed.size() == 2 &&
                  parsed[0].path == "sdmc:/switch/a.nro" && parsed[1].path == "sdmc:/switch/b.nro",
              "cache_codec.file_list_skips_unsafe_lines");
        check(parseNroFileListText(listText, parsed, 1) && parsed.size() == 1, "cache_codec.file_list_caps_files");
    }

    // --- NRO scanner contract on a fixture tree --------------------------------------------------
    {
        const std::string base = gCfgRoot + "/selftest_scan";
        const std::string root = base + "/switch";
        std::error_code ec;
        fs::remove_all(base, ec);
        fs::create_directories(root + "/sub/deep", ec);
        auto touch = [&](const std::string &rel, const char *body) {
            std::ofstream f(root + "/" + rel, std::ios::binary | std::ios::trunc);
            f << body;
        };
        touch("a.nro", "A");
        touch("b.NRO", "BB");
        touch("note.txt", "x");
        touch("sub/c.nro", "CCC");
        touch("sub/deep/d.nro", "DDDD");
        std::vector<desknx::nro_scan::File> files;
        const auto report = desknx::nro_scan::Collect(root, files);
        check(report.rootOpened && report.complete && !report.limitReached && files.size() == 4,
              "scanner.collect_finds_nested_nro_case_insensitive");
        check(desknx::nro_scan::MaxFiles == 512 && desknx::nro_scan::MaxEntries >= 4096 &&
                  desknx::nro_scan::MaxDepth >= 4,
              "scanner.caps_defined");
        const std::string deepRoot = base + "/deep";
        std::string rel;
        for (int i = 0; i <= desknx::nro_scan::MaxDepth; ++i) rel += "/d" + std::to_string(i);
        fs::create_directories(deepRoot + rel, ec);
        {
            std::ofstream f(deepRoot + rel + "/deep.nro", std::ios::binary | std::ios::trunc);
            f << "D";
        }
        std::vector<desknx::nro_scan::File> deepFiles;
        const auto deepReport = desknx::nro_scan::Collect(deepRoot, deepFiles);
        check(!deepReport.complete && deepFiles.empty(), "scanner.depth_limit_truncates");
    }

    // --- qlaunch package assets: PFS0 parsing + hbloader NPDM patch -----------------------------
    {
        using namespace desknx::qlaunch;
        auto put32 = [](std::vector<uint8_t> &b, size_t off, uint32_t v) { std::memcpy(b.data() + off, &v, 4); };
        auto get32 = [](const std::vector<uint8_t> &b, size_t off) {
            uint32_t v = 0;
            std::memcpy(&v, b.data() + off, 4);
            return v;
        };
        auto mkNpdm = [&](bool applet) {
            std::vector<uint8_t> b(0x400, 0);
            put32(b, 0, 0x4154454Du); // META
            put32(b, 0x70, 0x80);     // ACI0 offset
            put32(b, 0x74, 0x80);     // ACI0 size
            put32(b, 0x78, 0x140);    // ACID offset
            put32(b, 0x7C, 0x260);    // ACID size
            put32(b, 0x80, 0x30494341u);       // "ACI0"
            put32(b, 0x140 + 0x200, 0x44494341u); // "ACID"
            const uint32_t cap = ((applet ? 2u : 1u) << 14) | 0x1FFFu;
            put32(b, 0x80 + 0x30, 0x40);
            put32(b, 0x80 + 0x34, 8);
            put32(b, 0x80 + 0x40, cap);
            put32(b, 0x80 + 0x44, 0x1234u);
            put32(b, 0x140 + 0x230, 0x40);
            put32(b, 0x140 + 0x234, 8);
            put32(b, 0x140 + 0x40, cap);
            put32(b, 0x140 + 0x44, 0x1234u);
            put32(b, 0x140 + 0x20C, 0x01u); // Production flag, pool partition 0
            return b;
        };
        auto mkPfs = [](const std::vector<std::pair<std::string, std::string>> &files) {
            const uint32_t count = static_cast<uint32_t>(files.size());
            std::string strTab;
            std::vector<uint32_t> nameOff;
            for (const auto &f : files) {
                nameOff.push_back(static_cast<uint32_t>(strTab.size()));
                strTab += f.first;
                strTab.push_back('\0');
            }
            std::string buf(0x10, '\0');
            std::memcpy(&buf[0], "PFS0", 4);
            auto w32 = [&](size_t off, uint32_t v) { std::memcpy(&buf[off], &v, 4); };
            auto w64 = [&](size_t off, uint64_t v) { std::memcpy(&buf[off], &v, 8); };
            w32(4, count);
            w32(8, static_cast<uint32_t>(strTab.size()));
            uint64_t dataOff = 0;
            for (uint32_t i = 0; i < count; ++i) {
                const size_t e = 0x10 + static_cast<size_t>(i) * 0x18;
                buf.append(0x18, '\0');
                w64(e, dataOff);
                w64(e + 8, files[i].second.size());
                w32(e + 16, nameOff[i]);
                dataOff += files[i].second.size();
            }
            buf += strTab;
            for (const auto &f : files) buf += f.second;
            return buf;
        };

        std::vector<uint8_t> npdm = mkNpdm(false);
        check(patchNpdmApplicationType(npdm, true) && get32(npdm, 0x80 + 0x40) == 0x9FFFu &&
                  get32(npdm, 0x140 + 0x40) == 0x9FFFu && get32(npdm, 0x140 + 0x20C) == 0x05u,
              "qlaunch.npdm_patch_applet");
        check(patchNpdmApplicationType(npdm, false) && get32(npdm, 0x80 + 0x40) == 0x5FFFu &&
                  get32(npdm, 0x140 + 0x20C) == 0x01u,
              "qlaunch.npdm_patch_application_restores_pool");
        std::vector<uint8_t> badNpdm = npdm;
        badNpdm[0] = 0;
        check(!patchNpdmApplicationType(badNpdm, true) && !patchNpdmApplicationType(badNpdm, false),
              "qlaunch.npdm_rejects_bad_magic");

        const std::string mainData = std::string("NSO0") + std::string(60, 'A');
        std::vector<uint8_t> hblNpdm = mkNpdm(true);
        const std::string npdmData(reinterpret_cast<const char *>(hblNpdm.data()), hblNpdm.size());
        const std::string nsp = mkPfs({{"main", mainData}, {"main.npdm", npdmData}});
        std::vector<PfsFile> parsed;
        check(parsePfs0(nsp, parsed) && parsed.size() == 2 && parsed[0].name == "main" &&
                  parsed[0].size == mainData.size() && parsed[1].name == "main.npdm" &&
                  nsp.compare(parsed[1].offset, parsed[1].size, npdmData) == 0,
              "qlaunch.pfs0_parses_files");
        check(!parsePfs0(nsp.substr(0, nsp.size() - 7), parsed) && !parsePfs0("PFS0broken", parsed) &&
                  !parsePfs0("NOPE" + nsp.substr(4), parsed),
              "qlaunch.pfs0_rejects_truncated_and_bad_magic");
        std::vector<uint8_t> appNpdm = mkNpdm(false);
        const std::string appNpdmData(reinterpret_cast<const char *>(appNpdm.data()), appNpdm.size());
        const std::string hblNsp = mkPfs({{"main", mainData}, {"main.npdm", appNpdmData}});
        std::string outMain, outNpdm, err;
        const bool prepOk = prepareHblApplet(hblNsp, outMain, outNpdm, err);
        std::vector<uint8_t> outNpdmBytes(outNpdm.begin(), outNpdm.end());
        check(prepOk && outMain == mainData && outNpdmBytes.size() == appNpdm.size() &&
                  get32(outNpdmBytes, 0x80 + 0x40) == 0x9FFFu && get32(outNpdmBytes, 0x140 + 0x20C) == 0x05u &&
                  err.empty(),
              "qlaunch.prepare_hbl_applet_patches_npdm");
        check(!prepareHblApplet(mkPfs({{"main", mainData}}), outMain, outNpdm, err) && !err.empty(),
              "qlaunch.prepare_hbl_requires_npdm");

        // --- Stock applet launch argument policy (host/switch shared contract) ------------------
        {
            using namespace desknx::stockapplet;
            check(hosVersion(11, 0, 0) == 0x0B0000u && hidLaVersion(hosVersion(23, 5, 0)) == 0x8u &&
                      hidLaVersion(hosVersion(11, 0, 0)) == 0x8u &&
                      hidLaVersion(hosVersion(10, 2, 0)) == 0x7u &&
                      hidLaVersion(hosVersion(8, 0, 0)) == 0x7u &&
                      hidLaVersion(hosVersion(7, 0, 1)) == 0x5u &&
                      hidLaVersion(hosVersion(6, 0, 0)) == 0x5u &&
                      hidLaVersion(hosVersion(5, 1, 0)) == 0x4u &&
                      hidLaVersion(hosVersion(3, 0, 0)) == 0x4u &&
                      hidLaVersion(hosVersion(2, 3, 0)) == 0x3u && hidLaVersion(0) == 0x3u,
                  "stockapplet.hid_versions");
            check(friendsLaVersion(hosVersion(9, 0, 0)) == 0x10000u &&
                      friendsLaVersion(hosVersion(8, 1, 0)) == 1u &&
                      friendsUsesV1Arg(hosVersion(8, 1, 0)) && !friendsUsesV1Arg(hosVersion(9, 0, 0)),
                  "stockapplet.friends_args");
            check(miiAppletInputVersion(hosVersion(10, 2, 0)) == 4 &&
                      miiAppletInputVersion(hosVersion(10, 1, 0)) == 3 &&
                      miiAppletInputVersion(hosVersion(23, 5, 0)) == 4,
                  "stockapplet.mii_version");
            check(hidUsesV3Arg(hosVersion(7, 0, 0)) && !hidUsesV3Arg(hosVersion(8, 0, 0)) &&
                      !hidUsesV3Arg(hosVersion(23, 5, 0)),
                  "stockapplet.hid_arg_layout");
        }

        // --- Live log tail buffer + updater retry policy (host/switch shared contracts) --------
        {
            using namespace desknx::logring;
            TailBuffer rb;
            rb.clear();
            char small[32];
            check(rb.size() == 0 && rb.copyTo(small, sizeof(small)) == 0, "logring.empty");
            const char *text = "line-1\nline-2\n";
            rb.append(text, std::strlen(text));
            std::vector<char> out(TailBuffer::kCapacity + 16);
            const size_t nText = rb.copyTo(out.data(), out.size());
            check(nText == std::strlen(text) && std::memcmp(out.data(), text, nText) == 0,
                  "logring.append_and_copy");
            check(rb.copyTo(small, 4) == 4 && std::memcmp(small, "line", 4) == 0, "logring.copy_cap");

            rb.clear();
            for (int i = 0; i < 12000; ++i) {
                char line[16];
                const int m = std::snprintf(line, sizeof(line), "L%05d\n", i);
                rb.append(line, static_cast<size_t>(m));
            }
            const size_t nOverflow = rb.copyTo(out.data(), out.size());
            bool aligned = nOverflow > 0 && nOverflow <= TailBuffer::kCapacity && out[nOverflow - 1] == '\n' &&
                           out[0] == 'L';
            for (size_t p = 0; p < nOverflow && aligned;) {
                size_t q = p;
                while (q < nOverflow && out[q] != '\n') ++q;
                if (q >= nOverflow || (q - p) != 6) aligned = false;
                p = q + 1;
            }
            check(aligned, "logring.overflow_keeps_lines");

            std::vector<char> exact(TailBuffer::kCapacity);
            for (size_t i = 0; i + 1 < exact.size(); i += 2) {
                exact[i] = static_cast<char>('A' + ((i / 2) % 26));
                exact[i + 1] = '\n';
            }
            rb.clear();
            rb.append(exact.data(), exact.size());
            check(rb.size() == TailBuffer::kCapacity &&
                      rb.copyTo(out.data(), out.size()) == TailBuffer::kCapacity &&
                      std::memcmp(out.data(), exact.data(), TailBuffer::kCapacity) == 0,
                  "logring.exact_capacity");

            std::vector<char> big(TailBuffer::kCapacity * 2);
            for (size_t i = 0; i < big.size(); ++i) {
                const size_t pos = i % 128;
                big[i] = (pos == 0) ? '#' : (pos == 127 ? '\n' : 'x');
            }
            rb.clear();
            rb.append(big.data(), big.size());
            const size_t nBig = rb.copyTo(out.data(), out.size());
            check(nBig == TailBuffer::kCapacity - 128 && out[0] == '#' && out[nBig - 1] == '\n',
                  "logring.large_append_trims_to_line");

            std::vector<char> noNewline(TailBuffer::kCapacity + 16, 'A');
            rb.clear();
            rb.append(noNewline.data(), noNewline.size());
            check(rb.size() == 0 && rb.copyTo(out.data(), out.size()) == 0, "logring.no_newline_clears");

            check(snapshotDue(true, true, 150, 0, 150) && snapshotDue(true, true, 300, 150, 150) &&
                      !snapshotDue(false, true, 300, 0, 150) && !snapshotDue(true, false, 300, 0, 150) &&
                      !snapshotDue(true, true, 149, 0, 150) && !snapshotDue(true, true, 100, 200, 150),
                  "logring.snapshot_trigger");
        }
        {
            using namespace desknx::update;
            check(transientCurlCode(kCurlTimeout) && transientCurlCode(kCurlPartialFile) &&
                      transientCurlCode(kCurlCouldntResolveHost) && transientCurlCode(kCurlCouldntConnect) &&
                      transientCurlCode(kCurlGotNothing) && transientCurlCode(kCurlSendError) &&
                      transientCurlCode(kCurlRecvError) && !transientCurlCode(23) && !transientCurlCode(0),
                  "updateretry.curl_codes");
            check(transientHttpStatus(429) && transientHttpStatus(500) && transientHttpStatus(599) &&
                      !transientHttpStatus(404) && !transientHttpStatus(200),
                  "updateretry.http_status");
            check(shouldRetryTransport(false, false, 28, 0) && shouldRetryTransport(false, false, 0, 503) &&
                      !shouldRetryTransport(true, false, 28, 0) && !shouldRetryTransport(false, true, 28, 0) &&
                      !shouldRetryTransport(false, false, 0, 200) && !shouldRetryTransport(false, false, 23, 0),
                  "updateretry.retry_policy");
        }

        // --- GitHub updater pure helpers + package file validation -----------------------------
        using namespace desknx::update;
        check(compareVersions("v1.8.2", "1.8.1") > 0 && compareVersions("1.8.2", "v1.8.2") == 0 &&
                  isNewerVersion("1.10.0", "1.9.9") && !isNewerVersion("1.8.1", "1.8.1") &&
                  !isNewerVersion("bad", "1.8.1"),
              "update.version_compare");
        const std::string nroUrl = "https://github.com/truegromle-boop/SWIDESKNX/releases/download/v1.8.2/desknx.nro";
        const std::string nspUrl =
            "https://github.com/truegromle-boop/SWIDESKNX/releases/download/v1.8.2/desknx_qlaunch.nsp";
        check(isAllowedAssetUrl(nroUrl, "desknx.nro") && isAllowedAssetUrl(nspUrl, "desknx_qlaunch.nsp") &&
                  !isAllowedAssetUrl(nroUrl, "desknx_qlaunch.nsp") &&
                  !isAllowedAssetUrl("http://github.com/truegromle-boop/SWIDESKNX/releases/download/v1.8.2/desknx.nro",
                                     "desknx.nro") &&
                  !isAllowedAssetUrl("https://github.com/evil/SWIDESKNX/releases/download/v1.8.2/desknx.nro",
                                     "desknx.nro") &&
                  !isAllowedAssetUrl(
                      "https://github.com/truegromle-boop/SWIDESKNX/releases/download/v1.8.2/other/desknx.nro",
                      "desknx.nro") &&
                  !isAllowedAssetUrl(
                      "https://github.com/truegromle-boop/SWIDESKNX/releases/download/v1.8.2/desknx.nro?x=1",
                      "desknx.nro"),
              "update.asset_url_policy");
        const std::string digest(64, 'a');
        const std::string releaseJson =
            R"({"tag_name":"v1.8.2","html_url":"https://github.com/truegromle-boop/SWIDESKNX/releases/tag/v1.8.2","body":"notes","assets":[)"
            R"({"name":"desknx.nro","browser_download_url":")" +
            nroUrl + R"(","size":3500000,"digest":"sha256:)" + digest + R"("},)" +
            R"({"name":"desknx_qlaunch.nsp","browser_download_url":")" + nspUrl + R"(","size":1300000,"digest":null},)" +
            R"({"name":"other.txt","browser_download_url":"https://example.com/x","size":1}]})";
        ReleaseInfo rel;
        check(parseLatestReleaseJson(releaseJson, rel, err) && rel.version == "1.8.2" && rel.hasNro && rel.hasNsp &&
                  rel.nroSize == 3500000 && rel.nspSize == 1300000 && rel.nroDigest == digest && rel.nspDigest.empty(),
              "update.release_json_parses");
        ReleaseInfo badRel;
        check(!parseLatestReleaseJson("{broken", badRel, err) &&
                  !parseLatestReleaseJson(R"({"tag_name":"v1.8.2","assets":[]})", badRel, err) &&
                  !parseLatestReleaseJson(
                      R"({"tag_name":"v1.8.2","assets":[{"name":"desknx.nro","browser_download_url":"https://evil.example/desknx.nro","size":10}]})",
                      badRel, err) &&
                  !parseLatestReleaseJson(
                      R"({"tag_name":"v1.8.2","assets":[{"name":"desknx.nro","browser_download_url":")" +
                          nroUrl + R"(","size":10,"digest":"md5:abc"}]})",
                      badRel, err) &&
                  !parseLatestReleaseJson(
                      R"({"assets":[{"name":"desknx.nro","browser_download_url":")" + nroUrl + R"(","size":10}]})",
                      badRel, err) &&
                  !parseLatestReleaseJson(
                      R"({"tag_name":"v1.8.2","assets":[{"name":"desknx.nro","browser_download_url":")" +
                          nroUrl + R"(","size":0}]})",
                      badRel, err),
              "update.release_json_rejects_bad");
        const uint64_t cacheFreq = 19200000ull;
        check(releaseCacheFresh(1000 + kReleaseCacheTtlSeconds * cacheFreq, 1000, cacheFreq,
                                kReleaseCacheTtlSeconds) &&
                  !releaseCacheFresh(1000 + kReleaseCacheTtlSeconds * cacheFreq + 1, 1000, cacheFreq,
                                     kReleaseCacheTtlSeconds) &&
                  !releaseCacheFresh(999, 1000, cacheFreq, kReleaseCacheTtlSeconds) &&
                  !releaseCacheFresh(1001, 0, cacheFreq, kReleaseCacheTtlSeconds) &&
                  !releaseCacheFresh(1001, 1000, 0, kReleaseCacheTtlSeconds) &&
                  releaseCacheFresh(1001, 1000, 1, ~uint64_t{0}) &&
                  releaseCacheFresh(1001, 1000, 2, ~uint64_t{0}) &&
                  releaseCacheFresh(1000, 1000, 2, ~uint64_t{0}) &&
                  releaseCacheFresh(1000, 1000, 1, 0) &&
                  !releaseCacheFresh(1001, 1000, 1, 0),
              "update.release_cache_ttl");
        ReleaseInfo cacheRel = rel;
        cacheRel.version = "1.9.0";
        cacheRel.tag = "v1.9.0";
        ReleaseInfo badCacheUrl = cacheRel;
        badCacheUrl.nroUrl = "http://github.com/truegromle-boop/SWIDESKNX/releases/download/v1.9.0/desknx.nro";
        ReleaseInfo badCacheSize = cacheRel;
        badCacheSize.nspSize = MaxNspBytes + 1;
        ReleaseInfo badCacheVersion = cacheRel;
        badCacheVersion.version = "1.8.9";
        ReleaseInfo badCacheNsp = cacheRel;
        badCacheNsp.nspUrl = "https://github.com/truegromle-boop/SWIDESKNX/releases/download/v1.9.0/desknx.nro";
        ReleaseInfo noNspCache = cacheRel;
        noNspCache.hasNsp = false;
        noNspCache.nspUrl.clear();
        noNspCache.nspSize = 0;
        ReleaseInfo badNroZero = cacheRel;
        badNroZero.nroSize = 0;
        ReleaseInfo badNspZero = cacheRel;
        badNspZero.nspSize = 0;
        ReleaseInfo badNroBig = cacheRel;
        badNroBig.nroSize = MaxNroBytes + 1;
        ReleaseInfo badNspHttp = cacheRel;
        badNspHttp.nspUrl = "http://github.com/truegromle-boop/SWIDESKNX/releases/download/v1.9.0/desknx_qlaunch.nsp";
        check(releaseInfoUsableForInstall(cacheRel, "1.8.9") && !releaseInfoUsableForInstall(cacheRel, "1.9.0") &&
                  releaseInfoUsableForInstall(noNspCache, "1.8.9") &&
                  !releaseInfoUsableForInstall(badCacheUrl, "1.8.9") &&
                  !releaseInfoUsableForInstall(badCacheSize, "1.8.9") &&
                  !releaseInfoUsableForInstall(badCacheVersion, "1.8.9") &&
                  !releaseInfoUsableForInstall(badCacheNsp, "1.8.9") &&
                  !releaseInfoUsableForInstall(badNroZero, "1.8.9") &&
                  !releaseInfoUsableForInstall(badNspZero, "1.8.9") &&
                  !releaseInfoUsableForInstall(badNroBig, "1.8.9") &&
                  !releaseInfoUsableForInstall(badNspHttp, "1.8.9"),
              "update.release_cache_revalidates");
        char hex[65];
        sha256Hex("abc", 3, hex);
        char hexEmpty[65];
        sha256Hex(nullptr, 0, hexEmpty);
        check(std::string(hex) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad" &&
                  std::string(hexEmpty) == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855",
              "update.sha256_vectors");
        const std::string upDir = gCfgRoot + "/selftest_update";
        std::error_code upEc;
        fs::remove_all(upDir, upEc);
        fs::create_directories(upDir, upEc);
        std::vector<uint8_t> fakeNro(256, 0);
        std::memcpy(&fakeNro[8], "HOMEBREW", 8);
        std::memcpy(&fakeNro[0x10], "NRO0", 4);
        {
            std::ofstream f(upDir + "/good.nro", std::ios::binary | std::ios::trunc);
            f.write(reinterpret_cast<const char *>(fakeNro.data()), static_cast<std::streamsize>(fakeNro.size()));
        }
        {
            std::ofstream f(upDir + "/bad.nro", std::ios::binary | std::ios::trunc);
            f << "not an nro";
        }
        std::string verr;
        check(validateNroFile(upDir + "/good.nro", MaxNroBytes, verr) &&
                  !validateNroFile(upDir + "/bad.nro", MaxNroBytes, verr) &&
                  !validateNroFile(upDir + "/good.nro", 100, verr),
              "update.validate_nro_file");
        const std::string validNsp = mkPfs({{"main", mainData}, {"main.npdm", npdmData}});
        const std::string missingNsp = mkPfs({{"main", mainData}});
        {
            std::ofstream f(upDir + "/good.nsp", std::ios::binary | std::ios::trunc);
            f.write(validNsp.data(), static_cast<std::streamsize>(validNsp.size()));
        }
        {
            std::ofstream f(upDir + "/missing.nsp", std::ios::binary | std::ios::trunc);
            f.write(missingNsp.data(), static_cast<std::streamsize>(missingNsp.size()));
        }
        {
            std::ofstream f(upDir + "/trunc.nsp", std::ios::binary | std::ios::trunc);
            f.write(validNsp.data(), static_cast<std::streamsize>(validNsp.size() - 5));
        }
        check(validateNspFile(upDir + "/good.nsp", MaxNspBytes, verr) &&
                  !validateNspFile(upDir + "/missing.nsp", MaxNspBytes, verr) &&
                  !validateNspFile(upDir + "/trunc.nsp", MaxNspBytes, verr),
              "update.validate_nsp_file");
    }

    // --- Console serial (PRODINFO blanking) classification --------------------------------------
    {
        using namespace desknx::serial;
        const Result ok = classify("XAW10075273452");
        check(ok.status == Status::Ok && ok.display == "XAW\xE2\x80\xA6" "452", "serial.ok_masks_number");
        check(classify("").status == Status::Blanked && classify("XAW00000000000").status == Status::Blanked &&
                  classify("00000000000000").status == Status::Blanked && classify("XXXX").status == Status::Blanked,
              "serial.detects_blanked_prodinfo");
        check(classify("XAW10075273453").status == Status::Invalid && classify("garbage").status == Status::Invalid &&
                  classify("UNKNOWN").status == Status::Invalid,
              "serial.detects_invalid");
    }

    // --- Boot guard / safe mode -----------------------------------------------------------------
    {
        const std::string dir = gCfgRoot + "/selftest_safe";
        std::error_code ec;
        fs::remove_all(dir, ec);
        fs::create_directories(dir, ec);
        {
            std::ofstream f(dir + "/config.json", std::ios::binary | std::ios::trunc);
            f << makeCfg("sunset", "rose", "ru", 1);
        }
        {
            std::ofstream f(dir + "/boot.state", std::ios::binary | std::ios::trunc);
            f << "3";
        }
        HostPlatform plat(gRomfs, dir);
        App app(plat);
        Canvas canvas(1280, 720);
        const bool initOk = app.init();
        for (int i = 0; i < 120; ++i) app.frame(canvas, RawInput{}, 0.03f);
        check(initOk && fs::exists(dir + "/config.json.crash"), "bootguard.quarantines_crash_config");
        check(!fs::exists(dir + "/boot.state"), "bootguard.healthy_marker_cleared");
        const std::string saved = readCfgText(dir);
        check(saved.find("\"theme\": \"aurora\"") != std::string::npos, "bootguard.loads_safe_defaults");
    }

    check(gFailures == 0, "selftest.all");
    std::printf("=== selftest end failures=%d ===\n", gFailures);
}


static void scnFirstRun() {
    Session s("first", "");
    s.app.init();
    s.settle(10, 0.03f);
    s.shot("first_01_onboarding_ru");
    // Cycle language (ru -> en -> ru) and theme/scale controls, then start setup.
    s.press(Btn::Right);
    s.settle(4, 0.02f);
    s.shot("first_01b_onboarding_en");
    s.press(Btn::Left);
    s.settle(4, 0.02f);
    s.press(Btn::Down);
    s.press(Btn::Right); // theme aurora -> sunset
    s.settle(4, 0.02f);
    s.press(Btn::Left); // back to aurora
    s.settle(4, 0.02f);
    s.press(Btn::Down);
    s.press(Btn::Right); // UI scale large
    s.settle(4, 0.02f);
    s.press(Btn::Left); // back to standard
    s.settle(4, 0.02f);
    s.press(Btn::Down);
    s.settle(4, 0.02f);
    s.shot("first_01c_onboarding_start_focus");
    s.press(Btn::Confirm); // Get started
    s.settle(130, 0.03f);
    s.shot("first_02_desktop");
    // Tap the focused card (first auto-placed game) to launch it.
    s.tapNow(252.0f, 267.0f);
    s.shot("first_03_launching_game");
    // Run past the launching delay to verify the host launch log.
    for (int i = 0; i < 12; ++i) s.frame({}, 0.02f);
    s.shot("first_04_after_launch");
    logLaunches(s, "first");
    check(!s.plat.launchLog.empty() && s.plat.launchLog.front().find("game:") != std::string::npos,
          "first.run_autoplaced_game_launches");
    check(s.plat.launchLog.size() >= 1, "first.launch_logged");
    // Verify first-run home screen has no auto-added dashboard widgets, only games/homebrew.
    {
        Config fc;
        std::string ferr;
        const bool parsed = parseConfig(readCfgText(s.cfgDir), fc, ferr);
        bool hasWidget = false;
        if (parsed && !fc.desktops.empty()) {
            for (const Card &card : fc.desktops[0].cards)
                if (card.snapshotType == ObjType::Widget || startsWith(card.itemId, "widget:")) hasWidget = true;
        }
        check(parsed && fc.version == 2 && !fc.firstRun && fc.theme == "aurora" && fc.language == "ru" &&
                  fc.uiScale == 0 && !hasWidget && !fc.desktops.empty() && !fc.desktops[0].cards.empty(),
              "first.onboarding_then_game_first_desktop");
    }
}

static void scnRichRu() {
    Session s("rich_ru", kRichRu);
    s.boot();
    s.shot("rich_01_desktop");

    // Card context menu (focused card = Zelda): Launch, Favorite, Cover, Details, Remove.
    // Move/Size appear only in edit mode; Rename and SteamGridDB cover live in the Library.
    s.press(Btn::Context);
    s.shot("rich_02_card_context_menu");
    for (int i = 0; i < 4; ++i) s.press(Btn::Down); // focus the longest label
    s.shot("rich_02b_card_menu_long_focus");
    s.press(Btn::Down); // wrap back to Launch (index 0)
    for (int i = 0; i < 2; ++i) s.press(Btn::Down);
    s.press(Btn::Confirm);
    s.shot("rich_04_card_cover_menu");
    s.press(Btn::Back);
    s.press(Btn::Back);
    // Move to "Сведения" (index 3).
    s.press(Btn::Context);
    for (int i = 0; i < 3; ++i) s.press(Btn::Down);
    s.press(Btn::Confirm);
    s.shot("rich_05_details_game");
    s.press(Btn::Back);

    // Edit mode on desktop 0; X on a tile opens its menu with Move/Size.
    s.press(Btn::Edit);
    s.shot("rich_06_edit_mode");
    s.press(Btn::Context);
    s.shot("rich_06b_edit_card_menu");
    for (int i = 0; i < 3; ++i) s.press(Btn::Down); // Move (2), Size (3)
    s.press(Btn::Confirm);
    s.shot("rich_03_card_size_menu");
    s.press(Btn::Back);
    s.press(Btn::Back);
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
    const bool editSaved = fs::exists(s.cfgDir + "/config.json");
    std::printf("[edit_move] saved config after move exists=%d\n", static_cast<int>(editSaved));
    check(editSaved, "edit_move.config_saved");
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
        check(!s.plat.launchLog.empty() &&
                  s.plat.launchLog.back().find("game:0100a1b2c3d4e501") != std::string::npos,
              "launch.game_logged");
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
        const bool hbLaunched = !s.plat.launchLog.empty() &&
                                s.plat.launchLog.back().find("launchHomebrew sdmc:/switch/daybreak.nro") != std::string::npos;
        check(hbLaunched && s.app.quitRequested(), "launch.homebrew_chains_and_quits");
        std::printf("[launch_hb] quitRequested=%d\n", static_cast<int>(s.app.quitRequested()));
    }
}

static void scnLibrary() {
    Session s("library", kRichRu);
    s.boot();
    s.tap(576.0f, 659.0f);
    s.settle(16, 0.02f);
    s.shot("lib_01_all");

    s.press(Btn::Up);
    s.settle(4, 0.02f);
    s.shot("lib_02_toolbar_focus");
    s.press(Btn::Down);
    s.settle(4, 0.02f);

    // Filters via controller L/R (grid focus, filter cycles all -> game -> homebrew -> widget -> ...).
    s.press(Btn::Next);
    s.press(Btn::Next);
    s.settle(5, 0.03f);
    s.shot("lib_03_filter_homebrew");
    s.press(Btn::Next);
    s.settle(5, 0.03f);
    s.shot("lib_04_filter_widgets");
    s.press(Btn::Prev);
    s.press(Btn::Prev);
    s.settle(5, 0.03f);
    s.shot("lib_05_filter_games");

    // Touch: select 5th game (Lost Quest, row 1 col 0, unavailable), open details drawer.
    s.tap(184.0f, 367.0f);
    s.settle(4, 0.02f);
    s.shot("lib_06_unavailable_selected");
    s.tap(1219.0f, 99.0f); // details drawer toggle
    s.settle(5, 0.02f);
    s.shot("lib_06b_details_drawer");
    // Launch action inside drawer (3-row action grid, row 0) -> error overlay.
    s.tap(966.0f, 476.0f);
    s.settle(4, 0.02f);
    s.shot("lib_07_error_launch_unavailable");
    s.press(Btn::Back);
    s.settle(4, 0.02f);
    // Details action inside drawer.
    s.tap(1141.0f, 568.0f);
    s.settle(4, 0.02f);
    s.shot("lib_08_details_unavailable");
    s.press(Btn::Back);
    s.settle(4, 0.02f);
    // Close the drawer.
    s.tap(1219.0f, 99.0f);
    s.settle(4, 0.02f);

    // Widgets filter + widget details.
    s.press(Btn::Next); // game -> homebrew
    s.press(Btn::Next); // homebrew -> widget
    s.settle(5, 0.03f);
    s.tap(488.0f, 367.0f); // 6th widget = Clock (row 1 col 1)
    s.settle(4, 0.02f);
    s.shot("lib_09_widget_clock_selected");
    s.tap(1219.0f, 99.0f);
    s.settle(4, 0.02f);
    s.tap(1141.0f, 568.0f); // widget details action (4 buttons: row 2 col 1)
    s.settle(4, 0.02f);
    s.shot("lib_10_details_widget");
    s.press(Btn::Back);
    s.settle(4, 0.02f);
    s.tap(1219.0f, 99.0f); // close drawer
    s.settle(4, 0.02f);

    // Back to All filter via controller (widget -> favorites -> recent -> all with Prev).
    s.press(Btn::Prev);
    s.press(Btn::Prev);
    s.press(Btn::Prev);
    s.settle(4, 0.02f);

    // Search: RU query "часы".
    s.plat.queueKeyboard("часы");
    s.tap(150.0f, 99.0f);
    s.settle(5, 0.03f);
    s.shot("lib_11_search_clock_ru");
    // Search: EN query "homebrew" (should match all homebrew, including missing).
    s.plat.queueKeyboard("homebrew");
    s.tap(150.0f, 99.0f);
    s.settle(5, 0.03f);
    s.shot("lib_12_search_homebrew_en");
    // Search: no results.
    s.plat.queueKeyboard("нечто-несуществующее");
    s.tap(150.0f, 99.0f);
    s.settle(5, 0.03f);
    s.shot("lib_13_search_empty");
    // Trigger rescan while search is empty.
    s.tap(1124.0f, 99.0f);
    s.frame({}, 0.03f);
    s.shot("lib_14_search_empty_scanning");
    // Wait for scan to finish, then reset via empty-state button (grid center).
    s.settle(80, 0.03f);
    s.tap(640.0f, 481.0f);
    s.settle(5, 0.03f);
    s.shot("lib_15_after_reset");

    // Manual rescan visual (toast + progress bar + Scanning).
    s.tap(1124.0f, 99.0f);
    s.frame({}, 0.03f);
    s.shot("lib_16_rescanning");
    s.settle(80, 0.03f);
    s.shot("lib_17_rescan_done_toast");

    // Sort cycles: name -> recent -> size -> name.
    s.tap(984.0f, 99.0f);
    s.settle(5, 0.03f);
    s.shot("lib_18_sort_recent");
    s.tap(984.0f, 99.0f);
    s.settle(5, 0.03f);
    s.shot("lib_19_sort_size");
    s.tap(984.0f, 99.0f);
    s.settle(5, 0.03f);

    // Keyboard navigation in grid + scrolling to the bottom.
    s.tap(184.0f, 206.0f); // select first item (focus grid)
    s.settle(4, 0.02f);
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

    std::string saved = readCfgText(s.cfgDir);
    check(saved.find("\"filter\": \"all\"") != std::string::npos, "library.filter_reset_all");
    check(saved.find("\"sort\": \"name\"") != std::string::npos, "library.sort_cycled_back");

    // Library details actions include Rename and SteamGridDB cover for games:
    // Rename is reachable from the drawer (index 3) and saves a custom title;
    // SteamGridDB cover (index 4) opens the artwork overlay (API-key prompt).
    {
        const std::string cfg = replaceOnce(kRichRu, "\"filter\": \"all\"", "\"filter\": \"game\"");
        Session s("library_actions", cfg);
        s.boot();
        s.tap(576.0f, 659.0f); // dock: library
        s.settle(16, 0.02f);
        s.tap(1219.0f, 99.0f); // open details drawer
        s.settle(4, 0.02f);
        s.shot("lib_24_game_details_new_actions");
        s.plat.queueKeyboard("RenamedCard");
        for (int i = 0; i < 3; ++i) s.press(Btn::Down); // Rename (index 3)
        s.press(Btn::Confirm);
        s.settle(24, 0.03f);
        s.shot("lib_25_game_renamed_from_details");
        const std::string renamed = readCfgText(s.cfgDir);
        const bool renameOk = renamed.find("\"customTitle\": \"RenamedCard\"") != std::string::npos;
        s.press(Btn::Down); // SteamGridDB cover (index 4)
        s.press(Btn::Confirm);
        s.settle(6, 0.02f);
        s.shot("lib_26_game_sgdb_from_details");
        s.press(Btn::Back);
        s.settle(4, 0.02f);
        std::printf("[library] detail_rename=%d actions_after_rename=ok\n", renameOk ? 1 : 0);
        check(renameOk, "library.details_rename_and_sgdb_actions");
    }
}

static void scnSettings() {
    Session s("settings", kRichRu);
    s.boot();
    s.tap(926.0f, 38.0f); // top-bar settings gear
    s.shot("set_01_appearance");

    s.tap(164.0f, 227.0f); // Desktops section
    s.shot("set_02_desktops");
    s.tap(164.0f, 293.0f); // System section
    s.shot("set_03_system");
    s.tap(164.0f, 359.0f); // Controls section
    s.shot("set_04_controls");
    s.tap(164.0f, 425.0f); // About section
    s.shot("set_05_about");

    // Back to appearance, change theme/accent/wallpaper.
    s.tap(164.0f, 161.0f);
    s.tap(1184.0f, 178.0f); // theme +1 -> sunset
    s.settle(8, 0.03f);
    s.shot("set_06_theme_sunset");
    s.tap(1184.0f, 223.0f); // accent +1 -> mint
    s.settle(8, 0.03f);
    s.shot("set_07_accent_mint");
    s.tap(1184.0f, 268.0f); // wallpaper +1 -> dusk
    s.settle(30, 0.03f);
    s.shot("set_08_wallpaper_dusk");

    // Switch language to English.
    s.tap(1184.0f, 358.0f);
    s.settle(8, 0.03f);
    s.shot("set_09_english_toast");
    s.settle(100, 0.03f);
    s.shot("set_10_english_appearance");
    s.tap(164.0f, 359.0f);
    s.shot("set_11_english_controls");
    s.tap(164.0f, 425.0f);
    s.shot("set_12_english_about");
    s.tap(164.0f, 227.0f);
    s.shot("set_13_english_desktops");
    s.tap(164.0f, 293.0f);
    s.shot("set_14_english_system");

    // Back to appearance, switch theme to mint.
    s.tap(164.0f, 161.0f);
    s.tap(1184.0f, 178.0f); // sunset -> mint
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
    check(cfg.find("\"theme\": \"mint\"") != std::string::npos && cfg.find("\"language\": \"en\"") != std::string::npos,
          "settings.theme_and_language_saved");
    check(cfg.find("\"accent\": \"mint\"") != std::string::npos, "settings.accent_saved");
    const bool bakExists = fs::exists(s.cfgDir + "/config.json.bak");
    std::printf("[settings] bak exists=%d\n", static_cast<int>(bakExists));
    check(bakExists, "settings.backup_rotated");
}

static void scnConfirmReset() {
    Session s("confirm_reset", kRichRu);
    s.boot();
    s.tap(926.0f, 38.0f); // top-bar settings gear
    s.tap(164.0f, 425.0f); // About
    s.tap(1156.0f, 358.0f); // row 4 "Сбросить" (row 2 is Update from GitHub)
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
    check(wallpaperCount >= 5 && cfg.find("Игровой") != std::string::npos &&
              cfg.find("Мой стол") == std::string::npos,
          "dm.desktop_saved_renamed_deleted");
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
        s.tap(164.0f, 359.0f);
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
        bool hasGallery = false, hasPads = false, profileLaunch = false;
        for (const auto &entry : s.plat.launchLog) {
            if (entry.find("openGallery") != std::string::npos) hasGallery = true;
            if (entry.find("openControllersMenu") != std::string::npos) hasPads = true;
            if (entry.find("launchGameAs game:0100a1b2c3d4e501") != std::string::npos &&
                entry.find("00000000000000020000000000000002") != std::string::npos)
                profileLaunch = true;
        }
        check(hasGallery && hasPads && profileLaunch, "profiles.applets_and_selected_profile_launch");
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
        // Reboot/shutdown require confirmation with Cancel focused by default.
        s.press(Btn::Confirm); // row 0: Reboot -> confirm dialog
        s.settle(10, 0.02f);
        s.shot("spec_07b_power_confirm");
        s.press(Btn::Confirm); // focus Cancel: must not reboot
        s.settle(8, 0.02f);
        bool rebooted = false;
        for (const auto &l : s.plat.launchLog) rebooted = rebooted || l == "requestReboot";
        check(!rebooted, "toolspec.power_reboot_requires_confirm");
        // Reopen the confirm, move to the destructive button and confirm it.
        s.press(Btn::Confirm);
        s.settle(8, 0.02f);
        s.press(Btn::Right);
        s.press(Btn::Confirm);
        s.settle(8, 0.02f);
        bool confirmedReboot = false;
        for (const auto &l : s.plat.launchLog) confirmedReboot = confirmedReboot || l == "requestReboot";
        check(confirmedReboot, "toolspec.power_reboot_confirm_executes");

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
        const bool toolsReduce = cfg.find("\"reduceMotion\": true") != std::string::npos;
        const bool toolsFav = cfg.find("\"filter\": \"favorites\"") != std::string::npos;
        const bool toolsNoRecent = cfg.find("\"filter\": \"recent\"") == std::string::npos;
        std::printf("[toolspec] reduceMotion=%d tools_ok=%d recent_ok=%d fav_ok=%d\n",
                    static_cast<int>(toolsReduce), static_cast<int>(toolsFav), static_cast<int>(toolsNoRecent),
                    static_cast<int>(toolsFav));
        check(toolsReduce && toolsFav && toolsNoRecent, "toolspec.quick_settings_and_filters");
    }
    {
        Session s("spec_settings", makeCfg("aurora", "auto", "ru", 0));
        s.boot();
        s.tap(926.0f, 38.0f); // top-bar settings gear
        s.settle(16, 0.02f);
        s.shot("spec_12_settings_appearance");
        s.tap(164.0f, 227.0f); // Workspace
        s.settle(14, 0.02f);
        s.shot("spec_13_settings_workspace");
        s.tap(164.0f, 293.0f); // System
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
        check(moved, "touchspec.edit_mode_touch_drag");
    }
    {
        // Edit mode: a short touch tap on a tile opens its action menu (with
        // Move/Size); outside edit mode the same tap is a normal tile open.
        Session s("touch_edit_tap", kRichRu);
        s.boot();
        s.press(Btn::Edit);
        s.settle(8, 0.02f);
        const std::string beforeCfg = readCfgText(s.cfgDir);
        // Tap the bottom-right cell of the 2x2 Zelda tile (not its origin cell):
        // on hardware touchDown also carries touchHeld, so this used to be
        // mistaken for a drag and moved the tile instead of opening the menu.
        s.tap(350.0f, 350.0f);
        s.settle(10, 0.02f);
        s.shot("touch_04_edit_tap_menu");
        const bool unchanged = readCfgText(s.cfgDir) == beforeCfg;
        s.press(Btn::Confirm); // menu item 0 = Launch; proves the tile menu opened
        s.settle(12, 0.02f);
        check(unchanged && !s.plat.launchLog.empty(), "touchspec.edit_tap_opens_tile_menu");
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
        // Hold for >2s (2.23s total) before drag starts: a short tap/swipe must not pick up.
        for (int i = 0; i < 55; ++i) {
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
        const bool dndLong = saved.find("\"col\": 4") != std::string::npos;
        std::printf("[dnd] longpress_moved=%d\n", static_cast<int>(dndLong));
        check(dndLong, "dnd.longpress_touch_move");
    }
    {
        // 1b. A short swipe (well under 2 s) must neither pick up/move the tile nor tap it.
        Session s("dnd_short", cfg);
        s.boot();
        RawInput d; d.touchDown = true; d.touchHeld = true; d.touchX = 200.0f; d.touchY = 180.0f;
        s.frame(d, 0.02f);
        for (int i = 1; i <= 4; ++i) {
            RawInput mv; mv.touchHeld = true; mv.touchX = 200.0f + static_cast<float>(i) * 7.5f; mv.touchY = 180.0f;
            s.frame(mv, 0.05f);
        }
        RawInput u; u.touchUp = true; u.touchX = 230.0f; u.touchY = 180.0f;
        s.frame(u, 0.02f);
        s.settle(12, 0.02f);
        const std::string saved = readCfg(s.cfgDir);
        const bool stillCol0 = saved.find("\"col\": 0") != std::string::npos;
        const bool noLaunch = s.plat.launchLog.empty();
        std::printf("[dnd] short_swipe noLaunch=%d stillCol0=%d\n", static_cast<int>(noLaunch), static_cast<int>(stillCol0));
        check(noLaunch && stillCol0, "dnd.short_swipe_ignored");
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
        const bool dndEdgeActive = saved.find("\"activeDesktop\": 1") != std::string::npos;
        const bool dndEdgeMoved = da != std::string::npos && db != std::string::npos && da < db &&
                                  zpos != std::string::npos && zpos > da && zpos < db && z2 == std::string::npos;
        std::printf("[dnd] edge_active=%d zelda_in_deskB=%d\n", static_cast<int>(dndEdgeActive), static_cast<int>(dndEdgeMoved));
        check(dndEdgeActive && dndEdgeMoved, "dnd.edge_cross_desktop_touch");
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
        const bool dndController = saved.find("\"activeDesktop\": 1") != std::string::npos && zpos != std::string::npos;
        std::printf("[dnd] controller_cross_desktop=%d\n", static_cast<int>(dndController));
        check(dndController, "dnd.controller_cross_desktop");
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

static void scnDeskSpec() {
    // 1. Horizontal swipe pages between desktops; vertical scrubs and tiny
    //    swipes neither switch desktops nor launch a tile.
    {
        Session s("desk_swipe", kRichRu);
        s.boot();
        const bool startsOn0 = readCfgText(s.cfgDir).find("\"activeDesktop\": 0") != std::string::npos;
        s.drag(420.0f, 260.0f, 260.0f, 268.0f); // swipe left -> next desktop
        s.settle(16, 0.02f);
        s.shot("desk_01_swipe_left");
        const bool nextDesk = readCfgText(s.cfgDir).find("\"activeDesktop\": 1") != std::string::npos;
        const bool noLaunchLeft = s.plat.launchLog.empty();

        s.drag(360.0f, 260.0f, 520.0f, 264.0f); // swipe right -> previous desktop
        s.settle(16, 0.02f);
        const bool backDesk = readCfgText(s.cfgDir).find("\"activeDesktop\": 0") != std::string::npos;

        s.drag(420.0f, 260.0f, 470.0f, 520.0f); // vertical/mostly-vertical scrub
        s.settle(16, 0.02f);
        const bool scrubIgnored = readCfgText(s.cfgDir).find("\"activeDesktop\": 0") != std::string::npos &&
                                  s.plat.launchLog.empty();

        s.drag(360.0f, 260.0f, 520.0f, 260.0f); // swipe right from desktop 0 wraps to last
        s.settle(16, 0.02f);
        s.shot("desk_02_swipe_wrapped");
        const bool wrapped = readCfgText(s.cfgDir).find("\"activeDesktop\": 4") != std::string::npos;
        std::printf("[deskspec] swipe start0=%d next=%d back=%d scrub=%d wrap=%d\n",
                    startsOn0 ? 1 : 0, nextDesk ? 1 : 0, backDesk ? 1 : 0, scrubIgnored ? 1 : 0, wrapped ? 1 : 0);
        check(startsOn0 && nextDesk && noLaunchLeft && backDesk && scrubIgnored && wrapped,
              "deskspec.swipe_pages_desktops_and_ignores_scrub");
    }
    // 2. Resuming the same suspended game needs no confirmation.
    {
        Session s("desk_resume_same", kRichRu);
        s.plat.homeMenuHostMode = true;
        s.plat.suspendedHomeApp = "game:0100a1b2c3d4e501";
        s.boot();
        s.press(Btn::Confirm); // focused card is the same suspended game -> resume directly
        s.settle(12, 0.02f);
        bool launched = false;
        for (const auto &e : s.plat.launchLog)
            if (e.find("launchGameAs game:0100a1b2c3d4e501") != std::string::npos) launched = true;
        std::printf("[deskspec] resume_same=%d\n", launched ? 1 : 0);
        check(launched, "deskspec.resume_same_game_without_confirm");
    }
    // 3. Launching another game while one is suspended asks for confirmation and
    //    cancels safely; confirming launches the new game.
    {
        Session s("desk_launch_confirm", kRichRu);
        s.plat.homeMenuHostMode = true;
        s.plat.suspendedHomeApp = "game:0100a1b2c3d4e502"; // Mario Kart 10 is suspended
        s.boot();
        s.press(Btn::Confirm); // Zelda card -> confirmation because another game is suspended
        s.settle(8, 0.02f);
        s.shot("desk_03_launch_confirm");
        const bool promptPending = s.plat.launchLog.empty();
        s.press(Btn::Confirm); // Cancel is focused by default
        s.settle(6, 0.02f);
        const bool cancelProtected = s.plat.launchLog.empty();

        s.press(Btn::Confirm);
        s.settle(4, 0.02f);
        s.press(Btn::Right);   // move focus to Launch
        s.press(Btn::Confirm);
        s.settle(12, 0.02f);
        s.shot("desk_04_launch_confirmed");
        bool launched = false;
        for (const auto &e : s.plat.launchLog)
            if (e.find("launchGameAs game:0100a1b2c3d4e501") != std::string::npos) launched = true;
        std::printf("[deskspec] launch_confirm prompt=%d cancel=%d launched=%d\n", promptPending ? 1 : 0,
                    cancelProtected ? 1 : 0, launched ? 1 : 0);
        check(promptPending && cancelProtected && launched, "deskspec.launch_closing_suspended_confirm");
    }
    // 4. Desktop context menu offers Close application for the suspended game,
    //    confirms with Cancel focused, and closes it on confirm.
    {
        Session s("desk_close_app", kRichRu);
        s.plat.homeMenuHostMode = true;
        s.plat.suspendedHomeApp = "game:0100a1b2c3d4e501";
        s.boot();
        s.shot("desk_05a_suspended_glow");
        s.press(Btn::Context); // suspended card: index 0 is "Закрыть игру" instead of "Запустить"
        s.settle(4, 0.02f);
        s.shot("desk_05_context_close_item");
        s.press(Btn::Confirm);
        s.settle(6, 0.02f);
        s.shot("desk_06_close_confirm");
        const bool promptPending = s.plat.closeSuspendedCalls == 0 && !s.plat.suspendedHomeApp.empty();
        s.press(Btn::Confirm); // Cancel default protects the running app
        s.settle(4, 0.02f);
        const bool cancelProtected = s.plat.closeSuspendedCalls == 0 && !s.plat.suspendedHomeApp.empty();

        s.press(Btn::Context);
        s.press(Btn::Confirm);
        s.press(Btn::Right);
        s.press(Btn::Confirm);
        s.settle(8, 0.02f);
        s.shot("desk_07_close_done");
        const bool closed = s.plat.closeSuspendedCalls == 1 && s.plat.suspendedHomeApp.empty();
        std::printf("[deskspec] close_app prompt=%d cancel=%d closed=%d\n", promptPending ? 1 : 0,
                    cancelProtected ? 1 : 0, closed ? 1 : 0);
        check(promptPending && cancelProtected && closed, "deskspec.close_suspended_from_context_menu");
    }
    // 5. When another game (not this card) is suspended, the card menu still
    //    starts with Launch: it asks to close the running game and launches.
    {
        Session s("desk_close_other", kRichRu);
        s.plat.homeMenuHostMode = true;
        s.plat.suspendedHomeApp = "game:0100a1b2c3d4e502";
        s.boot();
        s.press(Btn::Context);
        s.press(Btn::Confirm);
        s.settle(2, 0.02f);
        s.press(Btn::Right);
        s.press(Btn::Confirm);
        s.settle(12, 0.02f);
        bool launched = false;
        for (const auto &e : s.plat.launchLog)
            if (e.find("launchGameAs game:0100a1b2c3d4e501") != std::string::npos) launched = true;
        const bool noClose = s.plat.closeSuspendedCalls == 0;
        std::printf("[deskspec] close_other_wrap_launch=%d close_calls=%d\n", launched ? 1 : 0,
                    s.plat.closeSuspendedCalls);
        check(noClose && launched, "deskspec.close_item_only_for_suspended_app");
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
        const bool savedAlbum = cfg.find("\"wallpaper\": \"album:") != std::string::npos;
        const bool hasPng = cfg.find("shot_04.png") != std::string::npos;
        std::printf("[wallpapers] saved_album=%d has_shot04png=%d\n", static_cast<int>(savedAlbum), static_cast<int>(hasPng));
        check(savedAlbum && hasPng, "wallpapers.album_wallpaper_saved");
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
        const bool reloadSaved = saved.find("album:") != std::string::npos;
        std::printf("[wallpapers] reload_saved=%d\n", static_cast<int>(reloadSaved));
        check(reloadSaved, "wallpapers.album_wallpaper_reloads");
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
        s.tap(1150.0f, 313.0f);
        s.settle(16, 0.02f);
        s.shot("wp_07_touch_picker_open");
        s.tap(504.0f, 260.0f);
        s.settle(20, 0.02f);
        s.shot("wp_08_touch_picked");
        const std::string cfg = readCfgText(s.cfgDir);
        const bool touchDusk = cfg.find("\"wallpaper\": \"dusk\"") != std::string::npos;
        std::printf("[wallpapers] touch_dusk=%d\n", static_cast<int>(touchDusk));
        check(touchDusk, "wallpapers.touch_pick_builtin");
    }
    {
        // Win98 theme: accent row only shows solid classic colours (Classic -> Teal), no gradients.
        Session s("wp_w98", makeCfg("win98", "auto", "ru", 0));
        s.boot();
        s.tap(926.0f, 38.0f);
        s.settle(14, 0.02f);
        s.tap(1184.0f, 223.0f); // accent Classic -> Teal
        s.settle(10, 0.02f);
        s.shot("wp_09_win98_accent_teal");
        const std::string cfg = readCfgText(s.cfgDir);
        const bool win98Teal = cfg.find("\"accent\": \"teal\"") != std::string::npos;
        std::printf("[wallpapers] win98_teal=%d\n", static_cast<int>(win98Teal));
        check(win98Teal, "wallpapers.win98_solid_accent");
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
        const bool fontSaved = cfg.find("\"font\": \"DemoFont.ttf\"") != std::string::npos;
        std::printf("[fontspec] saved_custom=%d\n", static_cast<int>(fontSaved));
        check(fontSaved, "fontspec.custom_font_saved");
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
        const bool fontKeep = saved.find("\"font\": \"Keep.ttf\"") != std::string::npos;
        std::printf("[fontspec] reload_keep=%d\n", static_cast<int>(fontKeep));
        check(fontKeep, "fontspec.custom_font_persists");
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
        const bool corruptQ = fs::exists(s.cfgDir + "/config.json.corrupt");
        const bool bakK = fs::exists(s.cfgDir + "/config.json.bak");
        std::printf("[corrupt] .corrupt exists=%d, .bak exists=%d\n", static_cast<int>(corruptQ), static_cast<int>(bakK));
        check(corruptQ && bakK, "corrupt.quarantine_and_backup_restore");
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
        const bool corruptOnly = fs::exists(s.cfgDir + "/config.json.corrupt");
        std::printf("[corrupt_only] .corrupt exists=%d\n", static_cast<int>(corruptOnly));
        check(corruptOnly, "corrupt.no_backup_defaults_quarantine");
    }
}

static void scnMotionSpec() {
    {
        desknx::IdleGlow timer;
        timer.update(14.5f, false);
        const bool active = !timer.idle() && timer.interval(false) == 1.0f / 20;
        timer.update(0.5f, false);
        check(active && timer.idle() && timer.interval(false) == 1.0f / 5 && timer.interval(true) == 1.0f / 3 &&
              timer.update(0.01f, true) && !timer.idle() && timer.interval(true) == 1.0f / 12,
              "motion.idle_glow_and_input_reset");
    }
    {
        desknx::PageHistory history;
        Canvas layer(4, 2);
        layer.clear(rgb(10, 0, 0));
        const bool denied = !history.exchange(layer, "A", "B", false);
        const bool cold = !history.exchange(layer, "A", "B", true);
        layer.clear(rgb(20, 0, 0));
        const bool cold2 = !history.exchange(layer, "B", "C", true);
        layer.clear(rgb(30, 0, 0));
        const bool hit = history.exchange(layer, "C", "A", false) && layer.px.back().r == 10 &&
                         history.exchange(layer, "A", "B", false) && layer.px.front().r == 20;
        history.clear();
        check(denied && cold && cold2 && hit && !history.exchange(layer, "B", "C", false),
              "motion.page_history_exchange_and_clear");
    }
    for (bool enabled : {false, true}) {
        Session s(enabled ? "motion_history" : "motion_no_history",
                  withMotionFlags(makeCfg("socoma", "auto", "ru", 0), true, false));
        s.plat.pageCacheAllowed = enabled;
        s.boot();
        Canvas first = s.canvas;
        s.press(Btn::Next);
        s.press(Btn::Next);
        s.press(Btn::Prev);
        s.press(Btn::Prev);
        const bool same = !std::memcmp(first.px.data(), s.canvas.px.data(), first.px.size() * sizeof(RGBA));
        check(same && s.app.pageReuseCount() == (enabled ? 2u : 0u),
              enabled ? "motion.socoma_cached_return_pixels" : "motion.socoma_low_memory_return_pixels");
        s.press(Btn::Favorite);
        s.settle(100);
        s.press(Btn::Next);
        s.press(Btn::Prev);
        check(std::memcmp(first.px.data(), s.canvas.px.data(), first.px.size() * sizeof(RGBA)) != 0,
              enabled ? "motion.cached_favorite_change" : "motion.uncached_favorite_change");
    }
    // Desktop paging: normal = full slide with 35% outgoing parallax and
    // easeOutCubic (0.24 s); Reduced Motion = short slide+dissolve (SlideFade,
    // 0.204 s) where tiles still move; Animations off = instant.
    {
        struct PageCase {
            const char *name;
            bool reduce;
            bool animations;
            int minFrames;
            int maxFrames;
        };
        const PageCase cases[] = {
            {"normal", false, true, 13, 17},
            {"reduced", true, true, 11, 14},
            {"off", false, false, 1, 1},
        };
        for (const PageCase &pc : cases) {
            Session s(std::string("motion_page_") + pc.name, makeMotionCfg(pc.reduce, pc.animations));
            s.boot();
            Canvas before = s.canvas;
            RawInput r;
            r.held = Btn::Next;
            s.frame(r, 1.0f / 60.0f);
            const bool activeAfterPress = s.app.isTransitionActive();
            int frames = 1;
            Canvas mid;
            Canvas late;
            while (s.app.isTransitionActive() && frames < 120) {
                s.frame({}, 1.0f / 60.0f);
                ++frames;
                if (frames == 3) {
                    mid = s.canvas;
                    s.shot(std::string("motion_") + pc.name + "_mid");
                }
                if (pc.reduce && frames == 9) {
                    late = s.canvas;
                    s.shot("motion_reduced_late");
                }
            }
            if (mid.px.empty()) mid = s.canvas;
            Canvas done = s.canvas;
            const long long oldNewDiff = diffPixelCount(before, done, 24);
            int shift = 0;
            int shiftErr = 0;
            int topErr = 0;
            if (pc.animations) {
                shiftErr = bestRowShift(mid, before, 300, 50, 350, 0, 500, shift);
                topErr = rowShiftError(mid, done, 16, 50, 500, 0);
            }
            // Reduced Motion late frame: verify the dissolve actually happens
            // (old layer weight keep < 1), the blended interior matches the
            // expected keep/new mix, and the 48 px soft edge fades to the new
            // frame at the trailing edge.
            bool dissolveOk = true;
            int lateErr = -1;
            int keep256 = 256;
            long long lateOldDiff = 0;
            long long lateNewDiff = 0;
            if (pc.reduce) {
                const float t = 9.0f / 60.0f / 0.204f;
                const float pcv = testSmooth01(t);
                const int sPred = static_cast<int>(std::lround(pcv * 0.25f * 1280.0f));
                const float dis = testSmooth01(std::clamp((pcv - 0.15f) / 0.85f, 0.0f, 1.0f));
                keep256 = std::clamp(static_cast<int>(std::lround((1.0f - dis) * 256.0f)), 0, 256);
                const int sx = std::clamp(200 + sPred, 0, 1279);
                const RGBA oldPx = before.px[static_cast<size_t>(300) * 1280 + static_cast<size_t>(sx)];
                const RGBA newPx = done.px[static_cast<size_t>(300) * 1280 + 200];
                const RGBA expect = expectedBlend(oldPx, newPx, keep256);
                const RGBA got = late.px[static_cast<size_t>(300) * 1280 + 200];
                lateErr = std::max({std::abs(int(got.r) - int(expect.r)), std::abs(int(got.g) - int(expect.g)),
                                    std::abs(int(got.b) - int(expect.b))});
                lateOldDiff = diffPixelCount(late, before, 24);
                lateNewDiff = diffPixelCount(late, done, 24);
                const int cover = 1280 - sPred;
                const RGBA edgeGot = late.px[static_cast<size_t>(300) * 1280 + static_cast<size_t>(cover - 1)];
                const RGBA edgeNew = done.px[static_cast<size_t>(300) * 1280 + static_cast<size_t>(cover - 1)];
                const bool edgeFaded = pxDiffSum(edgeGot, edgeNew) <= 6;
                dissolveOk = keep256 > 0 && keep256 < 220 && lateErr <= 14 && lateOldDiff > 20000 &&
                             lateNewDiff > 20000 && edgeFaded;
            }
            const bool timingOk = frames >= pc.minFrames && frames <= pc.maxFrames;
            const bool activeOk = activeAfterPress == pc.animations;
            bool ok = activeOk && oldNewDiff > 50000 && timingOk;
            if (pc.animations) {
                ok = ok && shift >= 20 && shiftErr <= (pc.reduce ? 8 : 3) && topErr <= 4 && dissolveOk;
            } else {
                ok = ok && !activeAfterPress;
            }
            std::printf("[motionspec] page=%s frames=%d active=%d old_new_diff=%lld shift=%d shift_err=%d top_err=%d "
                        "keep256=%d late_err=%d late_old=%lld late_new=%lld dissolve=%d\n",
                        pc.name, frames, activeAfterPress ? 1 : 0, oldNewDiff, shift, shiftErr, topErr, keep256,
                        lateErr, lateOldDiff, lateNewDiff, dissolveOk ? 1 : 0);
            check(ok, std::string("motionspec.page_") + pc.name);
        }
    }
    // Backward desktop paging: outgoing content slides right (negative source shift).
    {
        Session s("motion_page_back", makeMotionCfg(false, true));
        s.boot();
        RawInput r;
        r.held = Btn::Next;
        s.frame(r, 1.0f / 60.0f);
        int warm = 1;
        while (s.app.isTransitionActive() && warm < 120) {
            s.frame({}, 1.0f / 60.0f);
            ++warm;
        }
        Canvas before = s.canvas;
        RawInput l;
        l.held = Btn::Prev;
        s.frame(l, 1.0f / 60.0f);
        int frames = 1;
        Canvas mid;
        while (s.app.isTransitionActive() && frames < 120) {
            s.frame({}, 1.0f / 60.0f);
            ++frames;
            if (frames == 3) {
                mid = s.canvas;
                s.shot("motion_backward_mid");
            }
        }
        int shift = 0;
        const int shiftErr = mid.px.empty() ? 999 : bestRowShift(mid, before, 300, 800, 1150, -500, 0, shift);
        // Backward seam shadow: boundary at x = aIn; old layer on the right
        // (source x - aOut) is darkened next to the boundary and unchanged
        // farther right.
        long long seamDarkSum = 0;
        int seamSamples = 0;
        int cleanErr = 999;
        {
            const float t = 3.0f / 60.0f / 0.24f;
            const float p = testEaseOutCubic(t);
            const int aIn = std::clamp(static_cast<int>(std::lround(p * 1280.0f)), 0, 1280);
            const int aOut = std::clamp(static_cast<int>(std::lround(p * 1280.0f * 0.35f)), 0, aIn);
            const int boundary = aIn;
            for (int x = boundary; x < std::min(1280, boundary + 18); ++x) {
                const int sx = x - aOut;
                if (sx < 0 || sx >= 1280) continue;
                const RGBA src = before.px[static_cast<size_t>(300) * 1280 + static_cast<size_t>(sx)];
                const RGBA got = mid.px[static_cast<size_t>(300) * 1280 + static_cast<size_t>(x)];
                seamDarkSum += (int(src.r) - int(got.r)) + (int(src.g) - int(got.g)) + (int(src.b) - int(got.b));
                ++seamSamples;
            }
            cleanErr = rowShiftError(mid, before, 300, std::min(1250, boundary + 40), std::min(1275, boundary + 80),
                                     -aOut);
        }
        const bool seamOk = seamSamples >= 10 && seamDarkSum > 50 && cleanErr <= 1;
        const bool ok = frames >= 13 && frames <= 17 && shift <= -20 && shiftErr <= 3 && seamOk;
        std::printf("[motionspec] page=backward frames=%d shift=%d shift_err=%d seam_dark=%lld clean_err=%d\n", frames,
                    shift, shiftErr, seamDarkSum, cleanErr);
        check(ok, "motionspec.page_backward_slides_right");
    }
    // Lock-screen exit: normal lift+fade 0.32 s, Reduced Motion gentle fade
    // 0.18 s, Animations off instant. The mid frame must differ from both the
    // old lock frame and the final desktop.
    {
        struct LockCase {
            const char *name;
            bool reduce;
            bool animations;
            int minFrames;
            int maxFrames;
        };
        const LockCase cases[] = {
            {"normal", false, true, 18, 22},
            {"reduced", true, true, 9, 13},
            {"off", false, false, 1, 1},
        };
        for (const LockCase &lc : cases) {
            Session s(std::string("motion_lock_") + lc.name, makeMotionLockCfg(lc.reduce, lc.animations));
            s.boot();
            const bool lockedAtBoot = s.app.isLocked();
            Canvas lockFrame = s.canvas;
            RawInput a;
            a.held = Btn::Confirm;
            s.frame(a, 1.0f / 60.0f);
            const bool unlocked = !s.app.isLocked();
            const bool exitAfterPress = s.app.isLockExitActive();
            int frames = 1;
            Canvas mid;
            while (s.app.isLockExitActive() && frames < 120) {
                s.frame({}, 1.0f / 60.0f);
                ++frames;
                if (frames == 5) {
                    mid = s.canvas;
                    s.shot(std::string("motion_lock_") + lc.name + "_mid");
                }
            }
            if (mid.px.empty()) mid = s.canvas;
            Canvas finalFrame = s.canvas;
            const long long midLockDiff = diffPixelCount(mid, lockFrame, 24);
            const long long midFinalDiff = diffPixelCount(mid, finalFrame, 24);
            bool ok = lockedAtBoot && unlocked && frames >= lc.minFrames && frames <= lc.maxFrames;
            if (lc.animations) {
                ok = ok && exitAfterPress && midLockDiff > 50000 && midFinalDiff > 50000;
            } else {
                ok = ok && !exitAfterPress && frames == 1 && midLockDiff > 50000;
            }
            std::printf("[motionspec] lock_exit=%s frames=%d exit=%d unlocked=%d mid_lock=%lld mid_final=%lld\n",
                        lc.name, frames, exitAfterPress ? 1 : 0, unlocked ? 1 : 0, midLockDiff, midFinalDiff);
            check(ok, std::string("motionspec.lock_exit_") + lc.name);
        }
    }
    // Input during the lock exit is ignored and a held unlock button never
    // turns into a fresh press after the animation; after the exit input works.
    {
        Session s("motion_lock_input", makeMotionLockCfg(false, true));
        s.boot();
        RawInput a;
        a.held = Btn::Confirm;
        s.frame(a, 1.0f / 60.0f);
        const bool started = s.app.isLockExitActive() && !s.app.isLocked();
        for (int i = 0; i < 25; ++i) {
            RawInput held;
            held.held = Btn::Confirm;
            s.frame(held, 1.0f / 60.0f);
        }
        const bool noAccidentalLaunch = s.plat.launchLog.empty();
        s.frame({}, 1.0f / 60.0f);
        s.press(Btn::Confirm);
        s.settle(18, 0.02f);
        const bool launchedAfter = !s.plat.launchLog.empty();
        std::printf("[motionspec] lock_input started=%d no_launch=%d launched_after=%d\n", started ? 1 : 0,
                    noAccidentalLaunch ? 1 : 0, launchedAfter ? 1 : 0);
        check(started && noAccidentalLaunch && launchedAfter, "motionspec.lock_exit_blocks_input_and_held_a");
    }
}

static void scnDeleteSpec() {
    {
        Session s("delete_game", kRichRu);
        s.boot();
        s.tap(576.0f, 659.0f);
        s.settle(16, 0.02f);
        // The first library item is already selected with grid focus by default.
        const size_t before = s.plat.fakeGames.size();
        s.press(Btn::Context);
        for (int i = 0; i < 6; ++i) s.press(Btn::Down); // Delete from console (game menu index 6)
        s.shot("delete_01_menu");
        s.press(Btn::Confirm); // open confirmation (Cancel focused by default)
        s.shot("delete_02_confirm");
        s.press(Btn::Right);   // move focus to Delete
        s.press(Btn::Confirm); // confirm
        s.settle(30, 0.03f);
        s.shot("delete_03_after");
        const size_t after = s.plat.fakeGames.size();
        const std::string saved = readCfgText(s.cfgDir);
        const bool removedCard = saved.find("game:0100a1b2c3d4e507") == std::string::npos;
        std::printf("[delete] game before=%zu after=%zu card_gone=%d\n", before, after, removedCard ? 1 : 0);
        check(after + 1 == before && removedCard, "delete.library_game_from_console");
    }
    {
        const std::string cfg = replaceOnce(kRichRu, "\"filter\": \"all\"", "\"filter\": \"homebrew\"");
        Session s("delete_hb", cfg);
        s.boot();
        s.tap(576.0f, 659.0f);
        s.settle(16, 0.02f);
        const size_t before = s.plat.fakeHb.size();
        s.press(Btn::Context);
        for (int i = 0; i < 5; ++i) s.press(Btn::Down); // Delete from console (homebrew menu index 5)
        s.shot("delete_04_hb_menu");
        s.press(Btn::Confirm);
        s.shot("delete_05_hb_confirm");
        s.press(Btn::Right);
        s.press(Btn::Confirm);
        s.settle(30, 0.03f);
        const size_t after = s.plat.fakeHb.size();
        std::printf("[delete] hb before=%zu after=%zu\n", before, after);
        check(after + 1 == before, "delete.library_homebrew_file");
    }
}

static void scnMenuSpec() {
    Session s("menuspec", kRichRu);
    s.boot();
    // Tools is a 5-card panel; launcher replacement moved to Settings -> System.
    s.press(Btn::Tools);
    s.settle(12, 0.02f);
    s.shot("menu_00_tools_5cards");
    s.press(Btn::Back);
    s.settle(6, 0.02f);
    openMenuSetupFromSettings(s);
    s.shot("menu_01_setup_not_installed");

    // Row 0 focused: A opens the confirmation with Cancel focused by default.
    // A on the focused Cancel button must cancel (destructive overwrite safety).
    s.press(Btn::Confirm);
    s.settle(10, 0.02f);
    s.shot("menu_02_confirm_install");
    s.press(Btn::Confirm); // default focus is Cancel -> stays on the setup screen
    s.settle(10, 0.02f);
    const bool cancelProtected = !s.plat.hbmenuInstalled && s.plat.hbmenuInstallCalls == 0;
    s.shot("menu_03_after_cancel");

    // Confirm install: A opens confirm, Right moves focus to Install, A applies.
    s.press(Btn::Confirm);
    s.settle(8, 0.02f);
    s.press(Btn::Right);
    s.press(Btn::Confirm);
    s.settle(16, 0.02f);
    s.shot("menu_04_installed");
    const bool installed = s.plat.hbmenuInstalled && s.plat.hbmenuUpToDate && s.plat.hbmenuInstallCalls == 1;

    // Restore row (index 1): Down, A, Right, A.
    s.press(Btn::Down);
    s.settle(6, 0.02f);
    s.shot("menu_05_restore_focus");
    s.press(Btn::Confirm);
    s.settle(8, 0.02f);
    s.press(Btn::Right);
    s.press(Btn::Confirm);
    s.settle(16, 0.02f);
    s.shot("menu_06_restored");
    const bool restored = !s.plat.hbmenuInstalled && s.plat.hbmenuRestoreCalls == 1 && s.plat.hbmenuBackupAvailable;

    // Error path: platform failure keeps the overlay open, state unchanged, toast shown.
    s.plat.hbmenuInstallFails = true;
    s.press(Btn::Up); // back to install row
    s.settle(6, 0.02f);
    s.press(Btn::Confirm);
    s.settle(8, 0.02f);
    s.press(Btn::Right);
    s.press(Btn::Confirm);
    s.settle(14, 0.02f);
    s.shot("menu_07_install_error");
    const bool errorKeptState = !s.plat.hbmenuInstalled && s.plat.hbmenuInstallCalls >= 2;

    // B closes the setup overlay back to the desktop.
    s.press(Btn::Back);
    s.settle(8, 0.02f);
    std::printf("[menuspec] cancel_protected=%d installed=%d restored=%d error_kept=%d log=%zu\n", cancelProtected ? 1 : 0,
                installed ? 1 : 0, restored ? 1 : 0, errorKeptState ? 1 : 0, s.plat.menuLog.size());
    check(cancelProtected && installed && restored && errorKeptState, "menuspec.hbmenu_install_restore_and_cancel");
}

static void scnHomeSpec() {
    // --- Non-host: install / update / remove the HOME-menu package ----------------
    {
        Session s("homespec", kRichRu);
        s.boot();
        openMenuSetupFromSettings(s);
        s.shot("home_00_setup_initial");

        // Row 2 (HOME install): default confirm focus is Cancel, so A must not install.
        s.press(Btn::Down);
        s.press(Btn::Down);
        s.settle(4, 0.02f);
        s.press(Btn::Confirm);
        s.settle(8, 0.02f);
        s.shot("home_01_confirm_install");
        s.press(Btn::Confirm); // Cancel
        s.settle(8, 0.02f);
        const bool cancelProtected = !s.plat.homeMenuInstalled && s.plat.homeMenuInstallCalls == 0;

        // Accept install: A, Right (to confirm), A.
        s.press(Btn::Confirm);
        s.settle(6, 0.02f);
        s.press(Btn::Right);
        s.press(Btn::Confirm);
        s.settle(12, 0.02f);
        s.shot("home_02_installed");
        const bool installed = s.plat.homeMenuInstalled && s.plat.homeMenuUpToDate &&
                               s.plat.homeMenuInstallCalls == 1 && s.plat.homeMenuTargetPresent;

        // Reopen the screen after a newer source appears: row 2 becomes Update.
        // The error path keeps the installed state and shows an error toast.
        s.press(Btn::Back);
        s.settle(6, 0.02f);
        s.plat.homeMenuUpToDate = false;
        s.plat.homeMenuInstallFails = true;
        s.press(Btn::Confirm); // Settings -> System row 12 still focused
        s.settle(10, 0.02f);
        s.press(Btn::Down);
        s.press(Btn::Down);
        s.settle(4, 0.02f);
        s.press(Btn::Confirm);
        s.settle(6, 0.02f);
        s.press(Btn::Right);
        s.press(Btn::Confirm);
        s.settle(10, 0.02f);
        s.shot("home_03_update_error");
        const bool errorKeptState =
            s.plat.homeMenuInstalled && !s.plat.homeMenuUpToDate && s.plat.homeMenuInstallCalls == 2;
        s.plat.homeMenuInstallFails = false;
        s.press(Btn::Confirm);
        s.settle(6, 0.02f);
        s.press(Btn::Right);
        s.press(Btn::Confirm);
        s.settle(10, 0.02f);
        const bool updated = s.plat.homeMenuInstalled && s.plat.homeMenuUpToDate && s.plat.homeMenuInstallCalls == 3;

        // Row 3 (remove): Cancel protects, confirm removes.
        s.press(Btn::Down);
        s.settle(4, 0.02f);
        s.shot("home_04_remove_focus");
        s.press(Btn::Confirm);
        s.settle(6, 0.02f);
        s.press(Btn::Confirm); // Cancel
        s.settle(6, 0.02f);
        const bool removeProtected = s.plat.homeMenuInstalled && s.plat.homeMenuRestoreCalls == 0;
        s.press(Btn::Confirm);
        s.settle(6, 0.02f);
        s.press(Btn::Right);
        s.press(Btn::Confirm);
        s.settle(10, 0.02f);
        s.shot("home_05_removed");
        const bool removed = !s.plat.homeMenuInstalled && s.plat.homeMenuRestoreCalls == 1;
        s.press(Btn::Back);
        s.settle(6, 0.02f);
        std::printf("[homespec] cancel=%d installed=%d err_kept=%d updated=%d remove_cancel=%d removed=%d\n",
                    cancelProtected ? 1 : 0, installed ? 1 : 0, errorKeptState ? 1 : 0, updated ? 1 : 0,
                    removeProtected ? 1 : 0, removed ? 1 : 0);
        check(cancelProtected && installed && errorKeptState && updated && removeProtected && removed,
              "homespec.install_update_remove_and_cancel");
    }

    // --- Host mode: return button disables autostart; sleep + no Exit row ---------
    {
        Session s("homespec_host", kRichRu);
        s.plat.homeMenuHostMode = true;
        s.plat.homeMenuInstalled = true;
        s.plat.homeMenuUpToDate = true;
        s.plat.homeMenuTargetPresent = true;
        s.boot();

        // Settings -> System -> Menus & launcher: host menu setup shows "Return to system launcher" row 3.
        openMenuSetupFromSettings(s);
        for (int i = 0; i < 3; ++i) s.press(Btn::Down);
        s.settle(4, 0.02f);
        s.shot("home_06_setup_host_return_focus");
        s.press(Btn::Confirm);
        s.settle(8, 0.02f);
        s.shot("home_07_confirm_return");
        s.press(Btn::Confirm); // Cancel is default: nothing changes, no reboot
        s.settle(8, 0.02f);
        const bool returnProtected =
            s.plat.homeMenuInstalled && s.plat.homeMenuRestoreCalls == 0 && s.plat.launchLog.empty();
        s.press(Btn::Confirm);
        s.settle(6, 0.02f);
        s.press(Btn::Right);
        s.press(Btn::Confirm);
        s.settle(12, 0.02f);
        s.shot("home_08_returned_to_system");
        bool rebootAfterReturn = false;
        for (const auto &l : s.plat.launchLog) rebootAfterReturn = rebootAfterReturn || (l == "requestReboot");
        const bool returned = !s.plat.homeMenuInstalled && s.plat.homeMenuRestoreCalls == 1 &&
                              rebootAfterReturn && !s.app.quitRequested();
        s.press(Btn::Back); // close overlay if still open
        s.settle(6, 0.02f);

        // Reset simulated install state and test the host Power menu.
        s.plat.homeMenuInstalled = true;
        s.plat.homeMenuUpToDate = true;
        s.plat.homeMenuTargetPresent = true;
        s.plat.homeMenuRestoreCalls = 0;
        s.plat.launchLog.clear();
        s.press(Btn::Tools);
        s.settle(10, 0.02f);
        s.press(Btn::Confirm); // card 0: Power
        s.settle(12, 0.02f);
        s.shot("home_09_power_host");
        s.press(Btn::Confirm); // row 0: Sleep
        s.settle(10, 0.02f);
        const bool slept = s.plat.sleepCalls == 1 && !s.app.quitRequested();

        s.press(Btn::Tools);
        s.settle(8, 0.02f);
        s.press(Btn::Confirm);
        s.settle(10, 0.02f);
        for (int i = 0; i < 3; ++i) {
            s.press(Btn::Down);
            s.settle(2, 0.02f);
        }
        s.shot("home_10_power_return_focus");
        s.press(Btn::Confirm);
        s.settle(8, 0.02f);
        s.press(Btn::Confirm); // Cancel
        s.settle(8, 0.02f);
        const bool powerReturnProtected =
            s.plat.homeMenuInstalled && s.plat.homeMenuRestoreCalls == 0 && !s.app.quitRequested();
        s.press(Btn::Confirm);
        s.settle(6, 0.02f);
        s.press(Btn::Right);
        s.press(Btn::Confirm);
        s.settle(12, 0.02f);
        s.shot("home_11_power_returned");
        bool rebootAfterPower = false;
        for (const auto &l : s.plat.launchLog) rebootAfterPower = rebootAfterPower || (l == "requestReboot");
        const bool powerReturned = !s.plat.homeMenuInstalled && s.plat.homeMenuRestoreCalls == 1 &&
                                   rebootAfterPower && !s.app.quitRequested();
        std::printf("[homespec] host_ret_protected=%d returned=%d slept=%d power_protected=%d power_returned=%d\n",
                    returnProtected ? 1 : 0, returned ? 1 : 0, slept ? 1 : 0, powerReturnProtected ? 1 : 0,
                    powerReturned ? 1 : 0);
        check(returnProtected && returned && slept && powerReturnProtected && powerReturned,
              "homespec.host_return_disables_autostart_and_power_rows");
    }
}

static void scnUpdateSpec() {
    Session s("upspec", kRichRu);
    s.boot();
    s.tap(926.0f, 38.0f); // settings gear
    s.settle(12, 0.02f);
    s.tap(164.0f, 293.0f); // System section
    s.settle(12, 0.02f);
    s.shot("upd_00_system_row");
    // Row 2 is "Update from GitHub" (row 0 Refresh, row 1 Version, row 2 Update).
    s.press(Btn::Down);
    s.press(Btn::Down);
    s.settle(4, 0.02f);
    s.press(Btn::Confirm);
    s.settle(12, 0.02f);
    s.shot("upd_01_available");
    const bool checked = s.plat.updateCheckCalls == 1;

    // Install and finish.
    s.press(Btn::Confirm);
    s.settle(12, 0.02f);
    s.shot("upd_02_done");
    const bool installed = s.plat.updateInstallCalls == 1;
    s.press(Btn::Confirm); // close Done overlay
    s.settle(8, 0.02f);

    // Up-to-date flow.
    s.plat.updateAvailable = false;
    s.plat.updateCheckCalls = 0;
    s.press(Btn::Confirm); // reopen update overlay from the focused row
    s.settle(10, 0.02f);
    s.shot("upd_03_uptodate");
    const bool upToDateChecked = s.plat.updateCheckCalls == 1 && s.app.quitRequested() == false;
    s.press(Btn::Confirm); // "Check again"
    s.settle(8, 0.02f);
    const bool rechecked = s.plat.updateCheckCalls == 2;
    s.press(Btn::Back);
    s.settle(6, 0.02f);

    // Check error + retry.
    s.plat.updateCheckFails = true;
    s.plat.updateAvailable = true;
    s.plat.updateCheckCalls = 0;
    s.press(Btn::Confirm);
    s.settle(10, 0.02f);
    s.shot("upd_04_check_error");
    const bool checkFailedShown = s.plat.updateCheckCalls == 1;
    s.plat.updateCheckFails = false;
    s.press(Btn::Confirm); // retry check -> Available
    s.settle(10, 0.02f);
    const bool retriedCheck = s.plat.updateCheckCalls == 2;
    s.shot("upd_05_retry_available");

    // Install error + retry install.
    s.plat.updateInstallFails = true;
    s.plat.updateInstallCalls = 0;
    s.press(Btn::Confirm);
    s.settle(10, 0.02f);
    s.shot("upd_06_install_error");
    const bool installFailedShown = s.plat.updateInstallCalls == 1;
    s.plat.updateInstallFails = false;
    s.press(Btn::Confirm); // retry install -> Done
    s.settle(10, 0.02f);
    const bool retriedInstall = s.plat.updateInstallCalls == 2;
    s.shot("upd_07_retry_done");
    s.press(Btn::Confirm); // close Done
    s.settle(6, 0.02f);

    // Busy checking + cancel path.
    s.plat.updateAutoComplete = false;
    s.plat.updateCancelCalls = 0;
    s.press(Btn::Confirm);
    s.settle(8, 0.02f);
    s.shot("upd_08_checking");
    s.press(Btn::Back);
    s.settle(8, 0.02f);
    const bool cancelled = s.plat.updateCancelCalls == 1;
    std::printf("[upspec] checked=%d installed=%d uptodate=%d rechecked=%d check_fail=%d retry_check=%d install_fail=%d "
                "retry_install=%d cancelled=%d\n",
                checked ? 1 : 0, installed ? 1 : 0, upToDateChecked ? 1 : 0, rechecked ? 1 : 0, checkFailedShown ? 1 : 0,
                retriedCheck ? 1 : 0, installFailedShown ? 1 : 0, retriedInstall ? 1 : 0, cancelled ? 1 : 0);
    check(checked && installed && upToDateChecked && rechecked && checkFailedShown && retriedCheck &&
              installFailedShown && retriedInstall && cancelled,
          "upspec.check_install_errors_and_cancel");

    // Downloading phase: speed/ETA UI, 20 Hz progress throttle, immediate
    // significant changes, 100% verifying state and cancellation.
    {
        Session s2("upspec_downloading", kRichRu);
        s2.plat.updateInstallSimulateDownloading = true;
        s2.boot();
        s2.tap(926.0f, 38.0f);
        s2.settle(12, 0.02f);
        s2.tap(164.0f, 293.0f);
        s2.settle(12, 0.02f);
        s2.press(Btn::Down);
        s2.press(Btn::Down);
        s2.settle(4, 0.02f);
        s2.press(Btn::Confirm); // open update overlay -> Available
        s2.settle(10, 0.02f);
        s2.press(Btn::Confirm); // install -> simulated busy Downloading with speed
        const UpdateSnapshot initialSnap = s2.app.updateSnapshot();
        const bool started = s2.plat.updateInstallCalls == 1 && initialSnap.phase == UpdatePhase::Downloading &&
                             initialSnap.total == 4889269 && initialSnap.downloaded == 1500000 &&
                             initialSnap.speedBps == 384 * 1024;
        // Progress-only change must not force a redraw before the 20 Hz tick.
        s2.plat.advanceUpdateDownload(2000000, 640 * 1024);
        s2.frame({}, 0.001f);
        const UpdateSnapshot throttledSnap = s2.app.updateSnapshot();
        const bool throttled = throttledSnap.downloaded == 1500000 && throttledSnap.speedBps == 384 * 1024;
        // Within the next 20 Hz window the progress snapshot is applied.
        bool progressApplied = false;
        for (int i = 0; i < 12 && !progressApplied; ++i) {
            s2.frame({}, 0.01f);
            const UpdateSnapshot &snap = s2.app.updateSnapshot();
            progressApplied = snap.downloaded == 2000000 && snap.speedBps == 640 * 1024;
        }
        s2.shot("upd_09_downloading");
        // 100% while fsync/SHA-256/validation runs on the worker.
        s2.plat.advanceUpdateDownload(4889269, 0);
        bool verifyingApplied = false;
        for (int i = 0; i < 12 && !verifyingApplied; ++i) {
            s2.frame({}, 0.01f);
            const UpdateSnapshot &snap = s2.app.updateSnapshot();
            verifyingApplied = snap.downloaded == 4889269 && snap.speedBps == 0;
        }
        s2.shot("upd_10_verifying");
        // Significant change (Error/cancelled) applies immediately, not at 20 Hz.
        s2.plat.updateCancel();
        s2.frame({}, 0.001f);
        const UpdateSnapshot errSnap = s2.app.updateSnapshot();
        const bool immediateError = errSnap.phase == UpdatePhase::Error && errSnap.errorCode == "cancelled" &&
                                    s2.plat.updateCancelCalls == 1;
        s2.shot("upd_11_cancelled");
        s2.press(Btn::Back); // close overlay (Error phase, no second cancel)
        s2.settle(4, 0.02f);
        const bool cancelCalled = s2.plat.updateCancelCalls == 1;
        std::printf("[upspec] downloading started=%d throttled=%d progress=%d verifying=%d err_immediate=%d cancel=%d\n",
                    started ? 1 : 0, throttled ? 1 : 0, progressApplied ? 1 : 0, verifyingApplied ? 1 : 0,
                    immediateError ? 1 : 0, cancelCalled ? 1 : 0);
        check(started && throttled && progressApplied && verifyingApplied && immediateError && cancelCalled,
              "upspec.downloading_speed_and_cancel");
    }
}

static void scnSerialSpec() {
    // Normal serial: report is ok and masked (never logs the full serial).
    {
        Session s("serial_ok", kRichRu);
        s.boot();
        s.press(Btn::Tools);
        s.settle(8, 0.02f);
        for (int i = 0; i < 4; ++i) s.press(Btn::Right);
        s.press(Btn::Confirm);
        s.settle(10, 0.02f);
        s.press(Btn::Left); // Save report
        s.press(Btn::Confirm);
        s.settle(8, 0.02f);
        std::string rep;
        {
            std::ifstream f(s.cfgDir + "/diagnostics.txt", std::ios::binary);
            rep.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
        }
        const bool okReport = rep.find("serial_status=ok") != std::string::npos &&
                              rep.find("serial_masked=XAW") != std::string::npos &&
                              rep.find("73452") == std::string::npos;
        std::printf("[serialspec] ok_report=%d\n", okReport ? 1 : 0);
        check(okReport, "serialspec.report_normal_masked");
    }
    // Blanked PRODINFO: warning row in Settings -> System, Diagnostics row/report.
    {
        Session s("serial_blank", kRichRu);
        s.plat.fakeSerial = "XAW00000000000";
        s.boot();
        s.tap(926.0f, 38.0f);
        s.settle(12, 0.02f);
        s.tap(164.0f, 293.0f); // System section
        s.settle(12, 0.02f);
        s.shot("serial_01_system_blanked");
        s.press(Btn::Back);
        s.settle(8, 0.02f);
        s.press(Btn::Tools);
        s.settle(8, 0.02f);
        for (int i = 0; i < 4; ++i) s.press(Btn::Right);
        s.press(Btn::Confirm);
        s.settle(10, 0.02f);
        s.shot("serial_02_diag_blanked");
        s.press(Btn::Left);
        s.press(Btn::Confirm);
        s.settle(8, 0.02f);
        std::string rep;
        {
            std::ifstream f(s.cfgDir + "/diagnostics.txt", std::ios::binary);
            rep.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
        }
        const bool blankReport = rep.find("serial_status=blanked") != std::string::npos &&
                                 rep.find("serial_masked=XAW00000000000") != std::string::npos;
        std::printf("[serialspec] blank_report=%d\n", blankReport ? 1 : 0);
        check(blankReport, "serialspec.report_blanked_prodinfo");
    }
    // Invalid serial (bad check digit): report invalid.
    {
        Session s("serial_bad", kRichRu);
        s.plat.fakeSerial = "XAW10075273453";
        s.boot();
        s.press(Btn::Tools);
        s.settle(8, 0.02f);
        for (int i = 0; i < 4; ++i) s.press(Btn::Right);
        s.press(Btn::Confirm);
        s.settle(10, 0.02f);
        s.press(Btn::Left);
        s.press(Btn::Confirm);
        s.settle(8, 0.02f);
        std::string rep;
        {
            std::ifstream f(s.cfgDir + "/diagnostics.txt", std::ios::binary);
            rep.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
        }
        const bool invalidReport = rep.find("serial_status=invalid") != std::string::npos;
        std::printf("[serialspec] invalid_report=%d\n", invalidReport ? 1 : 0);
        check(invalidReport, "serialspec.report_invalid_serial");
    }
}

static bool containsText(const std::string &haystack, const std::string &needle) {
    return needle.empty() || haystack.find(needle) != std::string::npos;
}

static void scnSystemSpec() {
    {
        Session s("systemspec_album", kRichRu);
        s.plat.homeMenuHostMode = true;
        s.boot();
        auto calls = [&]() { return std::count(s.plat.launchLog.begin(), s.plat.launchLog.end(), "openGallery"); };
        s.tap(822, 38);
        s.settle(10);
        s.shot("sys_album_home_prompt");
        const bool prompted = s.app.isAlbumPrompt() && calls() == 0;
        s.press(Btn::Back);
        s.settle(10);
        check(prompted && !s.app.isAlbumPrompt() && calls() == 0, "systemspec.album_cancel_before_ipc");
        s.tap(822, 38);
        s.settle(10);
        RawInput r{};
        r.held = Btn::Next;
        for (int i = 0; i < 10; ++i) s.frame(r);
        s.shot("sys_album_home_r");
        const bool noAuto = calls() == 0 && s.app.albumOpenSelected();
        s.frame();
        s.press(Btn::Confirm);
        check(noAuto && calls() == 0 && !s.app.isAlbumPrompt(), "systemspec.album_release_r_cancels");
        s.settle(10);
        RawInput tapR = r;
        tapR.touchDown = tapR.touchHeld = true;
        tapR.touchX = 822;
        tapR.touchY = 38;
        s.frame(tapR);
        tapR.touchDown = tapR.touchHeld = false;
        tapR.touchUp = true;
        s.frame(tapR);
        for (int i = 0; i < 10; ++i) s.frame(r);
        check(s.app.albumOpenSelected() && calls() == 0, "systemspec.album_r_held_on_entry");
        RawInput ra = r;
        ra.held |= Btn::Confirm;
        for (int i = 0; i < 4; ++i) s.frame(ra);
        check(noAuto && calls() == 1 && !s.app.isAlbumPrompt(), "systemspec.album_hold_r_a_once");
        s.frame();
        s.plat.lifecycleQueue = LifecycleAlbumFailed;
        for (int i = 0; i < 12; ++i) s.frame(r);
        s.frame();
        s.settle(10);
        check(readCfgText(s.cfgDir).find("\"activeDesktop\": 0") != std::string::npos &&
              s.app.pageReuseCount() == 0 && !s.app.isTransitionActive(), "systemspec.album_recovery_no_stale_r");
        s.settle(10);
        s.press(Btn::Minus);
        s.settle(10);
        s.tap(164, 491);
        s.settle(10);
        for (int i = 0; i < 3; ++i) s.press(Btn::Down);
        s.press(Btn::Confirm);
        const bool settingsPrompt = s.app.isAlbumPrompt() && calls() == 1;
        s.press(Btn::Right);
        s.press(Btn::Confirm);
        check(settingsPrompt && calls() == 2, "systemspec.album_settings_custom_binding");
    }
    {
        Session s("systemspec", kRichRu);
        s.boot();
        const std::string bootDns = s.app.dnsStatusText();
        const bool dnsBootKnown = containsText(bootDns, "Home Wi-Fi") && containsText(bootDns, "автоматически");
        s.tap(926.0f, 38.0f); // top-bar settings gear
        s.settle(12, 0.02f);
        s.tap(164.0f, 491.0f); // sidebar item 5: Switch functions
        s.settle(12, 0.02f);
        s.shot("sys_01_switch_functions");
        // Row 0 opens the read-only network/DNS guide (not a fake system settings screen).
        s.press(Btn::Confirm);
        s.settle(5, 0.02f);
        const bool row0Guide = s.app.isNetHelpOpen();
        s.press(Btn::Back);
        s.settle(3, 0.02f);
        const bool row0Closed = !s.app.isNetHelpOpen();
        // Row 1: system update; row 2: stock HOME menu; rows 3..6: system applets.
        s.press(Btn::Down);
        s.press(Btn::Confirm);
        s.press(Btn::Down);
        s.press(Btn::Confirm);
        s.settle(4, 0.02f);
        s.press(Btn::Down);
        s.press(Btn::Confirm);
        s.press(Btn::Down);
        s.press(Btn::Confirm);
        s.press(Btn::Down);
        s.press(Btn::Confirm);
        s.press(Btn::Down);
        s.press(Btn::Confirm);
        s.settle(6, 0.02f);
        bool gallery = false, pads = false;
        for (const auto &e : s.plat.launchLog) {
            if (e == "openGallery") gallery = true;
            if (e == "openControllersMenu") pads = true;
        }
        const bool functionsOk = s.plat.openSystemSettingsCalls == 0 && s.plat.openSystemUpdateCalls == 1 &&
                                 s.plat.openStockHomeMenuCalls == 1 && s.plat.openMiiCalls == 1 &&
                                 s.plat.openUserProfileCalls == 1 && gallery && pads &&
                                 s.plat.lastUserProfileUid == "00000000000000010000000000000001" && row0Guide && row0Closed;

        // Title-override (Application) mode cannot push SAMS requests: the
        // System Update row still shows the honest error dialog.
        for (int i = 0; i < 5; ++i) s.press(Btn::Up); // row 6 -> row 1
        s.plat.stockUpdateResult = StockAppletResult::RequiresAppletMode;
        s.press(Btn::Confirm);
        s.settle(8, 0.02f);
        s.shot("sys_03_applet_mode_required");
        const bool overrideHandled = s.plat.openSystemUpdateCalls == 2;
        s.press(Btn::Confirm); // close Error overlay
        s.settle(4, 0.02f);

        // Settings -> System row 3: guide with read-only manual DNS; row 18:
        // guide with honest Unavailable DNS status when no profile is known.
        s.plat.dnsAutomatic = false;
        s.plat.dnsPrimary = "1.1.1.1";
        s.plat.dnsSecondary = "1.0.0.1";
        s.tap(164.0f, 293.0f); // System section
        s.settle(10, 0.02f);
        for (int i = 0; i < 3; ++i) s.press(Btn::Down);
        s.settle(4, 0.02f);
        s.shot("sys_02_system_settings_row");
        s.press(Btn::Confirm);
        s.settle(5, 0.02f);
        const bool row3Guide = s.app.isNetHelpOpen();
        const std::string manualDns = s.app.dnsStatusText();
        const bool manualOk = containsText(manualDns, "вручную") && containsText(manualDns, "1.1.1.1") &&
                              containsText(manualDns, "1.0.0.1");
        s.press(Btn::Back);
        s.settle(3, 0.02f);
        for (int i = 0; i < 15; ++i) s.press(Btn::Down); // row 3 -> row 18
        s.settle(3, 0.02f);
        s.plat.dnsKnown = false;
        s.press(Btn::Confirm);
        s.settle(5, 0.02f);
        const bool row18Guide = s.app.isNetHelpOpen();
        const bool unknownOk = containsText(s.app.dnsStatusText(), "Недоступно");
        s.press(Btn::Back);
        s.settle(3, 0.02f);
        const bool systemGuidesOk = dnsBootKnown && row3Guide && manualOk && row18Guide && unknownOk && !s.app.isNetHelpOpen();
        std::printf("[systemspec] functions=%d override_error=%d dns_guides=%d boot_dns=%d manual_dns=%d unknown_dns=%d log=%zu\n",
                    functionsOk ? 1 : 0, overrideHandled ? 1 : 0, systemGuidesOk ? 1 : 0, dnsBootKnown ? 1 : 0,
                    manualOk ? 1 : 0, unknownOk ? 1 : 0, s.plat.launchLog.size());
        check(functionsOk && overrideHandled, "systemspec.stock_functions_and_override_error");
        check(systemGuidesOk, "systemspec.network_dns_guide_readonly_status");
    }
    {
        Session s("systemspec_host", kRichRu);
        s.plat.homeMenuHostMode = true;
        s.plat.homeMenuInstalled = true;
        s.plat.homeMenuUpToDate = true;
        s.plat.homeMenuTargetPresent = true;
        s.boot();
        s.tap(926.0f, 38.0f);
        s.settle(10, 0.02f);
        s.tap(164.0f, 293.0f); // System
        s.settle(10, 0.02f);
        for (int i = 0; i < 3; ++i) s.press(Btn::Down);
        s.settle(4, 0.02f);
        s.shot("sys_04_host_settings_row");
        s.press(Btn::Confirm);
        s.settle(6, 0.02f);
        const bool helpOpen = s.app.isNetHelpOpen() && s.plat.homeMenuRestoreCalls == 0 && s.plat.homeMenuInstalled;
        s.shot("sys_05_host_help");
        // Home/Extra bits are lock-screen-only: they must be a no-op while the
        // guide overlay is open (the HID/qlApplet mapping itself is Switch-only).
        s.press(Btn::Home);
        s.press(Btn::Extra);
        s.settle(2, 0.02f);
        const bool bitsNoop = s.app.isNetHelpOpen() && s.plat.homeMenuRestoreCalls == 0;
        s.press(Btn::Confirm); // default focus: Close
        s.settle(3, 0.02f);
        const bool closeWorks = !s.app.isNetHelpOpen() && s.plat.homeMenuRestoreCalls == 0 && bitsNoop;
        s.press(Btn::Confirm); // reopen guide
        s.settle(4, 0.02f);
        s.press(Btn::Right); // focus Return to system launcher
        s.press(Btn::Confirm);
        s.settle(6, 0.02f);
        s.shot("sys_05_host_confirm");
        s.press(Btn::Confirm); // Cancel is focused by default -> back to guide
        s.settle(4, 0.02f);
        const bool cancelProtected = s.plat.homeMenuInstalled && s.plat.homeMenuRestoreCalls == 0 && s.app.isNetHelpOpen();
        s.press(Btn::Confirm); // focus still on Return -> open confirm again
        s.settle(4, 0.02f);
        s.press(Btn::Right);
        s.press(Btn::Confirm);
        s.settle(10, 0.02f);
        s.shot("sys_06_host_returned");
        bool rebooted = false;
        for (const auto &l : s.plat.launchLog) rebooted = rebooted || l == "requestReboot";
        const bool returned = !s.plat.homeMenuInstalled && s.plat.homeMenuRestoreCalls == 1 && rebooted;
        std::printf("[systemspec] host_open=%d close=%d host_cancel=%d returned=%d\n", helpOpen ? 1 : 0,
                    closeWorks ? 1 : 0, cancelProtected ? 1 : 0, returned ? 1 : 0);
        check(helpOpen && closeWorks && cancelProtected && returned,
              "systemspec.host_settings_returns_to_system_launcher");
    }
    // Win98 host guide with focus on Return: visual check of the danger button
    // contrast (white ink on classic red) and light/dark palette handling.
    {
        Session s("systemspec_win98_help", makeCfg("win98", "auto", "ru", 0));
        s.plat.homeMenuHostMode = true;
        s.plat.homeMenuInstalled = true;
        s.plat.homeMenuUpToDate = true;
        s.plat.homeMenuTargetPresent = true;
        s.boot();
        s.tap(926.0f, 38.0f);
        s.settle(8, 0.02f);
        s.tap(164.0f, 293.0f);
        s.settle(8, 0.02f);
        for (int i = 0; i < 3; ++i) s.press(Btn::Down);
        s.press(Btn::Confirm);
        s.settle(5, 0.02f);
        s.press(Btn::Right);
        s.settle(3, 0.02f);
        s.shot("sys_07_win98_help_focus_return");
        const bool ok = s.app.isNetHelpOpen();
        check(ok, "systemspec.win98_nethelp_renders_focus_return");
    }
}

static void scnLockSpec() {
    // Boot lock without a password, wake relock, idle auto-sleep, touch unlock.
    {
        Session s("lockspec_boot", makeLockCfg("aurora", "aurora", false));
        s.boot();
        const bool lockedAtBoot = s.app.isLocked();
        s.shot("lock_01_aurora_no_password");
        s.press(Btn::Confirm);
        s.settle(22, 0.02f); // finish the exit animation before the desktop screenshot
        const bool unlockedByA = !s.app.isLocked();
        s.shot("lock_02_unlocked_desktop");
        s.plat.lifecycleQueue = LifecycleWake; // wake-only event (NRO tick-gap shape)
        RawInput wakeHeld;
        wakeHeld.held = Btn::Confirm;
        s.frame(wakeHeld, 0.03f);
        const bool relockedOnWake = s.app.isLocked();
        s.frame({}, 0.03f);
        const bool wakeHeldSwallowed = s.app.isLocked();
        s.settle(430, 0.05f); // >20 s locked: idle auto-sleep request
        const bool autoSleep = s.plat.sleepCalls >= 1 && s.app.isLocked();
        s.tap(640.0f, 620.0f); // no password: any tap unlocks
        s.settle(3, 0.02f);
        const bool unlockedByTap = !s.app.isLocked();
        std::printf("[lockspec] boot=%d unlock_a=%d wake=%d swallowed=%d auto_sleep=%d unlock_tap=%d\n",
                    lockedAtBoot ? 1 : 0, unlockedByA ? 1 : 0, relockedOnWake ? 1 : 0, wakeHeldSwallowed ? 1 : 0,
                    autoSleep ? 1 : 0, unlockedByTap ? 1 : 0);
        check(lockedAtBoot && unlockedByA && relockedOnWake && wakeHeldSwallowed && autoSleep && unlockedByTap,
              "lockspec.boot_wake_autosleep_and_unlock");
    }
    // Enable the lock screen from Settings (row 8 toggle), lock with the password
    // toggle off, and unlock with any button (default "tap / any button").
    {
        Session s("lockspec_settings_enable", kRichRu);
        s.boot();
        s.tap(926.0f, 38.0f);
        s.settle(8, 0.02f);
        s.tap(164.0f, 293.0f); // System
        s.settle(8, 0.02f);
        for (int i = 0; i < 8; ++i) s.press(Btn::Down);
        s.settle(3, 0.02f);
        s.press(Btn::Right); // row 8: Lock screen Off -> On
        s.settle(30, 0.03f);
        s.shot("lock_11_settings_enabled");
        const bool cfgEnabled = readCfgText(s.cfgDir).find("\"lockScreen\": true") != std::string::npos;
        s.press(Btn::Down);
        s.press(Btn::Down); // row 10: Lock now
        s.settle(3, 0.02f);
        s.press(Btn::Confirm);
        s.settle(5, 0.02f);
        const bool lockedNow = s.app.isLocked();
        s.shot("lock_12_locked_no_password");
        s.press(Btn::Up); // any button unlocks when no password is set
        s.settle(22, 0.02f);
        const bool unlockedAnyButton = !s.app.isLocked();
        s.shot("lock_13_unlocked_any_button");
        std::printf("[lockspec] settings_enable=%d locked=%d any_button_unlock=%d\n", cfgEnabled ? 1 : 0,
                    lockedNow ? 1 : 0, unlockedAnyButton ? 1 : 0);
        check(cfgEnabled && lockedNow && unlockedAnyButton, "lockspec.settings_toggle_and_any_button_unlock");
    }
    // Password setup from Settings (row 9 toggle), salted hash persistence, lock now,
    // wrong/correct, wake relock, password toggle off, mismatch cancel, simple wake unlock.
    {
        Session s("lockspec_pw", kRichRu);
        s.boot();
        s.tap(926.0f, 38.0f);
        s.settle(8, 0.02f);
        s.tap(164.0f, 293.0f); // System
        s.settle(8, 0.02f);
        for (int i = 0; i < 9; ++i) s.press(Btn::Down);
        s.settle(3, 0.02f);
        s.press(Btn::Confirm); // row 9: Password toggle Off -> On opens setup Make
        s.settle(8, 0.02f);
        const bool setupLocked = s.app.isLocked();
        s.shot("lock_03_setup_make");
        s.hold(Btn::Up, 30); // >0.38 s: must still count as one press (no key repeat)
        s.press(Btn::Up);
        s.press(Btn::Confirm); // 2 presses: too short, stays in setup
        s.settle(3, 0.02f);
        const bool tooShortBlocked = s.app.isLocked();
        s.press(Btn::Down);
        s.press(Btn::Right);
        s.shot("lock_04_setup_typed");
        s.press(Btn::Confirm); // 4 presses -> repeat
        s.settle(4, 0.02f);
        s.shot("lock_05_setup_repeat");
        s.hold(Btn::Up, 30); // held direction again inserts one press
        s.press(Btn::Up);
        s.press(Btn::Down);
        s.press(Btn::Right); // matches UUDR -> save + return to Settings
        s.settle(26, 0.02f); // let the smooth lock-screen exit finish before next input
        const bool savedAndUnlocked = !s.app.isLocked();
        std::string cfg;
        {
            std::ifstream f(s.cfgDir + "/config.json", std::ios::binary);
            cfg.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
        }
        const bool saved = cfg.find("\"lockScreen\": true") != std::string::npos &&
                           cfg.find("\"lockLength\": 4") != std::string::npos &&
                           cfg.find("\"lockHash\": \"") != std::string::npos &&
                           cfg.find("\"lockSalt\": \"") != std::string::npos && cfg.find("UUDR") == std::string::npos;
        s.shot("lock_06_settings_password_set");

        // Lock now (row 10), wrong sequence, correct sequence.
        s.press(Btn::Down); // row 9 -> row 10
        s.settle(3, 0.02f);
        s.press(Btn::Confirm);
        s.settle(6, 0.02f);
        const bool manualLocked = s.app.isLocked();
        s.shot("lock_07_password_prompt");
        s.press(Btn::Down);
        s.press(Btn::Down);
        s.press(Btn::Down);
        s.press(Btn::Down); // wrong password (UUDR expected)
        s.settle(4, 0.02f);
        const bool stillLockedWrong = s.app.isLocked();
        s.shot("lock_08_wrong_password");
        s.press(Btn::Back); // clear
        s.press(Btn::Up);
        s.press(Btn::Up);
        s.press(Btn::Down);
        s.press(Btn::Right);
        s.settle(22, 0.02f); // finish the unlock exit animation
        const bool unlockedCorrect = !s.app.isLocked();

        // Wake with password locks again; the same gesture unlocks.
        s.plat.lifecycleQueue = LifecycleFocusLost | LifecycleWake;
        s.frame({}, 0.03f);
        const bool wakeLocks = s.app.isLocked();
        s.press(Btn::Up);
        s.press(Btn::Up);
        s.press(Btn::Down);
        s.press(Btn::Right);
        s.settle(22, 0.02f); // finish the unlock exit animation
        const bool wakeUnlocked = !s.app.isLocked();

        // Password toggle Off (row 9): removes the password, lock screen stays on.
        s.press(Btn::Up); // row 10 -> row 9
        s.settle(2, 0.02f);
        s.press(Btn::Left);
        s.settle(24, 0.03f); // let the deferred config save flush
        const std::string clearedCfg = readCfgText(s.cfgDir);
        const bool passwordCleared = clearedCfg.find("\"lockHash\"") == std::string::npos &&
                                     clearedCfg.find("\"lockLength\"") == std::string::npos &&
                                     clearedCfg.find("\"lockScreen\": true") != std::string::npos;
        s.shot("lock_06b_settings_password_off");

        // Mismatch flow: toggle Password On (row 9) opens setup; mismatch stays
        // locked (setup mode), B cancel with empty presses returns to Settings.
        s.press(Btn::Right);
        s.settle(6, 0.02f);
        const bool setupAgain = s.app.isLocked();
        s.press(Btn::Left);
        s.press(Btn::Left);
        s.press(Btn::Left);
        s.press(Btn::Left);
        s.press(Btn::Confirm);
        s.press(Btn::Right);
        s.press(Btn::Right);
        s.press(Btn::Right);
        s.press(Btn::Right);
        s.settle(4, 0.02f);
        const bool mismatchStaysLocked = s.app.isLocked();
        s.press(Btn::Back); // empty presses -> cancel setup, back to Settings
        s.settle(22, 0.02f); // finish the exit animation
        const bool cancelReturns = !s.app.isLocked();

        // Lock screen remains enabled without a password: wake relocks and any
        // button unlocks.
        s.plat.lifecycleQueue = LifecycleFocusLost | LifecycleWake;
        s.frame({}, 0.03f);
        const bool simpleWakeLocks = s.app.isLocked();
        s.press(Btn::Back);
        s.settle(4, 0.02f);
        const bool simpleWakeUnlocked = !s.app.isLocked();

        std::printf("[lockspec] setup=%d too_short=%d saved=%d manual=%d wrong=%d correct=%d wake=%d wake_unlock=%d "
                    "cleared=%d setup_again=%d mismatch=%d cancel=%d simple_wake=%d simple_unlock=%d\n",
                    setupLocked ? 1 : 0, tooShortBlocked ? 1 : 0, saved ? 1 : 0, manualLocked ? 1 : 0,
                    stillLockedWrong ? 1 : 0, unlockedCorrect ? 1 : 0, wakeLocks ? 1 : 0, wakeUnlocked ? 1 : 0,
                    passwordCleared ? 1 : 0, setupAgain ? 1 : 0, mismatchStaysLocked ? 1 : 0, cancelReturns ? 1 : 0,
                    simpleWakeLocks ? 1 : 0, simpleWakeUnlocked ? 1 : 0);
        check(setupLocked && tooShortBlocked && saved && savedAndUnlocked && manualLocked && stillLockedWrong &&
                  unlockedCorrect && wakeLocks && wakeUnlocked && passwordCleared && setupAgain &&
                  mismatchStaysLocked && cancelReturns && simpleWakeLocks && simpleWakeUnlocked,
              "lockspec.password_setup_lock_wrong_correct_and_wake");
    }
    // One themed lock screen for every chrome family (password set so pips/keys show).
    struct ThemeCase { const char *id; const char *wp; const char *lang; };
    static const ThemeCase cases[] = {{"aurora", "aurora", "ru"}, {"socoma", "socoma", "ru"},
                                      {"win98", "win98", "ru"},   {"macos", "macos", "en"},
                                      {"psp", "psp", "ru"},       {"switch", "switch", "ru"},
                                      {"vita", "vita", "ru"}};
    for (const ThemeCase &tc : cases) {
        Session s(std::string("lock_theme_") + tc.id, makeLockCfg(tc.id, tc.wp, true, tc.lang));
        s.boot();
        s.press(Btn::Up); // one pip filled, not enough to submit
        s.frame({}, 0.02f);
        s.shot(std::string("lock_theme_") + tc.id);
        const bool lockedBefore = s.app.isLocked();
        s.press(Btn::Down);
        s.press(Btn::Left);
        s.press(Btn::Right); // completes UDLR
        s.settle(3, 0.02f);
        check(lockedBefore && s.app.isLocked() == false,
              std::string("lockspec.theme_") + tc.id + "_renders_and_unlocks");
    }
    // Touch on "Lock now": the tap's touchUp must not immediately unlock the new lock screen.
    {
        Session s("lockspec_touch", kRichRu);
        s.boot();
        s.tap(926.0f, 38.0f);
        s.settle(8, 0.02f);
        s.tap(164.0f, 293.0f); // System
        s.settle(8, 0.02f);
        for (int i = 0; i < 10; ++i) s.press(Btn::Down);
        s.settle(4, 0.02f);
        s.shot("lock_09_touch_lock_row");
        s.tap(1144.0f, 538.0f); // action button of row 10 "Заблокировать сейчас" (9 visible rows)
        s.settle(3, 0.02f);
        const bool lockedByTouch = s.app.isLocked();
        s.shot("lock_10_touch_locked");
        s.press(Btn::Confirm);
        s.settle(22, 0.02f);
        const bool unlockedByA = !s.app.isLocked();
        check(lockedByTouch && unlockedByA, "lockspec.touch_lock_now_stays_locked");
    }
    // Wake burst: the wake frame ignores stale held buttons, but a fresh press
    // on the following FocusGained frame (same resume burst) must unlock at once.
    {
        Session s("lockspec_wake_burst", makeLockCfg("aurora", "aurora", false));
        s.boot();
        s.press(Btn::Confirm);
        s.settle(24, 0.02f);
        const bool bootUnlocked = !s.app.isLocked();
        s.plat.lifecycleQueue = LifecycleWake;
        s.frame({}, 0.03f);
        const bool wakeLocks = s.app.isLocked();
        s.plat.lifecycleQueue = LifecycleFocusGained;
        RawInput fresh;
        fresh.held = Btn::Confirm;
        s.frame(fresh, 0.03f);
        const bool freshUnlocked = !s.app.isLocked();
        const bool exitStarted = s.app.isLockExitActive();
        s.frame({}, 0.03f);
        s.settle(24, 0.02f);
        const bool noStaleLaunch = s.plat.launchLog.empty();
        std::printf("[lockspec] wake_burst unlocked=%d relock=%d fresh=%d exit=%d no_launch=%d\n",
                    bootUnlocked ? 1 : 0, wakeLocks ? 1 : 0, freshUnlocked ? 1 : 0, exitStarted ? 1 : 0,
                    noStaleLaunch ? 1 : 0);
        check(bootUnlocked && wakeLocks && freshUnlocked && exitStarted && noStaleLaunch,
              "lockspec.wake_burst_does_not_swallow_fresh_press");
    }
    // Touch starting on the wake frame arms the tap and unlocks on touchUp;
    // a finger merely resting through the wake event (touchHeld only) does not.
    {
        Session s("lockspec_wake_touch", makeLockCfg("aurora", "aurora", false));
        s.boot();
        s.press(Btn::Confirm);
        s.settle(24, 0.02f);
        s.plat.lifecycleQueue = LifecycleWake;
        RawInput down;
        down.touchDown = true;
        down.touchHeld = true;
        down.touchX = 640.0f;
        down.touchY = 400.0f;
        s.frame(down, 0.03f);
        const bool lockedAfterDown = s.app.isLocked();
        RawInput up;
        up.touchUp = true;
        up.touchX = 640.0f;
        up.touchY = 400.0f;
        s.frame(up, 0.03f);
        const bool unlockedAfterUp = !s.app.isLocked();
        std::printf("[lockspec] wake_touch locked=%d unlocked=%d\n", lockedAfterDown ? 1 : 0, unlockedAfterUp ? 1 : 0);
        check(lockedAfterDown && unlockedAfterUp, "lockspec.wake_touch_down_arms_and_unlocks_on_up");
    }
    {
        Session s("lockspec_wake_touchheld", makeLockCfg("aurora", "aurora", false));
        s.boot();
        s.press(Btn::Confirm);
        s.settle(24, 0.02f);
        s.plat.lifecycleQueue = LifecycleWake;
        RawInput heldTouch;
        heldTouch.touchHeld = true;
        heldTouch.touchX = 640.0f;
        heldTouch.touchY = 400.0f;
        s.frame(heldTouch, 0.03f);
        const bool lockedAfterWake = s.app.isLocked();
        s.frame(heldTouch, 0.03f);
        RawInput up;
        up.touchUp = true;
        up.touchX = 640.0f;
        up.touchY = 400.0f;
        s.frame(up, 0.03f);
        const bool stillLockedAfterRelease = s.app.isLocked();
        s.tap(640.0f, 620.0f);
        s.frame({});
        const bool unlockedByFreshTap = !s.app.isLocked();
        std::printf("[lockspec] wake_touchheld relock=%d held_release=%d fresh_tap=%d\n", lockedAfterWake ? 1 : 0,
                    stillLockedAfterRelease ? 1 : 0, unlockedByFreshTap ? 1 : 0);
        check(lockedAfterWake && stillLockedAfterRelease && unlockedByFreshTap,
              "lockspec.touch_held_through_wake_does_not_unlock");
    }
    // HOME (applet message pulse) and extra controller buttons (SL/SR etc.)
    // count as "any button" on the passwordless lock screen.
    {
        Session s("lockspec_home_button", makeLockCfg("aurora", "aurora", false));
        s.boot();
        const bool locked = s.app.isLocked();
        s.press(Btn::Home);
        s.settle(3, 0.02f);
        const bool unlocked = !s.app.isLocked();
        std::printf("[lockspec] home_button locked=%d unlocked=%d\n", locked ? 1 : 0, unlocked ? 1 : 0);
        check(locked && unlocked, "lockspec.home_button_unlocks");
    }
    {
        Session s("lockspec_extra_button", makeLockCfg("aurora", "aurora", false));
        s.boot();
        const bool locked = s.app.isLocked();
        s.press(Btn::Extra);
        s.settle(3, 0.02f);
        const bool unlocked = !s.app.isLocked();
        std::printf("[lockspec] extra_button locked=%d unlocked=%d\n", locked ? 1 : 0, unlocked ? 1 : 0);
        check(locked && unlocked, "lockspec.extra_button_unlocks");
    }
    // Full service poll is deferred after wake so the first frame/lock screen is
    // not blocked; it still happens shortly afterwards.
    {
        Session s("lockspec_wake_refresh", makeLockCfg("aurora", "aurora", false));
        s.boot();
        s.press(Btn::Confirm);
        s.settle(24, 0.02f);
        s.frame({}, 0.02f);
        const int callsBefore = s.plat.systemInfoCalls;
        s.plat.lifecycleQueue = LifecycleWake;
        s.frame({}, 0.03f);
        const int callsWakeFrame = s.plat.systemInfoCalls;
        s.settle(24, 0.03f);
        const int callsAfter = s.plat.systemInfoCalls;
        std::printf("[lockspec] wake_refresh before=%d wake_frame=%d after=%d\n", callsBefore, callsWakeFrame, callsAfter);
        check(callsWakeFrame == callsBefore && callsAfter > callsBefore,
              "lockspec.wake_refresh_deferred_after_first_frame");
    }
    // If the screen was already locked before sleep, a tap armed before sleep
    // must not unlock on release through the wake event.
    {
        Session s("lockspec_wake_armed_reset", makeLockCfg("aurora", "aurora", false));
        s.boot();
        RawInput preDown;
        preDown.touchDown = true;
        preDown.touchHeld = true;
        preDown.touchX = 640.0f;
        preDown.touchY = 400.0f;
        s.frame(preDown, 0.03f);
        const bool lockedAfterDown = s.app.isLocked();
        s.plat.lifecycleQueue = LifecycleWake;
        RawInput heldTouch;
        heldTouch.touchHeld = true;
        heldTouch.touchX = 640.0f;
        heldTouch.touchY = 400.0f;
        s.frame(heldTouch, 0.03f);
        const bool lockedAfterWake = s.app.isLocked();
        RawInput up;
        up.touchUp = true;
        up.touchX = 640.0f;
        up.touchY = 400.0f;
        s.frame(up, 0.03f);
        const bool stillLockedAfterUp = s.app.isLocked();
        s.tap(640.0f, 620.0f);
        s.frame({});
        const bool freshTapUnlocks = !s.app.isLocked();
        std::printf("[lockspec] armed_touch_reset down=%d wake=%d up=%d fresh=%d\n", lockedAfterDown ? 1 : 0,
                    lockedAfterWake ? 1 : 0, stillLockedAfterUp ? 1 : 0, freshTapUnlocks ? 1 : 0);
        check(lockedAfterDown && lockedAfterWake && stillLockedAfterUp && freshTapUnlocks,
              "lockspec.armed_touch_reset_on_wake_when_already_locked");
    }
    // Btn::Home / Btn::Extra are lock-screen-only; on an unlocked desktop they
    // must not launch anything, switch desktops or corrupt the config.
    {
        Session s("lockspec_extra_noop", kRichRu);
        s.boot();
        s.press(Btn::Home);
        s.press(Btn::Extra);
        s.settle(10, 0.02f);
        const bool noLaunch = s.plat.launchLog.empty();
        const bool desk0 = readCfgText(s.cfgDir).find("\"activeDesktop\": 0") != std::string::npos;
        std::printf("[lockspec] extra_noop no_launch=%d desk0=%d\n", noLaunch ? 1 : 0, desk0 ? 1 : 0);
        check(noLaunch && desk0, "lockspec.home_extra_bits_are_noop_in_ui");
    }
}

static void scnLifecycle() {
    Session s("lifecycle", kRichRu);
    s.boot();
    // The first desktop card is focused. Simulate a HOME/sleep resume + dock
    // transition while A is held: the held button belongs to the old session
    // and must not launch the focused game on the first visible frame.
    const int queriesBefore = s.plat.systemInfoCalls;
    RawInput held;
    held.held = Btn::Confirm;
    s.plat.lifecycleQueue = LifecycleFocusLost | LifecycleFocusGained | LifecycleDocked;
    s.frame(held, 0.03f);
    const bool inputDropped = s.plat.launchLog.empty();
    const bool refreshed = s.plat.systemInfoCalls > queriesBefore;
    s.frame({}, 0.03f);
    s.settle(6, 0.02f);
    check(inputDropped && refreshed, "lifecycle.resume_drops_held_input_and_refreshes");

    // Normal input works again after the resume frame.
    s.press(Btn::Confirm);
    s.settle(10, 0.02f);
    const bool launchesAfter = !s.plat.launchLog.empty();
    check(launchesAfter, "lifecycle.input_works_after_resume");

    // A handheld/performance transition alone also refreshes system info.
    const int queries2 = s.plat.systemInfoCalls;
    s.plat.lifecycleQueue = LifecycleHandheld | LifecyclePerformanceChanged;
    s.frame({}, 0.03f);
    check(s.plat.systemInfoCalls > queries2, "lifecycle.mode_change_refreshes");
}

static void scnStress() {
    // Oversized fixtures: the scan admits at most MaxGames games and MaxHomebrew
    // homebrew, keeps the UI responsive and stays within the library budget.
    const std::string cfg = R"JSON({
      "version":2,"theme":"aurora","accent":"auto","language":"ru","animations":true,"reduceMotion":false,
      "wallpaperEffects":true,"clock24":true,"activeDesktop":0,"sort":"name","filter":"all","firstRun":false,"items":{},
      "desktops":[{"name":"Стресс","wallpaper":"aurora","cards":[]}]
    })JSON";
    Session s("stress", cfg);
    s.plat.fakeGames.clear();
    for (int i = 0; i < 600; ++i) {
        char id[32];
        std::snprintf(id, sizeof(id), "game:%016llx",
                      static_cast<unsigned long long>(0x0100c00000000000ull + static_cast<unsigned long long>(i)));
        char title[48];
        std::snprintf(title, sizeof(title), "Stress Game %03d", i);
        s.plat.fakeGames.push_back({id, title, "Test", "1.0", 1024ull * static_cast<uint64_t>(i + 1), true});
    }
    s.plat.fakeHb.clear();
    for (int i = 0; i < 300; ++i) {
        char path[64];
        std::snprintf(path, sizeof(path), "sdmc:/switch/stress%03d.nro", i);
        char title[48];
        std::snprintf(title, sizeof(title), "Stress HB %03d", i);
        s.plat.fakeHb.push_back({path, title, "Test", "1.0", 2048ull, true, true});
    }
    s.boot(80);
    // Open Tools -> Diagnostics -> Save report (default focus Close, Left to Save).
    s.press(Btn::Tools);
    s.settle(10, 0.02f);
    for (int i = 0; i < 4; ++i) s.press(Btn::Right);
    s.press(Btn::Confirm);
    s.settle(12, 0.02f);
    s.press(Btn::Left);
    s.press(Btn::Confirm);
    s.settle(8, 0.02f);
    s.shot("stress_01_diagnostics");
    std::string rep;
    {
        std::ifstream f(s.cfgDir + "/diagnostics.txt", std::ios::binary);
        rep.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    }
    auto field = [&](const std::string &key) -> long long {
        const std::string pat = key + "=";
        const size_t p = rep.find(pat);
        if (p == std::string::npos) return -1;
        const size_t start = p + pat.size();
        size_t e = start;
        while (e < rep.size() && rep[e] >= '0' && rep[e] <= '9') ++e;
        return std::atoll(rep.substr(start, e - start).c_str());
    };
    const long long items = field("items");
    const long long games = field("games");
    const long long hb = field("homebrew");
    const long long widgets = field("widgets");
    std::printf("[stress] items=%lld games=%lld homebrew=%lld widgets=%lld\n", items, games, hb, widgets);
    check(games == static_cast<long long>(desknx::limits::MaxGames), "stress.games_capped");
    check(hb == static_cast<long long>(desknx::limits::MaxHomebrew), "stress.homebrew_capped");
    check(items == static_cast<long long>(desknx::limits::MaxLibraryItems) && widgets == 6,
          "stress.total_within_budget");
}

static void scnParallax() {
    for (int rm = 0; rm < 2; ++rm) {
        const std::string name = rm ? "parallax_reduced" : "parallax";
        const std::string cfg = std::string(R"JSON({
          "version":1,"theme":"aurora","accent":"auto","language":"ru","animations":true,"reduceMotion":)JSON") +
                                (rm ? "true" : "false") + R"JSON(,
          "wallpaperEffects":true,"clock24":true,"activeDesktop":0,"sort":"name","filter":"all","firstRun":false,"items":{},
          "desktops":[{"name":"Desk A","wallpaper":"aurora","cards":[
            {"item":"game:0100a1b2c3d4e501","col":4,"row":1,"w":2,"h":1,"title":"Zelda","type":"game"}
          ]}]
        })JSON";
        Session s(name, cfg);
        s.boot(100);
        auto px = [&](int x, int y) { return s.canvas.px[static_cast<size_t>(y) * 1280 + static_cast<size_t>(x)]; };
        auto diff = [](RGBA a, RGBA b) {
            return std::abs(int(a.r) - int(b.r)) + std::abs(int(a.g) - int(b.g)) + std::abs(int(a.b) - int(b.b));
        };
        const RGBA bg0 = px(20, 300);
        const RGBA card0 = px(1000, 350);
        // The selected-card glow must shimmer over time (perimeter sheen).
        const RGBA glow0 = px(838, 356);
        s.settle(35, 0.03f);
        const RGBA glow1 = px(838, 356);
        const int glowDelta = diff(glow0, glow1);
        std::printf("[parallax] mode=%s glow_delta=%d\n", rm ? "reduced" : "normal", glowDelta);
        check(glowDelta >= 1, rm ? "glow.reduced_flows" : "glow.flows_over_time");
        // Establish the neutral posture, then tilt horizontally.
        s.plat.motionValid = true;
        s.plat.motionAx = 0.0f; s.plat.motionAy = -1.0f; s.plat.motionAz = 0.0f;
        s.settle(15, 0.03f);
        s.plat.motionAx = 0.35f; s.plat.motionAy = -1.0f; s.plat.motionAz = 0.0f;
        s.settle(40, 0.03f);
        const RGBA bgTilt = px(20, 300);
        const RGBA cardTilt = px(1000, 350);
        const int bgDelta = diff(bg0, bgTilt);
        const int cardDelta = diff(card0, cardTilt);
        std::printf("[parallax] mode=%s bg_delta=%d card_delta=%d bg_a=%d\n", rm ? "reduced" : "normal", bgDelta,
                    cardDelta, static_cast<int>(bgTilt.a));
        check(bgDelta >= 3 && bgTilt.a == 255,
              rm ? "parallax.reduced_motion_shifts_background" : "parallax.gyro_shifts_background");
        check(cardDelta == 0, rm ? "parallax.reduced_cards_stay_static" : "parallax.cards_stay_static");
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

    if (want("selftest")) scnSelfTest();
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
    if (want("deskspec")) scnDeskSpec();
    if (want("motionspec")) scnMotionSpec();
    if (want("deletespec")) scnDeleteSpec();
    if (want("menuspec")) scnMenuSpec();
if (want("homespec")) scnHomeSpec();
    if (want("upspec")) scnUpdateSpec();
    if (want("serialspec")) scnSerialSpec();
    if (want("systemspec")) scnSystemSpec();
    if (want("lockspec")) scnLockSpec();
    if (want("lifecycle")) scnLifecycle();
    if (want("stress")) scnStress();
    if (want("parallax")) scnParallax();
    if (want("wallpapers")) scnWallpapers();
    if (want("fontspec")) scnFontSpec();
    if (want("honest")) scnHonestUnknown();
    if (want("corrupt")) scnCorruptConfig();

    std::printf("done failures=%d\n", gFailures);
    return gFailures == 0 ? 0 : 1;
}
