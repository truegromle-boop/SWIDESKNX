#include "host_platform.h"

#include "../source/gfx.h"
#include "../source/model.h"
#include "../source/album_util.h"
#include "../source/update_util.h"
#include "../source/version.h"
#include "../vendor/stb_image.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>

namespace {

bool readFile(const std::string &path, std::string &out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    out.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    return f.good() || f.eof();
}

bool writeFile(const std::string &path, const std::string &data) {
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f.write(data.data(), static_cast<std::streamsize>(data.size()));
    f.flush();
    return static_cast<bool>(f);
}

uint32_t hashText(const std::string &s) {
    uint32_t h = 2166136261u;
    for (unsigned char c : s) {
        h ^= c;
        h *= 16777619u;
    }
    return h;
}

Image toImage(const Canvas &c) {
    Image im;
    im.reset(c.w, c.h);
    im.px = c.px;
    return im;
}

} // namespace

HostPlatform::HostPlatform(std::string resourceDir, std::string cfgDir)
    : resourceDir_(std::move(resourceDir)), cfgDir_(std::move(cfgDir)) {
    fakeGames = {
        {"game:0100a1b2c3d4e501", "Zelda: Echoes of the Wild", "Nintendo", "1.2.0", 9019431322ULL, true},
        {"game:0100a1b2c3d4e502", "Mario Kart 10", "Nintendo", "3.0.1", 6657199309ULL, true},
        {"game:0100a1b2c3d4e503", "Hollow Knight: Silksong", "Team Cherry", "1.0.5", 2254857830ULL, true},
        {"game:0100a1b2c3d4e504", "Celeste 64", "Maddy Makes Games", "1.0.0", 1503238554ULL, true},
        {"game:0100a1b2c3d4e505", "Hades II", "Supergiant Games", "1.0.2", 5046586573ULL, true},
        {"game:0100a1b2c3d4e506", "Stardew Valley", "ConcernedApe", "1.6.15", 536870912ULL, true},
        {"game:0100a1b2c3d4e507", "A Short Hike", "adamgryu", "1.1", 0, false},
    };
    fakeHb = {
        {"sdmc:/switch/daybreak.nro", "Daybreak", "Atmosphere-NX", "1.6.2", 1258291ULL, true, true},
        {"sdmc:/switch/goldleaf.nro", "Goldleaf", "XorTroll", "0.10.0", 5033165ULL, true, true},
        {"sdmc:/switch/hb-appstore.nro", "Homebrew App Store", "fortheusers", "2.4", 3250586ULL, true, true},
        {"sdmc:/switch/awoo-installer.nro", "Awoo Installer", "Hookehh", "1.3.4", 1677722ULL, true, false},
        {"sdmc:/switch/nekofetch.nro", "nekofetch", "v1nc", "0.3.0", 0, false, true},
    };
}

bool HostPlatform::init() {
    std::error_code ec;
    std::filesystem::create_directories(cfgDir_, ec);
    return true;
}

bool HostPlatform::loadResource(const std::string &path, std::vector<uint8_t> &out) {
    std::ifstream f(resourceDir_ + "/" + path, std::ios::binary);
    if (!f) return false;
    out.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    return !out.empty();
}

bool HostPlatform::getDateTime(DateTime &out) {
    out.year = 2026;
    out.month = 12;
    out.day = 16;
    out.hour = 18;
    out.minute = 42;
    out.second = 7;
    out.wday = 3; // Wednesday
    out.valid = true;
    return true;
}

