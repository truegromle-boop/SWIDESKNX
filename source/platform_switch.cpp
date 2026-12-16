// DeskNX platform backend for Nintendo Switch (devkitPro / libnx).
//
// Real services only: ns for installed applications, romfs for bundled fonts,
// hid/pad/touch for input, psm/nifm/setsys/time for system tiles, swkbd for
// text entry, envSetNextLoad for NRO chain-loading and applet/SAMS launch
// requests for installed titles. Every optional sensor fails into an honest
// "unknown" state instead of inventing values.

#include "platform.h"
#include "log.h"
#include "model.h"

#include "../vendor/stb_image.h"

#include <switch.h>

#include <algorithm>
#include <cerrno>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <memory>
#include <new>
#include <string>
#include <vector>

#include <dirent.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

namespace {

constexpr const char *kConfigDir = "sdmc:/switch/DeskNX";
constexpr const char *kMainConfig = "config.json";
constexpr const char *kBackupConfig = "config.json.bak";
constexpr const char *kCorruptConfig = "config.json.corrupt";
constexpr const char *kTmpConfig = "config.json.tmp";
constexpr const char *kTmpBackup = "config.json.bak.tmp";
constexpr const char *kHomebrewRoot = "sdmc:/switch/";
constexpr size_t kMaxNroEntries = 200;
constexpr size_t kMaxIconBytes = 0x40000;

std::string cfgPath(const char *file) { return std::string(kConfigDir) + "/" + file; }

bool pathIsDirectory(const std::string &path) {
    struct stat st {};
    return stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

bool pathIsFile(const std::string &path) {
    struct stat st {};
    return stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

bool ensureConfigDir() {
    if (pathIsDirectory(kConfigDir)) return true;
    if (!pathIsDirectory("sdmc:/switch")) mkdir("sdmc:/switch", 0777);
    if (mkdir(kConfigDir, 0777) == 0) return true;
    return errno == EEXIST && pathIsDirectory(kConfigDir);
}

bool readWholeFile(const std::string &path, std::string &out) {
    out.clear();
    FILE *f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    if (std::fseek(f, 0, SEEK_END) != 0) {
        std::fclose(f);
        return false;
    }
    long sz = std::ftell(f);
    if (sz < 0 || sz > 8 * 1024 * 1024) {
        std::fclose(f);
        return false;
    }
    std::fseek(f, 0, SEEK_SET);
    out.resize(static_cast<size_t>(sz));
    size_t got = sz > 0 ? std::fread(&out[0], 1, static_cast<size_t>(sz), f) : 0;
    std::fclose(f);
    if (got != static_cast<size_t>(sz)) {
        out.clear();
        return false;
    }
    return true;
}

bool writeFileSynced(const std::string &path, const std::string &data) {
    FILE *f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    bool ok = data.empty() || std::fwrite(data.data(), 1, data.size(), f) == data.size();
    if (ok) ok = std::fflush(f) == 0;
    if (ok) {
        int fd = fileno(f);
        if (fd >= 0) fsync(fd);
    }
    if (std::fclose(f) != 0) ok = false;
    return ok;
}

bool copyFileSynced(const std::string &from, const std::string &to) {
    std::string data;
    if (!readWholeFile(from, data)) return false;
    return writeFileSynced(to, data);
}

std::string boundedField(const char *s, size_t maxLen) {
    size_t n = 0;
    while (n < maxLen && s[n] != '\0') ++n;
    return std::string(s, n);
}

bool fieldEmpty(const char *s, size_t maxLen) { return boundedField(s, maxLen).empty(); }

std::string lowerCopy(const std::string &s) {
    std::string r = s;
    for (char &ch : r)
        if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
    return r;
}

bool endsWithNro(const std::string &name) {
    if (name.size() < 4) return false;
    std::string tail = lowerCopy(name.substr(name.size() - 4));
    return tail == ".nro";
}

std::string baseName(const std::string &path) {
    size_t slash = path.find_last_of('/');
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

std::string fileStem(const std::string &path) {
    std::string name = baseName(path);
    if (name.size() > 4 && endsWithNro(name)) name.resize(name.size() - 4);
    return name;
}

bool isOwnNroName(const std::string &name) { return lowerCopy(name) == "desknx.nro"; }

std::string hexTitleId(u64 id) {
    char buf[24];
    std::snprintf(buf, sizeof(buf), "%016llx", static_cast<unsigned long long>(id));
    return std::string(buf);
}

bool parseGameId(const std::string &id, u64 &out) {
    if (id.size() != 5 + 16 || id.compare(0, 5, "game:") != 0) return false;
    u64 v = 0;
    for (size_t i = 5; i < id.size(); ++i) {
        char c = id[i];
        int d;
        if (c >= '0' && c <= '9') d = c - '0';
        else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
        else return false;
        v = (v << 4) | static_cast<u64>(d);
    }
    out = v;
    return true;
}

// Language entry order follows the NACP language slots. Russian and English
// both fall back to the other language before giving up to any populated slot.
bool pickNacpText(const NacpStruct &nacp, const std::string &lang, std::string &title, std::string &author) {
    int order[3];
    if (lang == "ru") {
        order[0] = 10; // Russian
        order[1] = 1;  // American English
        order[2] = 12; // British English
    } else {
        order[0] = 1;
        order[1] = 12;
        order[2] = 10;
    }
    for (int i = 0; i < 3; ++i) {
        const NacpLanguageEntry &e = nacp.lang[order[i]];
        if (!fieldEmpty(e.name, sizeof(e.name))) {
            title = boundedField(e.name, sizeof(e.name));
            author = boundedField(e.author, sizeof(e.author));
            return true;
        }
    }
    for (const NacpLanguageEntry &e : nacp.lang) {
        if (!fieldEmpty(e.name, sizeof(e.name))) {
            title = boundedField(e.name, sizeof(e.name));
            author = boundedField(e.author, sizeof(e.author));
            return true;
        }
    }
    return false;
}

bool decodeJpegImage(const unsigned char *data, int len, Image &out) {
    if (!data || len <= 0) return false;
    int w = 0, h = 0, channels = 0;
    unsigned char *px = stbi_load_from_memory(data, len, &w, &h, &channels, 4);
    if (!px) return false;
    if (w <= 0 || h <= 0 || w > 2048 || h > 2048) {
        stbi_image_free(px);
        return false;
    }
    out.reset(w, h);
    std::memcpy(out.px.data(), px, static_cast<size_t>(w) * static_cast<size_t>(h) * 4u);
    stbi_image_free(px);
    return out.valid();
}

struct NroMeta {
    std::string title;
    std::string author;
    std::string version;
    bool hasIcon = false;
    u64 iconOffset = 0;
    u64 iconSize = 0;
};

// NRO layout (libnx nro.h): NroStart (0x10), NroHeader, code, then an
// NroAssetHeader at offset header.size whose section offsets are relative to
// that NroAssetHeader.
void readNroMeta(const std::string &path, u64 fileSize, const std::string &lang, NroMeta &out) {
    out = NroMeta{};
    FILE *f = std::fopen(path.c_str(), "rb");
    if (!f) return;
    NroStart start {};
    NroHeader header {};
    bool ok = std::fread(&start, sizeof(start), 1, f) == 1 && std::fread(&header, sizeof(header), 1, f) == 1 &&
              header.magic == NROHEADER_MAGIC && header.size >= sizeof(NroStart) + sizeof(NroHeader) &&
              static_cast<u64>(header.size) + sizeof(NroAssetHeader) <= fileSize;
    if (!ok) {
        std::fclose(f);
        return;
    }
    NroAssetHeader asset {};
    ok = std::fseek(f, static_cast<long>(header.size), SEEK_SET) == 0 && std::fread(&asset, sizeof(asset), 1, f) == 1 &&
         asset.magic == NROASSETHEADER_MAGIC;
    if (!ok) {
        std::fclose(f);
        return;
    }
    const u64 base = static_cast<u64>(header.size);
    auto sectionInBounds = [&](const NroAssetSection &sec, u64 limit) {
        return sec.size > 0 && sec.size <= limit && sec.offset <= fileSize - base && sec.size <= fileSize - base - sec.offset;
    };

    if (asset.nacp.size >= sizeof(NacpStruct) && sectionInBounds(asset.nacp, 0x10000)) {
        std::unique_ptr<NacpStruct> nacp(new (std::nothrow) NacpStruct());
        if (nacp) {
            std::memset(nacp.get(), 0, sizeof(NacpStruct));
            if (std::fseek(f, static_cast<long>(base + asset.nacp.offset), SEEK_SET) == 0 &&
                std::fread(nacp.get(), sizeof(NacpStruct), 1, f) == 1) {
                std::string title, author;
                if (pickNacpText(*nacp, lang, title, author)) {
                    out.title = title;
                    out.author = author;
                }
                out.version = boundedField(nacp->display_version, sizeof(nacp->display_version));
            }
        }
    }
    if (sectionInBounds(asset.icon, kMaxIconBytes)) {
        out.hasIcon = true;
        out.iconOffset = base + asset.icon.offset;
        out.iconSize = asset.icon.size;
    }
    std::fclose(f);
}

void scanNroDir(const std::string &dir, int depth, std::vector<std::string> &paths) {
    DIR *d = opendir(dir.c_str());
    if (!d) return;
    while (dirent *e = readdir(d)) {
        const char *name = e->d_name;
        if (!name || name[0] == '\0' || name[0] == '.') continue;
        std::string full = dir;
        if (!full.empty() && full.back() != '/') full += "/";
        full += name;
        struct stat st {};
        if (stat(full.c_str(), &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) {
            if (depth > 0 && paths.size() < kMaxNroEntries * 4) scanNroDir(full, depth - 1, paths);
        } else if (S_ISREG(st.st_mode) && endsWithNro(name) && !isOwnNroName(name)) {
            if (paths.size() < kMaxNroEntries * 2) paths.push_back(full);
        }
    }
    closedir(d);
}

// Smallest legal controller count is 0; each physical controller adds one.
class SwitchPlatform final : public Platform {
public:
    bool init() override {
        LOG_INFO("platform: init begin");
        LOG_INFO("platform: romfsInit");
        Result rc = romfsInit();
        romfsOk_ = R_SUCCEEDED(rc);
        logWriteResult(romfsOk_ ? LogLevel::Info : LogLevel::Warn, "platform: romfsInit", rc);
        if (!ensureConfigDir()) LOG_WARN("platform: config dir unavailable");

        LOG_INFO("platform: setsysInitialize");
        rc = setsysInitialize();
        setsysOk_ = R_SUCCEEDED(rc);
        logWriteResult(setsysOk_ ? LogLevel::Info : LogLevel::Warn, "platform: setsysInitialize", rc);
        if (setsysOk_) {
            SetSysFirmwareVersion fw {};
            if (R_SUCCEEDED(setsysGetFirmwareVersion(&fw))) {
                fw_.firmwareKnown = true;
                fw_.firmware = boundedField(fw.display_version, sizeof(fw.display_version));
                if (fw_.firmware.empty()) {
                    char buf[32];
                    std::snprintf(buf, sizeof(buf), "%u.%u.%u", static_cast<unsigned>(fw.major),
                                  static_cast<unsigned>(fw.minor), static_cast<unsigned>(fw.micro));
                    fw_.firmware = buf;
                }
                LOG_INFO("platform: firmware=%s", fw_.firmware.c_str());
            } else {
                LOG_WARN("platform: setsysGetFirmwareVersion failed");
            }
            SetSysDeviceNickName nn {};
            if (R_SUCCEEDED(setsysGetDeviceNickname(&nn))) {
                fw_.nicknameKnown = true;
                fw_.nickname = boundedField(nn.nickname, sizeof(nn.nickname));
                LOG_INFO("platform: nickname read (len=%zu)", fw_.nickname.size());
            } else {
                LOG_WARN("platform: setsysGetDeviceNickname failed");
            }
        }

        LOG_INFO("platform: setInitialize");
        rc = setInitialize();
        setOk_ = R_SUCCEEDED(rc);
        logWriteResult(setOk_ ? LogLevel::Info : LogLevel::Warn, "platform: setInitialize", rc);
        if (setOk_) {
            u64 code = 0;
            SetLanguage sl = SetLanguage_ENUS;
            if (R_SUCCEEDED(setGetSystemLanguage(&code)) && R_SUCCEEDED(setMakeLanguage(code, &sl))) {
                defaultLanguage_ = (sl == SetLanguage_RU) ? "ru" : "en";
            }
            setExit();
            setOk_ = false;
        }
        language_ = defaultLanguage_;
        LOG_INFO("platform: default language=%s", defaultLanguage_.c_str());

        LOG_INFO("platform: nsInitialize");
        rc = nsInitialize();
        nsOk_ = R_SUCCEEDED(rc);
        logWriteResult(nsOk_ ? LogLevel::Info : LogLevel::Warn, "platform: nsInitialize", rc);

        LOG_INFO("platform: psmInitialize");
        rc = psmInitialize();
        psmOk_ = R_SUCCEEDED(rc);
        logWriteResult(psmOk_ ? LogLevel::Info : LogLevel::Warn, "platform: psmInitialize", rc);

        LOG_INFO("platform: nifmInitialize");
        rc = nifmInitialize(NifmServiceType_User);
        nifmOk_ = R_SUCCEEDED(rc);
        logWriteResult(nifmOk_ ? LogLevel::Info : LogLevel::Warn, "platform: nifmInitialize", rc);

        LOG_INFO("platform: timeInitialize");
        rc = timeInitialize();
        timeOk_ = R_SUCCEEDED(rc);
        logWriteResult(timeOk_ ? LogLevel::Info : LogLevel::Warn, "platform: timeInitialize", rc);

        LOG_INFO("platform: accountInitialize");
        rc = accountInitialize(AccountServiceType_Application);
        accOk_ = R_SUCCEEDED(rc);
        logWriteResult(accOk_ ? LogLevel::Info : LogLevel::Warn, "platform: accountInitialize", rc);

        LOG_INFO("platform: pad/touch init");
        padConfigureInput(1, HidNpadStyleSet_NpadStandard);
        padInitializeDefault(&pad_);
        hidInitializeTouchScreen();
        touchActive_ = false;

        LOG_INFO("platform: appletGetAppletType");
        appletMode_ = appletGetAppletType();
        LOG_INFO("platform: services ns=%d psm=%d nifm=%d setsys=%d time=%d acc=%d appletMode=%d",
                 nsOk_ ? 1 : 0, psmOk_ ? 1 : 0, nifmOk_ ? 1 : 0, setsysOk_ ? 1 : 0, timeOk_ ? 1 : 0,
                 accOk_ ? 1 : 0, static_cast<int>(appletMode_));
        LOG_INFO("platform: init done");
        return true;
    }

    void shutdown() override {
        LOG_INFO("platform: shutdown begin");
        if (psmOk_) psmExit();
        if (nifmOk_) nifmExit();
        if (nsOk_) nsExit();
        if (accOk_) accountExit();
        if (timeOk_) timeExit();
        if (setOk_) setExit();
        if (setsysOk_) setsysExit();
        if (romfsOk_) romfsExit();
        LOG_INFO("platform: shutdown done");
    }

    bool loadResource(const std::string &path, std::vector<uint8_t> &out) override {
        std::string full = "romfs:/" + path;
        FILE *f = std::fopen(full.c_str(), "rb");
        if (!f) {
            LOG_WARN("platform: loadResource missing %s", full.c_str());
            return false;
        }
        if (std::fseek(f, 0, SEEK_END) != 0) {
            LOG_WARN("platform: loadResource seek failed %s", full.c_str());
            std::fclose(f);
            return false;
        }
        long sz = std::ftell(f);
        if (sz <= 0 || sz > 32 * 1024 * 1024) {
            LOG_WARN("platform: loadResource bad size %ld for %s", sz, full.c_str());
            std::fclose(f);
            return false;
        }
        std::fseek(f, 0, SEEK_SET);
        out.assign(static_cast<size_t>(sz), 0);
        size_t got = std::fread(out.data(), 1, out.size(), f);
        std::fclose(f);
        if (got != out.size()) {
            LOG_ERROR("platform: loadResource short read %s (%zu/%zu)", full.c_str(), got, out.size());
            return false;
        }
        LOG_DEBUG("platform: loadResource %s (%ld bytes)", full.c_str(), sz);
        return true;
    }

    std::string defaultLanguage() override { return defaultLanguage_; }

    bool getDateTime(DateTime &out) override {
        out = DateTime{};
        // time is initialized by the libnx runtime already; calling it again is refcounted.
        u64 ts = 0;
        if (R_FAILED(timeGetCurrentTime(TimeType_UserSystemClock, &ts))) return false;
        TimeCalendarTime cal {};
        TimeCalendarAdditionalInfo info {};
        if (R_FAILED(timeToCalendarTimeWithMyRule(ts, &cal, &info))) return false;
        out.year = static_cast<int>(cal.year);
        out.month = static_cast<int>(cal.month);
        out.day = static_cast<int>(cal.day);
        out.hour = static_cast<int>(cal.hour);
        out.minute = static_cast<int>(cal.minute);
        out.second = static_cast<int>(cal.second);
        out.wday = static_cast<int>(info.wday % 7u);
        out.valid = out.month >= 1 && out.month <= 12 && out.day >= 1 && out.day <= 31;
        return out.valid;
    }

    uint64_t unixTime() override {
        u64 ts = 0;
        if (R_SUCCEEDED(timeGetCurrentTime(TimeType_UserSystemClock, &ts))) return ts;
        return 0;
    }

    void setLanguage(const std::string &lang) override { language_ = (lang == "en") ? "en" : "ru"; }

    SystemInfo querySystemInfo(bool full) override {
        (void)full;
        SystemInfo si;
        const AppletType at = appletGetAppletType();
        si.fullApplication = (at == AppletType_Application || at == AppletType_SystemApplication);
        si.atmosphere = hosversionIsAtmosphere();

        // Battery.
        if (psmOk_) {
            u32 pct = 0;
            if (R_SUCCEEDED(psmGetBatteryChargePercentage(&pct))) {
                si.batteryKnown = true;
                si.batteryPercent = static_cast<int>(std::min<u32>(pct, 100u));
                PsmChargerType ct = PsmChargerType_Unconnected;
                if (R_SUCCEEDED(psmGetChargerType(&ct))) si.charging = (ct != PsmChargerType_Unconnected);
            }
        }

        // Network.
        if (nifmOk_) {
            bool any = false;
            bool wire = false;
            const bool wireOk = R_SUCCEEDED(nifmIsWirelessCommunicationEnabled(&wire));
            NifmInternetConnectionType type = NifmInternetConnectionType_WiFi;
            u32 strength = 0;
            NifmInternetConnectionStatus status = NifmInternetConnectionStatus_ConnectingUnknown1;
            if (R_SUCCEEDED(nifmGetInternetConnectionStatus(&type, &strength, &status))) {
                any = true;
                si.netConnected = (status == NifmInternetConnectionStatus_Connected);
                si.wifiStrength = si.netConnected ? static_cast<int>(std::min<u32>(strength, 3u)) : 0;
                if (si.netConnected) {
                    u32 ip = 0;
                    if (R_SUCCEEDED(nifmGetCurrentIpAddress(&ip)) && ip != 0) {
                        char buf[24];
                        std::snprintf(buf, sizeof(buf), "%u.%u.%u.%u", ip & 0xFFu, (ip >> 8) & 0xFFu, (ip >> 16) & 0xFFu,
                                      (ip >> 24) & 0xFFu);
                        si.ip = buf;
                    }
                }
            }
            if (any || wireOk) {
                si.netKnown = true;
                si.wirelessEnabled = wireOk ? wire : si.netConnected;
            }
        }

        // Process memory (honest: only if the kernel reports both values).
        {
            u64 total = 0, used = 0;
            if (R_SUCCEEDED(svcGetInfo(&total, InfoType_TotalMemorySize, CUR_PROCESS_HANDLE, 0)) &&
                R_SUCCEEDED(svcGetInfo(&used, InfoType_UsedMemorySize, CUR_PROCESS_HANDLE, 0)) && total > 0) {
                si.memoryKnown = true;
                si.memTotal = total;
                si.memUsed = std::min(used, total);
            }
        }

        // SD card space.
        if (nsOk_) {
            s64 total = 0, freeSp = 0;
            if (R_SUCCEEDED(nsGetTotalSpaceSize(NcmStorageId_SdCard, &total)) &&
                R_SUCCEEDED(nsGetFreeSpaceSize(NcmStorageId_SdCard, &freeSp)) && total > 0 && freeSp >= 0) {
                si.storageKnown = true;
                si.sdTotal = static_cast<u64>(total);
                si.sdFree = std::min<u64>(static_cast<u64>(freeSp), static_cast<u64>(total));
            }
        }

        // Controllers.
        {
            std::vector<std::string> names;
            int count = 0;
            bool handheldSeen = false;
            for (int id = static_cast<int>(HidNpadIdType_No1); id <= static_cast<int>(HidNpadIdType_No8); ++id) {
                const u32 styles = hidGetNpadStyleSet(static_cast<HidNpadIdType>(id));
                if (!styles) continue;
                if (styles & HidNpadStyleTag_NpadFullKey) {
                    names.push_back("Pro Controller");
                    count += 1;
                }
                if (styles & HidNpadStyleTag_NpadHandheld) {
                    handheldSeen = true;
                    names.push_back("Joy-Con (L) + Joy-Con (R)");
                    count += 2;
                }
                if (styles & HidNpadStyleTag_NpadJoyDual) {
                    names.push_back("Joy-Con (L) + Joy-Con (R)");
                    count += 2;
                }
                if (styles & HidNpadStyleTag_NpadJoyLeft) {
                    names.push_back("Joy-Con (L)");
                    count += 1;
                }
                if (styles & HidNpadStyleTag_NpadJoyRight) {
                    names.push_back("Joy-Con (R)");
                    count += 1;
                }
                if (styles & HidNpadStyleTag_NpadGc) {
                    names.push_back("GameCube Controller");
                    count += 1;
                }
            }
            const u32 hh = hidGetNpadStyleSet(HidNpadIdType_Handheld);
            if (!handheldSeen && (hh & HidNpadStyleTag_NpadHandheld)) {
                names.push_back("Joy-Con (L) + Joy-Con (R)");
                count += 2;
            }
            si.controllersKnown = true;
            si.controllerCount = count;
            for (size_t i = 0; i < names.size() && i < 4; ++i) {
                if (i) si.controllerNames += ", ";
                si.controllerNames += names[i];
            }
        }

        si.firmwareKnown = fw_.firmwareKnown;
        si.firmware = fw_.firmware;
        si.nicknameKnown = fw_.nicknameKnown;
        si.nickname = fw_.nickname;
        if (full) {
            LOG_INFO("platform: system info net=%d battery=%d mem=%d storage=%d controllers=%d firmware=%d nickname=%d",
                     si.netKnown ? 1 : 0, si.batteryKnown ? 1 : 0, si.memoryKnown ? 1 : 0, si.storageKnown ? 1 : 0,
                     si.controllersKnown ? 1 : 0, si.firmwareKnown ? 1 : 0, si.nicknameKnown ? 1 : 0);
        }
        return si;
    }

    RawInput pollInput() override {
        RawInput in;
        padUpdate(&pad_);
        const u64 b = padGetButtons(&pad_);
        uint32_t h = 0;
        if (b & HidNpadButton_A) h |= Btn::Confirm;
        if (b & HidNpadButton_B) h |= Btn::Back;
        if (b & HidNpadButton_X) h |= Btn::Context;
        if (b & HidNpadButton_Y) h |= Btn::Favorite;
        if (b & HidNpadButton_L) h |= Btn::Prev;
        if (b & HidNpadButton_R) h |= Btn::Next;
        if (b & HidNpadButton_ZL) h |= Btn::Edit;
        if (b & HidNpadButton_ZR) h |= Btn::Rescan;
        if (b & HidNpadButton_Plus) h |= Btn::Plus;
        if (b & HidNpadButton_Minus) h |= Btn::Minus;

        const bool stickUp = (b & HidNpadButton_StickLUp) || (b & HidNpadButton_StickRUp);
        const bool stickDown = (b & HidNpadButton_StickLDown) || (b & HidNpadButton_StickRDown);
        const bool stickLeft = (b & HidNpadButton_StickLLeft) || (b & HidNpadButton_StickRLeft);
        const bool stickRight = (b & HidNpadButton_StickLRight) || (b & HidNpadButton_StickRRight);
        if ((b & HidNpadButton_Up) || stickUp) h |= Btn::Up;
        if ((b & HidNpadButton_Down) || stickDown) h |= Btn::Down;
        if ((b & HidNpadButton_Left) || stickLeft) h |= Btn::Left;
        if ((b & HidNpadButton_Right) || stickRight) h |= Btn::Right;
        in.held = h;

        HidTouchScreenState ts {};
        size_t n = hidGetTouchScreenStates(&ts, 1);
        if (n > 0 && ts.count > 0) {
            const HidTouchState &t = ts.touches[0];
            if (!touchActive_ || t.finger_id != touchFinger_) {
                touchActive_ = true;
                touchFinger_ = t.finger_id;
                lastTouchX_ = static_cast<float>(t.x);
                lastTouchY_ = static_cast<float>(t.y);
                in.touchDown = true;
                in.touchX = lastTouchX_;
                in.touchY = lastTouchY_;
            }
        } else if (touchActive_) {
            touchActive_ = false;
            in.touchUp = true;
            in.touchX = lastTouchX_;
            in.touchY = lastTouchY_;
        }
        return in;
    }

    bool loadConfigFile(std::string &out, bool backup) override {
        return readWholeFile(cfgPath(backup ? kBackupConfig : kMainConfig), out);
    }

    bool saveConfigFile(const std::string &data, bool rotateBackup) override {
        if (data.empty()) return false;
        if (!ensureConfigDir()) {
            logLine("save: config dir unavailable");
            return false;
        }
        const std::string mainP = cfgPath(kMainConfig);
        const std::string tmpP = cfgPath(kTmpConfig);
        const std::string bakP = cfgPath(kBackupConfig);
        const std::string bakTmpP = cfgPath(kTmpBackup);

        if (!writeFileSynced(tmpP, data)) {
            logLine("save: tmp write failed");
            remove(tmpP.c_str());
            return false;
        }

        if (rotateBackup && pathIsFile(mainP)) {
            if (copyFileSynced(mainP, bakTmpP)) {
                remove(bakP.c_str());
                if (rename(bakTmpP.c_str(), bakP.c_str()) != 0) remove(bakTmpP.c_str());
            } else {
                remove(bakTmpP.c_str());
            }
        }

        // Atomic replace first; fall back to remove+rename if the FS refuses to overwrite.
        if (rename(tmpP.c_str(), mainP.c_str()) != 0) {
            remove(mainP.c_str());
            if (rename(tmpP.c_str(), mainP.c_str()) != 0) {
                remove(tmpP.c_str());
                logLine("save: rename failed");
                return false;
            }
        }
        return true;
    }

    void quarantineCorruptConfig() override {
        const std::string mainP = cfgPath(kMainConfig);
        const std::string corP = cfgPath(kCorruptConfig);
        remove(corP.c_str());
        if (rename(mainP.c_str(), corP.c_str()) != 0) {
            std::string data;
            if (readWholeFile(mainP, data) && writeFileSynced(corP, data)) remove(mainP.c_str());
        }
        logLine("corrupt config quarantined");
    }

    bool scanGames(std::vector<DiscoveredGame> &out, std::string &error) override {
        error.clear();
        out.clear();
        LOG_INFO("scanGames: begin");
        if (!nsOk_) {
            error = tr("Служба приложений недоступна", "Application service unavailable");
            LOG_WARN("scanGames: ns service unavailable");
            return false;
        }
        std::vector<u64> ids;
        NsApplicationRecord records[32] {};
        s32 offset = 0;
        for (int guard = 0; guard < 128; ++guard) {
            s32 got = 0;
            Result rc = nsListApplicationRecord(records, 32, offset, &got);
            if (R_FAILED(rc)) {
                if (offset == 0) {
                    char code[24];
                    std::snprintf(code, sizeof(code), "0x%X", rc);
                    error = (language_ == "ru" ? "Не удалось получить список игр (" : "Could not read the game list (") +
                            std::string(code) + ")";
                    logLine(std::string("scanGames list failed rc=") + code);
                    return false;
                }
                break;
            }
            if (got <= 0) break;
            for (s32 i = 0; i < got; ++i) {
                const u64 id = records[i].application_id;
                if (id == 0) continue;
                if (std::find(ids.begin(), ids.end(), id) == ids.end()) ids.push_back(id);
            }
            offset += got;
            if (got < 32) break;
        }

        std::unique_ptr<NsApplicationControlData> ctl(new (std::nothrow) NsApplicationControlData());
        if (!ctl) {
            error = tr("Недостаточно памяти для списка игр", "Not enough memory for the game list");
            LOG_ERROR("scanGames: out of memory for control data");
            return false;
        }
        LOG_INFO("scanGames: listed=%zu", ids.size());
        size_t ctlFailed = 0;
        for (u64 id : ids) {
            DiscoveredGame g;
            g.id = "game:" + hexTitleId(id);
            std::memset(ctl.get(), 0, sizeof(NsApplicationControlData));
            u64 actual = 0;
            Result rc = nsGetApplicationControlData(NsApplicationControlSource_Storage, id, ctl.get(),
                                                    sizeof(NsApplicationControlData), &actual);
            if (R_FAILED(rc) && ctlFailed < 3) {
                ++ctlFailed;
                logWriteResult(LogLevel::Warn, ("scanGames: control data " + hexTitleId(id)).c_str(), rc);
            }
            if (R_SUCCEEDED(rc)) {
                std::string title, author;
                if (pickNacpText(ctl->nacp, language_, title, author)) {
                    g.title = title;
                    g.author = author;
                }
                g.version = boundedField(ctl->nacp.display_version, sizeof(ctl->nacp.display_version));
                NsApplicationOccupiedSize occ {};
                if (R_SUCCEEDED(nsCalculateApplicationOccupiedSize(id, &occ))) {
                    u64 best = 0;
                    for (size_t off = 0; off + sizeof(u64) <= sizeof(occ.unk_x0); off += sizeof(u64)) {
                        u64 cand = 0;
                        std::memcpy(&cand, &occ.unk_x0[off], sizeof(cand));
                        if (cand > best && cand < (1ull << 40)) best = cand;
                    }
                    if (best > 0) {
                        g.size = best;
                        g.sizeKnown = true;
                    }
                }
            }
            out.push_back(std::move(g));
        }
        LOG_INFO("scanGames: done found=%zu", out.size());
        return true;
    }

    bool scanHomebrew(std::vector<DiscoveredHomebrew> &out, std::string &error) override {
        error.clear();
        out.clear();
        LOG_INFO("scanHomebrew: begin");
        DIR *root = opendir("sdmc:/switch");
        if (!root) {
            error = tr("Не удалось открыть папку sdmc:/switch на SD-карте",
                       "Could not open sdmc:/switch on the SD card");
            LOG_WARN("scanHomebrew: opendir sdmc:/switch failed (errno=%d)", errno);
            return false;
        }
        closedir(root);

        std::vector<std::string> paths;
        scanNroDir("sdmc:/switch", 4, paths);
        std::sort(paths.begin(), paths.end());
        if (paths.size() > kMaxNroEntries) paths.resize(kMaxNroEntries);
        LOG_INFO("scanHomebrew: nro paths=%zu", paths.size());

        for (const std::string &path : paths) {
            struct stat st {};
            if (stat(path.c_str(), &st) != 0 || !S_ISREG(st.st_mode) || st.st_size <= 0) continue;
            const u64 fileSize = static_cast<u64>(st.st_size);
            NroMeta meta;
            readNroMeta(path, fileSize, language_, meta);
            DiscoveredHomebrew h;
            h.path = path;
            h.title = meta.title.empty() ? fileStem(path) : meta.title;
            h.author = meta.author;
            h.version = meta.version;
            h.size = fileSize;
            h.sizeKnown = true;
            h.hasIcon = meta.hasIcon;
            out.push_back(std::move(h));
        }
        LOG_INFO("scanHomebrew: done found=%zu", out.size());
        return true;
    }

    bool loadGameIcon(const std::string &gameId, Image &out) override {
        u64 id = 0;
        if (!nsOk_ || !parseGameId(gameId, id) || id == 0) return false;
        std::unique_ptr<NsApplicationControlData> ctl(new (std::nothrow) NsApplicationControlData());
        if (!ctl) return false;
        std::memset(ctl.get(), 0, sizeof(NsApplicationControlData));
        u64 actual = 0;
        Result rc = nsGetApplicationControlData(NsApplicationControlSource_Storage, id, ctl.get(),
                                                sizeof(NsApplicationControlData), &actual);
        if (R_FAILED(rc)) return false;
        const u64 iconStart = offsetof(NsApplicationControlData, icon);
        if (actual <= iconStart) return false;
        u64 len = actual - iconStart;
        if (len > sizeof(ctl->icon)) len = sizeof(ctl->icon);
        const bool ok = decodeJpegImage(ctl->icon, static_cast<int>(len), out);
        if (!ok) LOG_DEBUG("platform: game icon decode failed for %s", gameId.c_str());
        return ok;
    }

    bool loadHomebrewIcon(const std::string &path, Image &out) override {
        if (!isValidHomebrewPath(path)) return false;
        struct stat st {};
        if (stat(path.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) return false;
        NroMeta meta;
        readNroMeta(path, static_cast<u64>(st.st_size), language_, meta);
        if (!meta.hasIcon || meta.iconSize == 0 || meta.iconSize > kMaxIconBytes) return false;
        std::vector<unsigned char> bytes(static_cast<size_t>(meta.iconSize));
        FILE *f = std::fopen(path.c_str(), "rb");
        if (!f) return false;
        bool ok = std::fseek(f, static_cast<long>(meta.iconOffset), SEEK_SET) == 0 &&
                  std::fread(bytes.data(), 1, bytes.size(), f) == bytes.size();
        std::fclose(f);
        if (!ok) return false;
        const bool decoded = decodeJpegImage(bytes.data(), static_cast<int>(bytes.size()), out);
        if (!decoded) LOG_DEBUG("platform: homebrew icon decode failed for %s", path.c_str());
        return decoded;
    }

    std::string openKeyboard(const std::string &title, const std::string &initial, int maxLen,
                             bool &canceled) override {
        canceled = true;
        LOG_INFO("platform: openKeyboard maxLen=%d initial=%zu", maxLen, initial.size());
        SwkbdConfig kbd {};
        Result rc = swkbdCreate(&kbd, 0);
        if (R_FAILED(rc)) {
            logWriteResult(LogLevel::Warn, "platform: swkbdCreate failed", rc);
            return initial;
        }
        swkbdConfigMakePresetDefault(&kbd);
        swkbdConfigSetType(&kbd, SwkbdType_Normal);
        swkbdConfigSetHeaderText(&kbd, title.c_str());
        swkbdConfigSetBlurBackground(&kbd, 1);
        if (maxLen > 0) {
            swkbdConfigSetStringLenMax(&kbd, static_cast<u32>(maxLen));
            swkbdConfigSetStringLenMin(&kbd, 0);
        }
        if (!initial.empty()) swkbdConfigSetInitialText(&kbd, initial.c_str());

        size_t cap = 256;
        if (maxLen > 0) cap = std::max<size_t>(256, static_cast<size_t>(maxLen) * 4u + 16u);
        if (cap > 4096) cap = 4096;
        std::vector<char> buf(cap, 0);
        rc = swkbdShow(&kbd, buf.data(), buf.size());
        swkbdClose(&kbd);
        if (R_FAILED(rc)) {
            logWriteResult(LogLevel::Warn, "platform: swkbdShow failed", rc);
            return initial;
        }
        buf.back() = '\0';
        canceled = false;
        LOG_INFO("platform: openKeyboard done len=%zu", std::strlen(buf.data()));
        return std::string(buf.data());
    }

    LaunchOutcome launchGame(const std::string &gameId) override {
        LaunchOutcome o;
        u64 id = 0;
        if (!parseGameId(gameId, id) || id == 0) {
            o.error = tr("Некорректный идентификатор игры.", "Invalid game identifier.");
            LOG_WARN("launchGame: invalid id %s", gameId.c_str());
            return o;
        }
        const AppletType at = appletGetAppletType();
        const bool appMode = (at == AppletType_Application || at == AppletType_SystemApplication);
        LOG_INFO("launchGame: begin id=%s mode=%s", hexTitleId(id).c_str(), appMode ? "application" : "applet");
        Result rc = 0;
        if (appMode) {
            LOG_INFO("launchGame: appletRequestLaunchApplication");
            rc = appletRequestLaunchApplication(id, nullptr);
        } else {
            // Home-menu launch request through the general channel ("SAMS"):
            // the system HOME applet picks the title id and user after we exit.
            u64 uid0 = 0, uid1 = 0;
            if (accOk_) {
                AccountUid uid {};
                if (R_SUCCEEDED(accountGetLastOpenedUser(&uid))) {
                    uid0 = uid.uid[0];
                    uid1 = uid.uid[1];
                } else {
                    LOG_WARN("launchGame: accountGetLastOpenedUser failed");
                }
            }
            struct SamsHeader {
                u32 magic, version, msg, reserved;
            } hdr {0x534D4153u, 1u, 100u, 0u};
            struct SamsLaunch {
                u64 titleId;
                u64 uid[2];
            } args {id, {uid0, uid1}};
            AppletStorage st {};
            bool storageCreated = false;
            LOG_INFO("launchGame: appletCreateStorage for SAMS");
            rc = appletCreateStorage(&st, static_cast<s64>(sizeof(hdr) + sizeof(args)));
            if (R_SUCCEEDED(rc)) {
                storageCreated = true;
                LOG_INFO("launchGame: appletStorageWrite");
                rc = appletStorageWrite(&st, 0, &hdr, sizeof(hdr));
                if (R_SUCCEEDED(rc)) rc = appletStorageWrite(&st, static_cast<s64>(sizeof(hdr)), &args, sizeof(args));
            }
            if (R_SUCCEEDED(rc)) {
                LOG_INFO("launchGame: appletPushToGeneralChannel");
                rc = appletPushToGeneralChannel(&st); // closes the storage itself
                storageCreated = false;
            }
            if (storageCreated) appletStorageClose(&st);
        }
        char code[24];
        std::snprintf(code, sizeof(code), "0x%X", rc);
        LOG_INFO("launchGame: %s %s rc=%s", hexTitleId(id).c_str(), appMode ? "app" : "applet", code);
        if (R_FAILED(rc)) {
            if (appMode) {
                o.error = std::string(tr("Система отклонила запуск (", "The system rejected the launch (")) + code + ").";
            } else {
                o.error = std::string(tr("Система не приняла запрос запуска (", "The system did not accept the launch request (")) +
                          code + tr("). Запустите DeskNX поверх игры (title override) или откройте игру из меню консоли.",
                                    "). Start DeskNX over a game (title override) or open the game from the console menu.");
            }
            return o;
        }
        exitAfterLaunch_ = true;
        o.ok = true;
        return o;
    }

    LaunchOutcome launchHomebrew(const std::string &path) override {
        LaunchOutcome o;
        LOG_INFO("launchHomebrew: begin %s", path.c_str());
        if (!isValidHomebrewPath(path)) {
            o.error = tr("Некорректный путь к Homebrew.", "Invalid homebrew path.");
            LOG_WARN("launchHomebrew: invalid path");
            return o;
        }
        struct stat st {};
        if (stat(path.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) {
            o.error = tr("Файл Homebrew не найден на SD-карте.", "Homebrew file not found on the SD card.");
            LOG_WARN("launchHomebrew: file missing %s", path.c_str());
            return o;
        }
        if (!envHasNextLoad()) {
            o.error = tr("Загрузчик не поддерживает запуск NRO. Откройте DeskNX из Homebrew Menu (hbmenu).",
                         "The loader does not support NRO chain-loading. Start DeskNX from Homebrew Menu (hbmenu).");
            LOG_WARN("launchHomebrew: envHasNextLoad false");
            return o;
        }
        const std::string argv = "\"" + path + "\"";
        Result rc = envSetNextLoad(path.c_str(), argv.c_str());
        char code[24];
        std::snprintf(code, sizeof(code), "0x%X", rc);
        LOG_INFO("launchHomebrew: %s rc=%s", path.c_str(), code);
        if (R_FAILED(rc)) {
            o.error = std::string(tr("Загрузчик отклонил запуск NRO (", "The loader rejected the NRO launch (")) + code + ").";
            return o;
        }
        exitAfterLaunch_ = true;
        o.ok = true;
        return o;
    }

    bool exitRequested() const override { return exitAfterLaunch_; }

    void logLine(const std::string &line) override {
        if (!line.empty()) LOG_INFO("app: %s", line.c_str());
    }

private:
    const char *tr(const char *ruText, const char *enText) const { return language_ == "ru" ? ruText : enText; }

    bool romfsOk_ = false;
    bool setsysOk_ = false;
    bool setOk_ = false;
    bool nsOk_ = false;
    bool psmOk_ = false;
    bool nifmOk_ = false;
    bool timeOk_ = false;
    bool accOk_ = false;
    bool exitAfterLaunch_ = false;
    AppletType appletMode_ = AppletType_Application;
    std::string language_ = "ru";
    std::string defaultLanguage_ = "ru";
    SystemInfo fw_;
    PadState pad_ {};
    bool touchActive_ = false;
    u32 touchFinger_ = 0;
    float lastTouchX_ = 0.0f;
    float lastTouchY_ = 0.0f;
};

} // namespace

std::unique_ptr<Platform> createPlatform() { return std::unique_ptr<Platform>(new SwitchPlatform()); }