SystemInfo HostPlatform::querySystemInfo(bool full) {
    (void)full;
    ++systemInfoCalls;
    SystemInfo si;
    si.fullApplication = true;
    si.atmosphere = true;
    if (unknownInfo_) {
        // Every optional sensor is unknown on purpose to verify honest UI states.
        return si;
    }
    si.batteryKnown = true;
    si.batteryPercent = 78;
    si.charging = false;

    si.netKnown = true;
    si.netConnected = true;
    si.wirelessEnabled = true;
    si.wifiStrength = 3;
    si.netType = 1;
    si.ip = "192.168.1.42";
    if (dnsKnown) {
        si.dns.known = true;
        si.dns.automatic = dnsAutomatic;
        si.dns.profileName = dnsProfileName;
        si.dns.primary = dnsPrimary;
        si.dns.secondary = dnsSecondary;
    }

    si.memoryKnown = true;
    si.memUsed = 134217728ULL;
    si.memTotal = 415236096ULL;

    si.storageKnown = true;
    si.sdTotal = 128026296320ULL;
    si.sdFree = 30500000000ULL;

    si.controllersKnown = true;
    si.controllerCount = 2;
    si.controllerNames = "Joy-Con (L) + Joy-Con (R)";
    si.joyconLeft = JoyConPower{true, 3, false};
    si.joyconRight = JoyConPower{true, 4, true};
    si.controllerPower = {{"Joy-Con (L)", 3, false}, {"Joy-Con (R)", 4, true}};
    si.btKnown = true;
    si.btEnabled = true;
    si.btControllersKnown = true;
    si.btControllerCount = 1; // e.g. paired Bluetooth controller / detached Joy-Con

    si.firmwareKnown = true;
    si.firmware = "1.8.0";
    si.nicknameKnown = true;
    si.nickname = "Switch";
    const desknx::serial::Result serialInfo = desknx::serial::classify(fakeSerial);
    si.serialStatus = serialInfo.status;
    si.serialDisplay = serialInfo.display;
    return si;
}

std::string HostPlatform::cfgPath(const char *file) const { return cfgDir_ + "/" + file; }

bool HostPlatform::loadConfigFile(std::string &out, bool backup) {
    return readFile(cfgPath(backup ? "config.json.bak" : "config.json"), out);
}

bool HostPlatform::saveConfigFile(const std::string &data, bool rotateBackup) {
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::create_directories(cfgDir_, ec);
    const std::string mainPath = cfgPath("config.json");
    const std::string tmpPath = cfgPath("config.json.tmp");
    const std::string bakPath = cfgPath("config.json.bak");
    const std::string bakTmp = cfgPath("config.json.bak.tmp");
    if (!writeFile(tmpPath, data)) return false;
    if (rotateBackup && fs::exists(mainPath, ec)) {
        fs::copy_file(mainPath, bakTmp, fs::copy_options::overwrite_existing, ec);
        if (!ec) fs::rename(bakTmp, bakPath, ec);
    }
    fs::rename(tmpPath, mainPath, ec);
    if (ec) {
        fs::remove(tmpPath, ec);
        return false;
    }
    return true;
}

void HostPlatform::quarantineCorruptConfig() {
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::rename(cfgPath("config.json"), cfgPath("config.json.corrupt"), ec);
}

void HostPlatform::quarantineConfigAsCrash() {
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::remove(cfgPath("config.json.crash"), ec);
    fs::rename(cfgPath("config.json"), cfgPath("config.json.crash"), ec);
}

int HostPlatform::loadBootAttempt() {
    std::string text;
    if (!readFile(cfgPath("boot.state"), text)) return 0;
    int v = 0;
    if (!parseIntStrict(trimCopy(text), v)) return 0;
    return std::clamp(v, 0, 99);
}

void HostPlatform::saveBootAttempt(int attempts) {
    std::error_code ec;
    std::filesystem::create_directories(cfgDir_, ec);
    (void)writeFile(cfgPath("boot.state"), std::to_string(std::clamp(attempts, 0, 99)));
}

void HostPlatform::markBootHealthy() {
    std::error_code ec;
    std::filesystem::remove(cfgPath("boot.state"), ec);
}

bool HostPlatform::saveDiagnosticsReport(const std::string &text) {
    std::error_code ec;
    std::filesystem::create_directories(cfgDir_, ec);
    return writeFile(cfgPath("diagnostics.txt"), text);
}

std::vector<CacheCategory> HostPlatform::queryCacheStats() {
    namespace fs = std::filesystem;
    std::vector<CacheCategory> out;
    auto dirStats = [](const std::string &dir, const std::string &prefix, const std::string &suffix, bool coverOnly) {
        CacheCategory cat;
        std::error_code ec;
        if (!fs::is_directory(dir, ec)) return cat;
        for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
            std::error_code fec;
            if (!it->is_regular_file(fec)) continue;
            const std::string name = it->path().filename().string();
            if (name.size() > 4 && name.compare(name.size() - 4, 4, ".tmp") == 0) continue;
            if (coverOnly) {
                if (name.rfind("_preview_", 0) == 0) continue;
                if (name.size() < 5 || name.compare(name.size() - 4, 4, ".img") != 0) continue;
            } else {
                if (!prefix.empty() && name.rfind(prefix, 0) != 0) continue;
                if (!suffix.empty() && (name.size() < suffix.size() ||
                                        name.compare(name.size() - suffix.size(), suffix.size(), suffix) != 0))
                    continue;
            }
            cat.bytes += it->file_size(fec);
            ++cat.files;
        }
        return cat;
    };
    auto add = [&](const char *id, const std::string &dir, const char *prefix, const char *suffix, bool coverOnly) {
        CacheCategory c = dirStats(dir, prefix ? prefix : "", suffix ? suffix : "", coverOnly);
        c.id = id;
        out.push_back(std::move(c));
    };
    add("icons", cfgDir_ + "/cache/icons", nullptr, nullptr, false);
    add("thumbs", cfgDir_ + "/cache/wallpapers", nullptr, nullptr, false);
    add("previews", cfgDir_ + "/covers", "_preview_", nullptr, false);
    add("covers", cfgDir_ + "/covers", nullptr, nullptr, true);
    CacheCategory meta;
    meta.id = "metadata";
    std::error_code ec;
    if (fs::is_directory(cfgDir_ + "/cache", ec)) {
        for (fs::directory_iterator it(cfgDir_ + "/cache", ec), end; !ec && it != end; it.increment(ec)) {
            std::error_code fec;
            if (!it->is_regular_file(fec)) continue;
            const std::string name = it->path().filename().string();
            if (name.size() >= 4 && name.compare(name.size() - 4, 4, ".tsv") == 0) {
                meta.bytes += it->file_size(fec);
                ++meta.files;
            }
        }
    }
    out.push_back(std::move(meta));
    return out;
}

bool HostPlatform::clearCache(const std::string &category) {
    namespace fs = std::filesystem;
    const std::string cat = category.empty() ? "all" : category;
    std::error_code ec;
    auto clearDir = [](const std::string &dir, bool previewsOnly) {
        std::error_code ec2;
        if (!fs::is_directory(dir, ec2)) return;
        std::vector<fs::path> victims;
        for (fs::directory_iterator it(dir, ec2), end; !ec2 && it != end; it.increment(ec2)) {
            std::error_code fec;
            if (!it->is_regular_file(fec)) continue;
            const std::string name = it->path().filename().string();
            if (previewsOnly && name.rfind("_preview_", 0) != 0) continue;
            victims.push_back(it->path());
        }
        for (const auto &p : victims) fs::remove(p, ec2);
    };
    if (cat == "all" || cat == "icons") clearDir(cfgDir_ + "/cache/icons", false);
    if (cat == "all" || cat == "thumbs") clearDir(cfgDir_ + "/cache/wallpapers", false);
    if (cat == "all" || cat == "previews") clearDir(cfgDir_ + "/covers", true);
    if (cat == "all" || cat == "metadata") {
        if (fs::is_directory(cfgDir_ + "/cache", ec)) {
            for (fs::directory_iterator it(cfgDir_ + "/cache", ec), end; !ec && it != end; it.increment(ec)) {
                std::error_code fec;
                if (!it->is_regular_file(fec)) continue;
                const std::string name = it->path().filename().string();
                if (name.size() >= 4 && name.compare(name.size() - 4, 4, ".tsv") == 0) fs::remove(it->path(), fec);
            }
        }
    }
    return true;
}

bool HostPlatform::scanGamesBegin(bool forceRefresh, std::string &error) {
    (void)forceRefresh;
    error.clear();
    scanGameQueue_.clear();
    scanGameError_.clear();
    scanGameErrorState_ = false;
    if (!scanGamesOk) {
        scanGameErrorState_ = true;
        error = "Сервис приложений недоступен (симуляция)";
        return false;
    }
    for (const auto &g : fakeGames) scanGameQueue_.push_back(g);
    return true;
}

ScanStepStatus HostPlatform::scanGamesNext(DiscoveredGame &out, std::string &error) {
    (void)error;
    if (scanGameErrorState_) return ScanStepStatus::Error;
    if (scanGameQueue_.empty()) return ScanStepStatus::Done;
    out = scanGameQueue_.front();
    scanGameQueue_.pop_front();
    return ScanStepStatus::Item;
}

bool HostPlatform::scanHomebrewBegin(bool forceRefresh, std::string &error) {
    (void)forceRefresh;
    error.clear();
    scanHbQueue_.clear();
    scanHbError_.clear();
    scanHbErrorState_ = false;
    if (!scanHomebrewOk) {
        scanHbErrorState_ = true;
        error = "SD-карта недоступна (симуляция)";
        return false;
    }
    for (const auto &h : fakeHb) scanHbQueue_.push_back(h);
    return true;
}

ScanStepStatus HostPlatform::scanHomebrewNext(DiscoveredHomebrew &out, std::string &error) {
    (void)error;
    if (scanHbErrorState_) return ScanStepStatus::Error;
    if (scanHbQueue_.empty()) return ScanStepStatus::Done;
    out = scanHbQueue_.front();
    scanHbQueue_.pop_front();
    return ScanStepStatus::Item;
}

bool HostPlatform::makeCover(Image &out, const std::string &seed, bool homebrew) const {
    const uint32_t h = hashText(seed);
    struct Pair {
        RGBA a, b;
    };
    static const Pair pal[] = {
        {rgb(79, 70, 229), rgb(147, 51, 234)},  {rgb(249, 115, 22), rgb(219, 39, 119)},
        {rgb(13, 148, 136), rgb(2, 132, 199)},  {rgb(56, 189, 248), rgb(99, 102, 241)},
        {rgb(225, 29, 72), rgb(126, 34, 206)},  {rgb(22, 163, 74), rgb(13, 148, 136)},
        {rgb(14, 165, 233), rgb(30, 41, 59)},   {rgb(139, 92, 246), rgb(236, 72, 153)},
        {rgb(245, 158, 11), rgb(190, 24, 93)},  {rgb(16, 185, 129), rgb(30, 64, 175)},
    };
    const Pair &p = pal[(h + (homebrew ? 6u : 0u)) % (sizeof(pal) / sizeof(pal[0]))];
    const int W = 480, H = 270;
    Canvas c(W, H);
    c.fillRoundRectGradV(0, 0, static_cast<float>(W), static_cast<float>(H), 0.0f, p.a, p.b);

    // Soft diagonal light band (kept non-circular so host fixtures read as
    // abstract square cover art rather than round bubbles).
    const float x1 = static_cast<float>(W) * (0.20f + 0.45f * static_cast<float>((h >> 8) & 0xFF) / 255.0f);
    c.line(x1 - 120.0f, -10.0f, x1 + 90.0f, H + 10.0f, 96.0f, rgba255(255, 255, 255, 22));
    c.fillVGradient(0.0f, H * 0.55f, static_cast<float>(W), H * 0.45f, rgba255(0, 0, 0, 0), rgba255(0, 0, 0, 44));

    // Pattern geometry: abstract square/rectangular cover blocks.
    const int variant = static_cast<int>((h >> 4) % 3u);
    if (variant == 0) {
        const float bx = W * 0.56f, by = H * 0.12f;
        for (int i = 0; i < 3; ++i) {
            const float d = 38.0f + static_cast<float>(i) * 30.0f;
            c.strokeRoundRect(bx + 62.0f - d, by + 62.0f - d, d * 2.0f, d * 2.0f, 18.0f + static_cast<float>(i) * 6.0f,
                              8.0f - static_cast<float>(i) * 1.5f, rgba255(255, 255, 255, 56 - i * 12));
        }
        c.fillRoundRect(bx + 36.0f, by + 36.0f, 52.0f, 52.0f, 14.0f, rgba255(255, 255, 255, 220));
    } else if (variant == 1) {
        for (int i = 0; i < 5; ++i) {
            float x = -60.0f + static_cast<float>(i) * 112.0f;
            c.line(x, H + 10.0f, x + 210.0f, -10.0f, 24.0f, rgba255(255, 255, 255, 28 + i * 4));
        }
        for (int i = 0; i < 4; ++i) {
            const float bh = 34.0f + static_cast<float>((i * 7 + static_cast<int>(h)) % 4) * 24.0f;
            c.fillRoundRect(W * 0.52f + static_cast<float>(i) * 34.0f, H * 0.62f - bh, 20.0f, bh, 8.0f,
                            rgba255(255, 255, 255, 190));
        }
    } else {
        for (int gy = 0; gy < 4; ++gy) {
            for (int gx = 0; gx < 6; ++gx) {
                const float sz = 10.0f + static_cast<float>((gx + gy * 2 + static_cast<int>(h % 5)) % 3) * 8.0f;
                c.fillRoundRect(70.0f + static_cast<float>(gx) * 68.0f - sz * 0.5f,
                                48.0f + static_cast<float>(gy) * 56.0f - sz * 0.5f, sz, sz, 4.0f,
                                rgba255(255, 255, 255, 46));
            }
        }
        c.strokeRoundRect(W * 0.50f - 86.0f, H * 0.50f - 76.0f, 172.0f, 152.0f, 24.0f, 10.0f, rgba255(255, 255, 255, 200));
    }

    if (homebrew) {
        // Small NRO badge mark in the top-left: rounded outline with a square dot.
        c.fillRoundRect(22.0f, 22.0f, 96.0f, 40.0f, 14.0f, rgba255(8, 11, 24, 148));
        c.strokeRoundRect(22.5f, 22.5f, 95.0f, 39.0f, 13.5f, 2.0f, rgba255(255, 255, 255, 160));
        c.fillRoundRect(36.0f, 34.0f, 16.0f, 16.0f, 4.0f, rgb(255, 255, 255));
        c.fillRoundRect(60.0f, 36.0f, 40.0f, 12.0f, 6.0f, rgba255(255, 255, 255, 190));
    }
    // Vignette strips top/bottom for a polished cover look.
    c.fillVGradient(0, 0, static_cast<float>(W), 46.0f, rgba255(255, 255, 255, 22), rgba255(255, 255, 255, 0));
    c.fillVGradient(0, H - 80.0f, static_cast<float>(W), 80.0f, rgba255(0, 0, 0, 0), rgba255(0, 0, 0, 86));
    out = toImage(c);
    return out.valid();
}

bool HostPlatform::loadGameIcon(const std::string &gameId, Image &out) {
    if (gameId == "game:0100a1b2c3d4e507") return false; // A Short Hike: no icon on purpose
    for (const auto &g : fakeGames) {
        if (g.id == gameId) return makeCover(out, gameId, false);
    }
    return false;
}

bool HostPlatform::loadHomebrewIcon(const std::string &path, Image &out) {
    if (path.find("awoo") != std::string::npos) return false; // broken icon on purpose
    for (const auto &h : fakeHb) {
        if (h.path == path) return h.hasIcon ? makeCover(out, path, true) : false;
    }
    return false;
}

std::string HostPlatform::openKeyboard(const std::string &title, const std::string &initial, int maxLen,
                                       bool &canceled) {
    (void)title;
    if (kbQueue_.empty()) {
        canceled = true;
        return initial;
    }
    canceled = false;
    std::string s = kbQueue_.front();
    kbQueue_.pop_front();
    if (maxLen > 0 && s.size() > static_cast<size_t>(maxLen)) s.resize(static_cast<size_t>(maxLen));
    return s;
}

LaunchOutcome HostPlatform::launchGame(const std::string &gameId) {
    launchLog.push_back("launchGame " + gameId);
    LaunchOutcome o;
    o.ok = true;
    return o;
}

bool HostPlatform::deleteInstalledApplication(const std::string &gameId, std::string &error) {
    error.clear();
    for (auto it = fakeGames.begin(); it != fakeGames.end(); ++it) {
        if (it->id == gameId) {
            fakeGames.erase(it);
            return true;
        }
    }
    error = "Game not found";
    return false;
}

bool HostPlatform::deleteHomebrewFile(const std::string &path, std::string &error) {
    error.clear();
    if (!isValidHomebrewPath(path)) {
        error = "Invalid homebrew path";
        return false;
    }
    for (auto it = fakeHb.begin(); it != fakeHb.end(); ++it) {
        if (it->path == path) {
            fakeHb.erase(it);
            return true;
        }
    }
    error = "Homebrew file not found";
    return false;
}

HomebrewMenuState HostPlatform::queryHomebrewMenuState() {
    HomebrewMenuState st;
    st.supported = true;
    st.targetPresent = hbmenuTargetPresent;
    st.sourceAvailable = hbmenuSourceAvailable;
    st.sourcePath = hbmenuSourceAvailable ? "sdmc:/switch/de/desknx.nro" : std::string();
    st.installed = hbmenuInstalled;
    st.upToDate = hbmenuInstalled && hbmenuUpToDate;
    st.backupAvailable = hbmenuBackupAvailable;
    return st;
}

bool HostPlatform::installHomebrewMenu(std::string &error) {
    ++hbmenuInstallCalls;
    error.clear();
    if (hbmenuInstallFails) {
        error = "Не удалось записать sdmc:/hbmenu.nro.";
        return false;
    }
    if (!hbmenuSourceAvailable) {
        error = "Не найден desknx.nro в sdmc:/switch/de/ для установки.";
        return false;
    }
    if (hbmenuTargetPresent && !hbmenuInstalled && !hbmenuBackupAvailable) hbmenuBackupAvailable = true;
    hbmenuTargetPresent = true;
    hbmenuInstalled = true;
    hbmenuUpToDate = true;
    menuLog.push_back("installHomebrewMenu");
    return true;
}

bool HostPlatform::restoreHomebrewMenu(std::string &error) {
    ++hbmenuRestoreCalls;
    error.clear();
    if (!hbmenuBackupAvailable) {
        error = "Резервная копия hbmenu.nro.bak не найдена.";
        return false;
    }
    hbmenuInstalled = false;
    hbmenuUpToDate = false;
    menuLog.push_back("restoreHomebrewMenu");
    return true;
}

HomeMenuState HostPlatform::queryHomeMenuState() {
    HomeMenuState st;
    st.supported = homeMenuSupported;
    st.targetPresent = homeMenuTargetPresent;
    st.sourceAvailable = homeMenuSourceAvailable;
    st.sourcePath = homeMenuSourceAvailable ? "sdmc:/switch/de/desknx_qlaunch.nsp" : std::string();
    st.installed = homeMenuInstalled;
    st.upToDate = homeMenuInstalled && homeMenuUpToDate;
    st.hblReady = homeMenuHblReady;
    return st;
}

bool HostPlatform::installHomeMenu(std::string &error) {
    ++homeMenuInstallCalls;
    error.clear();
    if (homeMenuInstallFails) {
        error = "Не удалось записать exefs.nsp HOME-меню на SD-карту.";
        return false;
    }
    if (!homeMenuSupported) {
        error = "Замена HOME-меню недоступна на этой платформе.";
        return false;
    }
    if (!homeMenuSourceAvailable) {
        error = "Не найден desknx_qlaunch.nsp в sdmc:/switch/de/.";
        return false;
    }
    homeMenuTargetPresent = true;
    homeMenuInstalled = true;
    homeMenuUpToDate = true;
    homeMenuHblReady = true;
    menuLog.push_back("installHomeMenu");
    return true;
}

bool HostPlatform::restoreHomeMenu(std::string &error) {
    ++homeMenuRestoreCalls;
    error.clear();
    if (homeMenuRestoreFails) {
        error = "Не удалось удалить exefs.nsp HOME-меню.";
        return false;
    }
    if (!homeMenuInstalled) {
        error = "DeskNX не установлен как HOME-меню.";
        return false;
    }
    homeMenuInstalled = false;
    homeMenuUpToDate = false;
    menuLog.push_back("restoreHomeMenu");
    return true;
}

std::vector<ConsoleProfile> HostPlatform::listProfiles() {
    ConsoleProfile a;
    a.uid = "00000000000000010000000000000001";
    a.nickname = "Alex";
    ConsoleProfile b;
    b.uid = "00000000000000020000000000000002";
    b.nickname = "Guest";
    return {a, b};
}

std::string HostPlatform::defaultProfileUid() { return "00000000000000010000000000000001"; }

LaunchOutcome HostPlatform::launchGameAs(const std::string &gameId, const std::string &profileUid) {
    launchLog.push_back("launchGameAs " + gameId + " as " + (profileUid.empty() ? std::string("default") : profileUid));
    LaunchOutcome o;
    o.ok = true;
    return o;
}

bool HostPlatform::closeSuspendedHomeApp(const std::string &expectedId, std::string &error) {
    ++closeSuspendedCalls;
    launchLog.push_back("closeSuspendedHomeApp " + expectedId);
    error.clear();
    if (closeSuspendedFails) {
        error = "Simulated close failure";
        return false;
    }
    if (suspendedHomeApp.empty() || (!expectedId.empty() && suspendedHomeApp != expectedId)) {
        error = "No matching suspended application";
        return false;
    }
    suspendedHomeApp.clear();
    return true;
}

bool HostPlatform::openGallery() {
    launchLog.push_back("openGallery");
    return true;
}

bool HostPlatform::openControllersMenu() {
    launchLog.push_back("openControllersMenu");
    return true;
}

StockAppletResult HostPlatform::openSystemSettings() {
    ++openSystemSettingsCalls;
    launchLog.push_back("openSystemSettings");
    return stockSettingsResult;
}

StockAppletResult HostPlatform::openSystemUpdate() {
    ++openSystemUpdateCalls;
    launchLog.push_back("openSystemUpdate");
    return stockUpdateResult;
}

StockAppletResult HostPlatform::openStockHomeMenu() {
    ++openStockHomeMenuCalls;
    launchLog.push_back("openStockHomeMenu");
    return stockHomeMenuResult;
}

bool HostPlatform::openMiiEditor() {
    ++openMiiCalls;
    launchLog.push_back("openMiiEditor");
    return true;
}

bool HostPlatform::openUserProfile(const std::string &profileUid) {
    ++openUserProfileCalls;
    lastUserProfileUid = profileUid;
    launchLog.push_back("openUserProfile " + profileUid);
    return true;
}

bool HostPlatform::requestReboot() {
    launchLog.push_back("requestReboot");
    return true;
}

bool HostPlatform::requestShutdown() {
    launchLog.push_back("requestShutdown");
    return true;
}

bool HostPlatform::requestSleep() {
    ++sleepCalls;
    launchLog.push_back("requestSleep");
    return sleepSucceeds;
}

void HostPlatform::updateCheck() {
    ++updateCheckCalls;
    UpdateSnapshot s;
    s.currentVersion = DESKNX_VERSION;
    s.revision = ++updateRevision_;
    if (!updateAutoComplete) {
        s.phase = UpdatePhase::Checking;
        updateSnap_ = std::move(s);
        return;
    }
    if (updateCheckFails) {
        s.phase = UpdatePhase::Error;
        s.errorCode = "network";
        s.error = "Network unavailable";
        updateSnap_ = std::move(s);
        return;
    }
    s.latestVersion = updateLatestVersion;
    s.releaseUrl = "https://github.com/truegromle-boop/SWIDESKNX/releases/tag/v" + updateLatestVersion;
    s.hasNro = true;
    s.hasNsp = true;
    s.total = 4889269;
    s.updateAvailable = updateAvailable && desknx::update::isNewerVersion(updateLatestVersion, DESKNX_VERSION);
    s.phase = s.updateAvailable ? UpdatePhase::Available : UpdatePhase::UpToDate;
    updateSnap_ = std::move(s);
}

void HostPlatform::updateInstall() {
    ++updateInstallCalls;
    UpdateSnapshot s = updateSnap_;
    s.revision = ++updateRevision_;
    s.currentVersion = DESKNX_VERSION;
    s.error.clear();
    s.errorCode.clear();
    s.updatedNro = s.updatedNsp = s.updatedHbmenu = s.updatedQlaunch = false;
    if (updateInstallFails) {
        s.phase = UpdatePhase::Error;
        s.errorCode = "download_failed";
        s.error = "Simulated install failure";
        s.updateAvailable = true;
        updateSnap_ = std::move(s);
        return;
    }
    if (updateInstallSimulateDownloading) {
        s.phase = UpdatePhase::Downloading;
        s.downloaded = 1500000;
        s.total = 4889269;
        s.speedBps = 384 * 1024;
        updateSnap_ = std::move(s);
        return;
    }
    if (s.latestVersion.empty()) s.latestVersion = updateLatestVersion;
    s.phase = UpdatePhase::Done;
    s.updateAvailable = false;
    s.hasNro = true;
    s.hasNsp = true;
    s.updatedNro = true;
    s.updatedNsp = true;
    s.updatedHbmenu = true;
    s.updatedQlaunch = homeMenuHostMode;
    s.downloaded = s.total = 4889269;
    updateSnap_ = std::move(s);
}

void HostPlatform::updateCancel() {
    ++updateCancelCalls;
    if (updateSnap_.phase == UpdatePhase::Checking || updateSnap_.phase == UpdatePhase::Downloading ||
        updateSnap_.phase == UpdatePhase::Installing) {
        updateSnap_.phase = UpdatePhase::Error;
        updateSnap_.errorCode = "cancelled";
        updateSnap_.error = "Request cancelled";
        updateSnap_.revision = ++updateRevision_;
    }
}

UpdateSnapshot HostPlatform::updatePoll() { return updateSnap_; }

std::vector<AlbumScreenshot> HostPlatform::listAlbumScreenshots() {
    std::vector<AlbumScreenshot> out;
    const std::string roots[2] = {cfgDir_ + "/album", cfgDir_ + "/media"};
    for (int ri = 0; ri < 2; ++ri) {
        const std::string &root = roots[ri];
        std::error_code ec;
        if (!std::filesystem::is_directory(root, ec)) continue;
        for (std::filesystem::recursive_directory_iterator it(root, std::filesystem::directory_options::skip_permission_denied, ec), end;
             !ec && it != end; it.increment(ec)) {
            std::error_code fec;
            if (!it->is_regular_file(fec)) continue;
            const std::string name = it->path().filename().string();
            if (!hasImageExtNoCase(name)) continue;
            AlbumScreenshot shot;
            shot.path = it->path().generic_string();
            shot.name = baseNameNoExt(name);
            out.push_back(std::move(shot));
        }
    }
    std::sort(out.begin(), out.end(),
              [](const AlbumScreenshot &a, const AlbumScreenshot &b) { return a.path > b.path; });
    if (out.size() > 300) out.resize(300);
    return out;
}

bool HostPlatform::loadAlbumScreenshot(const std::string &path, int maxWidth, Image &out) {
    std::string bytes;
    if (!readFile(path, bytes) || bytes.empty() || bytes.size() > 16u * 1024u * 1024u) return false;
    int iw = 0, ih = 0, ic = 0;
    if (!stbi_info_from_memory(reinterpret_cast<const unsigned char *>(bytes.data()), static_cast<int>(bytes.size()),
                               &iw, &ih, &ic))
        return false;
    if (!desknx::img::dimensionsAllowed(iw, ih)) return false;
    int w = 0, h = 0, ch = 0;
    unsigned char *px = stbi_load_from_memory(reinterpret_cast<const unsigned char *>(bytes.data()),
                                             static_cast<int>(bytes.size()), &w, &h, &ch, 4);
    if (!px) return false;
    if (!desknx::img::dimensionsAllowed(w, h)) {
        stbi_image_free(px);
        return false;
    }
    const bool ok = resizeRgbaToWidth(px, w, h, maxWidth, out);
    stbi_image_free(px);
    return ok;
}

std::vector<CustomFont> HostPlatform::listCustomFonts() {
    std::vector<CustomFont> out;
    const std::string root = cfgDir_ + "/fonts";
    std::error_code ec;
    if (!std::filesystem::is_directory(root, ec)) return out;
    for (std::filesystem::directory_iterator it(root, std::filesystem::directory_options::skip_permission_denied, ec), end;
         !ec && it != end; it.increment(ec)) {
        std::error_code fec;
        if (!it->is_regular_file(fec)) continue;
        const std::string file = it->path().filename().string();
        const size_t dot = file.find_last_of('.');
        if (dot == std::string::npos) continue;
        std::string ext = file.substr(dot);
        for (char &ch : ext) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        if (ext != ".ttf") continue;
        CustomFont f;
        f.id = file;
        f.name = baseNameNoExt(file);
        f.path = it->path().generic_string();
        out.push_back(std::move(f));
    }
    std::sort(out.begin(), out.end(), [](const CustomFont &a, const CustomFont &b) { return a.id < b.id; });
    return out;
}

bool HostPlatform::loadFontFile(const std::string &path, std::vector<uint8_t> &out) {
    std::string bytes;
    if (!readFile(path, bytes) || bytes.empty()) return false;
    out.assign(bytes.begin(), bytes.end());
    return true;
}

LaunchOutcome HostPlatform::launchHomebrew(const std::string &path) {
    launchLog.push_back("launchHomebrew " + path);
    // Outside the HOME-menu host, envSetNextLoad() arms a chain-load and the
    // NRO exits. As qlaunch host DeskNX stays alive and waits in background.
    homebrewExitArmed = !homeMenuHostMode;
    LaunchOutcome o;
    o.ok = true;
    return o;
}

void HostPlatform::logLine(const std::string &line) { launchLog.push_back(line); }
