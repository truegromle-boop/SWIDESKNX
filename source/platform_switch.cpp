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
#include "album_util.h"
#include "../include/desknx/NroScanner.hpp"
#include "../include/desknx/SteamGridDbClient.hpp"

#include "../vendor/stb_image.h"

#include <switch.h>
#include <switch/applets/album_la.h>
#include <switch/applets/hid_la.h>
#include <switch/applets/libapplet.h>
#include <curl/curl.h>
#include <malloc.h>

#include <algorithm>
#include <cerrno>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <new>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include <dirent.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

namespace {

constexpr const char *kConfigDir = "sdmc:/switch/DeskNX";
constexpr const char *kCacheDir = "sdmc:/switch/DeskNX/cache";
constexpr const char *kCacheIconsDir = "sdmc:/switch/DeskNX/cache/icons";
constexpr const char *kGamesCachePath = "sdmc:/switch/DeskNX/cache/games.tsv";
constexpr const char *kGamesCacheTmp = "sdmc:/switch/DeskNX/cache/games.tmp";
constexpr const char *kNroCachePath = "sdmc:/switch/DeskNX/cache/nro-metadata.tsv";
constexpr const char *kNroCacheTmp = "sdmc:/switch/DeskNX/cache/nro-metadata.tmp";
constexpr const char *kNroFilesCachePath = "sdmc:/switch/DeskNX/cache/nro-files.tsv";
constexpr const char *kNroFilesCacheTmp = "sdmc:/switch/DeskNX/cache/nro-files.tmp";
constexpr const char *kCoversDir = "sdmc:/switch/DeskNX/covers";
constexpr const char *kCacheWallpapersDir = "sdmc:/switch/DeskNX/cache/wallpapers";
constexpr const char *kAlbumRoot = "sdmc:/Nintendo/Album";
constexpr const char *kMediaDir = "sdmc:/switch/DeskNX/media";
constexpr const char *kFontsDir = "sdmc:/switch/DeskNX/fonts";
constexpr const char *kCoverPreviewPath = "sdmc:/switch/DeskNX/covers/_preview.img";
constexpr const char *kCoverPreviewTmp = "sdmc:/switch/DeskNX/covers/_preview.tmp";
constexpr size_t kMaxImageFileBytes = 16u * 1024u * 1024u;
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

bool readWholeFile(const std::string &path, std::string &out);
bool decodeJpegImage(const unsigned char *data, int len, Image &out);

void ensureCacheDirs() {
    ensureConfigDir();
    if (!pathIsDirectory(kCacheDir)) mkdir(kCacheDir, 0777);
    if (!pathIsDirectory(kCacheIconsDir)) mkdir(kCacheIconsDir, 0777);
    if (!pathIsDirectory(kCoversDir)) mkdir(kCoversDir, 0777);
    if (!pathIsDirectory(kCacheWallpapersDir)) mkdir(kCacheWallpapersDir, 0777);
    if (!pathIsDirectory(kMediaDir)) mkdir(kMediaDir, 0777);
    if (!pathIsDirectory(kFontsDir)) mkdir(kFontsDir, 0777);
}

std::string tsvClean(const std::string &s) {
    std::string r = s;
    for (char &c : r) {
        if (c == '\t' || c == '\n' || c == '\r') c = ' ';
    }
    return r;
}

std::vector<std::string> splitTabs(const std::string &line) {
    std::vector<std::string> out;
    size_t start = 0;
    while (start <= line.size()) {
        size_t end = line.find('\t', start);
        if (end == std::string::npos) end = line.size();
        out.push_back(line.substr(start, end - start));
        if (end == line.size()) break;
        start = end + 1;
    }
    return out;
}

std::string iconCachePath(const std::string &hexId) { return std::string(kCacheIconsDir) + "/" + hexId + ".jpg"; }
bool parseGameId(const std::string &id, u64 &out);
std::string hexTitleId(u64 id);
std::string customCoverPathForItem(const std::string &itemId) {
    u64 id = 0;
    if (!parseGameId(itemId, id) || id == 0) return std::string();
    return std::string(kCoversDir) + "/" + hexTitleId(id) + ".img";
}

bool saveCachedJpegPath(const std::string &filePath, const unsigned char *data, size_t len) {
    if (!data || len < 4 || len > kMaxIconBytes) return false;
    if (data[0] != 0xFF || data[1] != 0xD8) return false; // not a JPEG
    ensureCacheDirs();
    FILE *f = std::fopen(filePath.c_str(), "wb");
    if (!f) return false;
    bool ok = std::fwrite(data, 1, len, f) == len;
    if (ok) ok = std::fflush(f) == 0;
    if (std::fclose(f) != 0) ok = false;
    return ok;
}

bool readCachedJpegPath(const std::string &filePath, Image &out) {
    std::string bytes;
    if (!readWholeFile(filePath, bytes) || bytes.empty() || bytes.size() > kMaxIconBytes) return false;
    return decodeJpegImage(reinterpret_cast<const unsigned char *>(bytes.data()), static_cast<int>(bytes.size()), out);
}

bool saveCachedIcon(const std::string &hexId, const unsigned char *data, size_t len) {
    return saveCachedJpegPath(iconCachePath(hexId), data, len);
}

bool readCachedIcon(const std::string &hexId, Image &out) {
    return readCachedJpegPath(iconCachePath(hexId), out);
}

std::string homebrewIconCachePath(const std::string &path, u64 size, u64 mtime) {
    u64 h = 1469598103934665603ull;
    for (unsigned char ch : path) { h ^= ch; h *= 1099511628211ull; }
    char buf[96];
    std::snprintf(buf, sizeof(buf), "/hb_%016llx_%llx_%llx.jpg", static_cast<unsigned long long>(h),
                  static_cast<unsigned long long>(size), static_cast<unsigned long long>(mtime));
    return std::string(kCacheIconsDir) + buf;
}

u64 ticksToMs(u64 ticks) {
    const u64 freq = armGetSystemTickFreq();
    if (freq == 0) return 0;
    return static_cast<u64>((static_cast<unsigned long long>(ticks) * 1000ull) / freq);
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

std::string hexAccountUid(const AccountUid &uid) {
    char buf[40];
    std::snprintf(buf, sizeof(buf), "%016llx%016llx", static_cast<unsigned long long>(uid.uid[0]),
                  static_cast<unsigned long long>(uid.uid[1]));
    return std::string(buf);
}

bool parseAccountUid(const std::string &s, AccountUid &out) {
    out = AccountUid{};
    if (s.size() != 32) return false;
    auto parse16 = [](const std::string &t, u64 &v) {
        u64 r = 0;
        for (char c : t) {
            int d;
            if (c >= '0' && c <= '9') d = c - '0';
            else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
            else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
            else return false;
            r = (r << 4) | static_cast<u64>(d);
        }
        v = r;
        return true;
    };
    return parse16(s.substr(0, 16), out.uid[0]) && parse16(s.substr(16, 16), out.uid[1]);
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

Result fetchControlData(u64 id, NsApplicationControlData *ctl, u64 &actual) {
    actual = 0;
    if (hosversionAtLeast(19, 0, 0)) {
        u32 unk = 0;
        Result rc = nsGetApplicationControlData2(NsApplicationControlSource_Storage, id, ctl,
                                                 sizeof(NsApplicationControlData), 0xFF, 0, &actual, &unk);
        if (R_SUCCEEDED(rc)) return rc;
    }
    return nsGetApplicationControlData(NsApplicationControlSource_Storage, id, ctl, sizeof(NsApplicationControlData),
                                       &actual);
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

uint32_t fnv1a32(const std::string &s) {
    uint32_t h = 2166136261u;
    for (unsigned char c : s) {
        h ^= c;
        h *= 16777619u;
    }
    return h;
}

std::string albumThumbCachePath(const std::string &path, long long mtime, int maxW) {
    char buf[96];
    std::snprintf(buf, sizeof(buf), "/%08x_%llx_%d.rgba", fnv1a32(path), mtime, maxW);
    return std::string(kCacheWallpapersDir) + buf;
}

bool loadCachedRawImage(const std::string &file, int expectW, Image &out) {
    FILE *f = std::fopen(file.c_str(), "rb");
    if (!f) return false;
    char magic[4] = {};
    uint32_t w = 0, h = 0;
    bool ok = std::fread(magic, 1, 4, f) == 4 && std::fread(&w, sizeof(w), 1, f) == 1 &&
              std::fread(&h, sizeof(h), 1, f) == 1 && std::memcmp(magic, "DNW1", 4) == 0 && w > 0 && h > 0 &&
              w <= static_cast<uint32_t>(expectW) + 1 && w <= 2048 && h <= 2048;
    if (!ok) {
        std::fclose(f);
        return false;
    }
    out.reset(static_cast<int>(w), static_cast<int>(h));
    if (!out.valid()) {
        std::fclose(f);
        return false;
    }
    const size_t bytes = static_cast<size_t>(w) * static_cast<size_t>(h) * 4u;
    ok = std::fread(out.px.data(), 1, bytes, f) == bytes;
    std::fclose(f);
    if (!ok) out = Image{};
    return ok;
}

bool saveCachedRawImage(const std::string &file, const Image &img) {
    if (!img.valid()) return false;
    ensureCacheDirs();
    const std::string tmp = file + ".tmp";
    FILE *f = std::fopen(tmp.c_str(), "wb");
    if (!f) return false;
    const uint32_t w = static_cast<uint32_t>(img.w), h = static_cast<uint32_t>(img.h);
    bool ok = std::fwrite("DNW1", 1, 4, f) == 4 && std::fwrite(&w, sizeof(w), 1, f) == 1 &&
              std::fwrite(&h, sizeof(h), 1, f) == 1;
    const size_t bytes = static_cast<size_t>(img.w) * static_cast<size_t>(img.h) * 4u;
    if (ok) ok = std::fwrite(img.px.data(), 1, bytes, f) == bytes;
    std::fclose(f);
    if (!ok) {
        remove(tmp.c_str());
        return false;
    }
    remove(file.c_str());
    if (rename(tmp.c_str(), file.c_str()) != 0) {
        remove(tmp.c_str());
        return false;
    }
    return true;
}

// libnx threadCreate requires the static stack backing to be page-aligned
// (otherwise it returns LibnxError_BadInput = 0x1759 and the worker never starts).
alignas(0x1000) u8 gSgdbThreadStack[0x80000];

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
        else ensureCacheDirs();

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
        if (sgdbThreadRunning_ && __atomic_load_n(&sgdbPublished_, __ATOMIC_ACQUIRE)) {
            const SgdbSnapshot tmp = sgdbPoll();
            (void)tmp;
        }
        if (!sgdbThreadRunning_) {
            if (sgdbCurlInited_) {
                curl_global_cleanup();
                sgdbCurlInited_ = false;
            }
            if (sgdbSocketInited_) {
                socketExit();
                sgdbSocketInited_ = false;
            }
        }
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
        // Joy-Con battery levels (Horizon reports 0..4, not an exact percent).
        {
            auto assignJoy = [](JoyConPower &dst, const HidPowerInfo &info) {
                dst.connected = true;
                dst.batteryLevel = static_cast<int>(std::min<u32>(info.battery_level, 4u));
                dst.charging = info.is_charging;
            };
            auto inspectJoy = [&](HidNpadIdType id) {
                const u32 device = hidGetNpadDeviceType(id);
                const bool left = (device & (HidDeviceTypeBits_JoyLeft | HidDeviceTypeBits_HandheldLeft)) != 0;
                const bool right = (device & (HidDeviceTypeBits_JoyRight | HidDeviceTypeBits_HandheldRight)) != 0;
                if (!left && !right) return;
                if (left && right) {
                    HidPowerInfo li {}, ri {};
                    hidGetNpadPowerInfoSplit(id, &li, &ri);
                    if (!si.joyconLeft.connected) assignJoy(si.joyconLeft, li);
                    if (!si.joyconRight.connected) assignJoy(si.joyconRight, ri);
                    return;
                }
                HidPowerInfo info {};
                hidGetNpadPowerInfoSingle(id, &info);
                if (left && !si.joyconLeft.connected) assignJoy(si.joyconLeft, info);
                if (right && !si.joyconRight.connected) assignJoy(si.joyconRight, info);
            };
            inspectJoy(HidNpadIdType_Handheld);
            for (int i = 0; i < 8; ++i) inspectJoy(static_cast<HidNpadIdType>(i));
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
                si.netType = (type == NifmInternetConnectionType_WiFi) ? 1 : (type == NifmInternetConnectionType_Ethernet ? 2 : 0);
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

        // Process memory: the kernel's UsedMemorySize reports the whole reserved applet
        // pool (always ~3.1 GB). Use the allocator's real in-use bytes instead.
        {
            u64 total = 0;
            if (R_SUCCEEDED(svcGetInfo(&total, InfoType_TotalMemorySize, CUR_PROCESS_HANDLE, 0)) && total > 0) {
                const struct mallinfo mi = mallinfo();
                u64 used = static_cast<u64>(mi.uordblks) + static_cast<u64>(mi.hblkhd);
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
            auto addPower = [&](const std::string &name, u32 level, bool charging) {
                ControllerPower cp;
                cp.name = name;
                cp.batteryLevel = level <= 4u ? static_cast<int>(level) : -1;
                cp.charging = charging;
                if (si.controllerPower.size() < 8) si.controllerPower.push_back(std::move(cp));
            };
            for (int id = static_cast<int>(HidNpadIdType_No1); id <= static_cast<int>(HidNpadIdType_No8); ++id) {
                const u32 styles = hidGetNpadStyleSet(static_cast<HidNpadIdType>(id));
                if (!styles) continue;
                if (styles & HidNpadStyleTag_NpadFullKey) {
                    names.push_back("Pro Controller");
                    count += 1;
                    HidPowerInfo pi {};
                    hidGetNpadPowerInfoSingle(static_cast<HidNpadIdType>(id), &pi);
                    addPower("Pro Controller", pi.battery_level, pi.is_charging);
                }
                if (styles & HidNpadStyleTag_NpadHandheld) {
                    handheldSeen = true;
                    names.push_back("Joy-Con (L) + Joy-Con (R)");
                    count += 2;
                    HidPowerInfo li {}, ri {};
                    hidGetNpadPowerInfoSplit(static_cast<HidNpadIdType>(id), &li, &ri);
                    addPower("Joy-Con (L)", li.battery_level, li.is_charging);
                    addPower("Joy-Con (R)", ri.battery_level, ri.is_charging);
                }
                if (styles & HidNpadStyleTag_NpadJoyDual) {
                    names.push_back("Joy-Con (L) + Joy-Con (R)");
                    count += 2;
                    HidPowerInfo li {}, ri {};
                    hidGetNpadPowerInfoSplit(static_cast<HidNpadIdType>(id), &li, &ri);
                    addPower("Joy-Con (L)", li.battery_level, li.is_charging);
                    addPower("Joy-Con (R)", ri.battery_level, ri.is_charging);
                }
                if (styles & HidNpadStyleTag_NpadJoyLeft) {
                    names.push_back("Joy-Con (L)");
                    count += 1;
                    HidPowerInfo pi {};
                    hidGetNpadPowerInfoSingle(static_cast<HidNpadIdType>(id), &pi);
                    addPower("Joy-Con (L)", pi.battery_level, pi.is_charging);
                }
                if (styles & HidNpadStyleTag_NpadJoyRight) {
                    names.push_back("Joy-Con (R)");
                    count += 1;
                    HidPowerInfo pi {};
                    hidGetNpadPowerInfoSingle(static_cast<HidNpadIdType>(id), &pi);
                    addPower("Joy-Con (R)", pi.battery_level, pi.is_charging);
                }
                if (styles & HidNpadStyleTag_NpadGc) {
                    names.push_back("GameCube Controller");
                    count += 1;
                    addPower("GameCube Controller", 5u, false);
                }
            }
            const u32 hh = hidGetNpadStyleSet(HidNpadIdType_Handheld);
            if (!handheldSeen && (hh & HidNpadStyleTag_NpadHandheld)) {
                names.push_back("Joy-Con (L) + Joy-Con (R)");
                count += 2;
                HidPowerInfo li {}, ri {};
                hidGetNpadPowerInfoSplit(HidNpadIdType_Handheld, &li, &ri);
                addPower("Joy-Con (L)", li.battery_level, li.is_charging);
                addPower("Joy-Con (R)", ri.battery_level, ri.is_charging);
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
        if (b & (HidNpadButton_StickL | HidNpadButton_StickR)) h |= Btn::Tools;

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
            const float tx = static_cast<float>(t.x);
            const float ty = static_cast<float>(t.y);
            if (!touchActive_ || t.finger_id != touchFinger_) {
                touchActive_ = true;
                touchFinger_ = t.finger_id;
                lastTouchX_ = tx;
                lastTouchY_ = ty;
                in.touchDown = true;
                in.touchHeld = true;
                in.touchX = tx;
                in.touchY = ty;
            } else {
                in.touchHeld = true;
                in.touchDX = tx - lastTouchX_;
                in.touchDY = ty - lastTouchY_;
                in.touchX = tx;
                in.touchY = ty;
                lastTouchX_ = tx;
                lastTouchY_ = ty;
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

    bool scanGamesBegin(bool forceRefresh, std::string &error) override {
        error.clear();
        gameIds_.clear();
        gameIdx_ = 0;
        gameForce_ = forceRefresh;
        gameCacheDirty_ = false;
        gameFailures_ = 0;
        gameCacheHits_ = 0;
        gameTicksStart_ = armGetSystemTick();
        gameTicksCtl_ = 0;
        gameTicksOcc_ = 0;
        LOG_INFO("scanGames: begin force=%d", forceRefresh ? 1 : 0);
        if (!nsOk_) {
            error = tr("Служба приложений недоступна", "Application service unavailable");
            LOG_WARN("scanGames: ns service unavailable");
            return false;
        }
        loadGameCache();
        if (!gameCtl_) {
            gameCtl_.reset(new (std::nothrow) NsApplicationControlData());
            if (!gameCtl_) {
                error = tr("Недостаточно памяти для списка игр", "Not enough memory for the game list");
                LOG_ERROR("scanGames: out of memory for control data");
                return false;
            }
        }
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
                    LOG_WARN("scanGames: list failed rc=%s", code);
                    return false;
                }
                break;
            }
            if (got <= 0) break;
            for (s32 i = 0; i < got; ++i) {
                const u64 id = records[i].application_id;
                if (id == 0) continue;
                if (std::find(gameIds_.begin(), gameIds_.end(), id) == gameIds_.end()) gameIds_.push_back(id);
            }
            offset += got;
            if (got < 32) break;
        }
        LOG_INFO("scanGames: listed=%zu cache=%zu", gameIds_.size(), gameCache_.size());
        return true;
    }

    ScanStepStatus scanGamesNext(DiscoveredGame &out, std::string &error) override {
        error.clear();
        if (!nsOk_ || !gameCtl_) return ScanStepStatus::Error;
        if (gameIdx_ >= gameIds_.size()) {
            if (gameCacheDirty_) {
                writeGameCache();
                gameCacheDirty_ = false;
            }
            LOG_INFO("scanGames: done listed=%zu cacheHits=%zu failed=%zu ctl_ms=%llu occ_ms=%llu total_ms=%llu",
                     gameIds_.size(), gameCacheHits_, gameFailures_,
                     static_cast<unsigned long long>(ticksToMs(gameTicksCtl_)),
                     static_cast<unsigned long long>(ticksToMs(gameTicksOcc_)),
                     static_cast<unsigned long long>(ticksToMs(armGetSystemTick() - gameTicksStart_)));
            return ScanStepStatus::Done;
        }
        const u64 id = gameIds_[gameIdx_++];
        const std::string key = hexTitleId(id);
        DiscoveredGame g;
        g.id = "game:" + key;
        auto cit = gameCache_.find(key);
        if (!gameForce_ && cit != gameCache_.end()) {
            g.title = cit->second.title;
            g.author = cit->second.author;
            g.version = cit->second.version;
            g.size = cit->second.size;
            g.sizeKnown = cit->second.sizeKnown;
            ++gameCacheHits_;
            out = std::move(g);
            return ScanStepStatus::Item;
        }
        std::memset(gameCtl_.get(), 0, sizeof(NsApplicationControlData));
        u64 actual = 0;
        const u64 t0 = armGetSystemTick();
        const Result rc = fetchControlData(id, gameCtl_.get(), actual);
        gameTicksCtl_ += armGetSystemTick() - t0;
        const bool metadataOk = R_SUCCEEDED(rc);
        if (metadataOk) {
            std::string title, author;
            if (pickNacpText(gameCtl_->nacp, language_, title, author)) {
                g.title = title;
                g.author = author;
            }
            g.version = boundedField(gameCtl_->nacp.display_version, sizeof(gameCtl_->nacp.display_version));
            const u64 iconStart = offsetof(NsApplicationControlData, icon);
            if (actual > iconStart) {
                u64 len = actual - iconStart;
                if (len > sizeof(gameCtl_->icon)) len = sizeof(gameCtl_->icon);
                if (len <= kMaxIconBytes) saveCachedIcon(key, gameCtl_->icon, static_cast<size_t>(len));
            }
        } else {
            ++gameFailures_;
            if (gameFailures_ <= 3) logWriteResult(LogLevel::Warn, ("scanGames: control data " + key).c_str(), rc);
        }
        NsApplicationOccupiedSize occ {};
        const u64 t1 = armGetSystemTick();
        const Result occRc = nsCalculateApplicationOccupiedSize(id, &occ);
        gameTicksOcc_ += armGetSystemTick() - t1;
        if (R_SUCCEEDED(occRc)) {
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
        if (metadataOk) {
            GameCacheEntry ce;
            ce.title = g.title;
            ce.author = g.author;
            ce.version = g.version;
            ce.size = g.size;
            ce.sizeKnown = g.sizeKnown;
            gameCache_[key] = std::move(ce);
            gameCacheDirty_ = true;
        }
        out = std::move(g);
        return ScanStepStatus::Item;
    }

    bool scanHomebrewBegin(bool forceRefresh, std::string &error) override {
        error.clear();
        closeNroDir();
        nroPendingDirs_.clear();
        nroPendingFiles_.clear();
        nroPhaseFiles_ = false;
        nroScanForce_ = forceRefresh;
        nroCacheDirty_ = false;
        nroDirPos_ = 0;
        nroOutCount_ = 0;
        nroReport_ = {};
        nroTicksStart_ = armGetSystemTick();
        LOG_INFO("scanHomebrew: begin force=%d", forceRefresh ? 1 : 0);
        loadNroCache();
        if (!nroScanForce_) {
            bool haveList = loadNroFileList(nroPendingFiles_);
            if (!haveList && !nroCache_.empty()) {
                // Upgrade path from older builds that cached metadata but not the file list.
                nroPendingFiles_.clear();
                for (const auto &kv : nroCache_) {
                    nroPendingFiles_.push_back(NroFileEntry{kv.first, kv.second.size, kv.second.mtime});
                }
                writeNroFileList(nroPendingFiles_);
                haveList = true;
                LOG_INFO("scanHomebrew: bootstrapped file list from metadata entries=%zu", nroPendingFiles_.size());
            }
            if (haveList) {
                std::sort(nroPendingFiles_.begin(), nroPendingFiles_.end(),
                          [](const NroFileEntry &a, const NroFileEntry &b) { return a.path < b.path; });
                nroPhaseFiles_ = true;
                nroReport_ = {};
                nroReport_.rootOpened = true;
                nroReport_.complete = true;
                nroReport_.filesFound = nroPendingFiles_.size();
                nroTicksStart_ = armGetSystemTick();
                LOG_INFO("scanHomebrew: cache files=%zu", nroPendingFiles_.size());
                return true;
            }
        }
        DIR *root = opendir("sdmc:/switch");
        if (!root) {
            error = tr("Не удалось открыть папку sdmc:/switch на SD-карте",
                       "Could not open sdmc:/switch on the SD card");
            LOG_WARN("scanHomebrew: opendir sdmc:/switch failed (errno=%d)", errno);
            return false;
        }
        loadNroCache();
        nroCurDir_ = root;
        nroCurPath_ = "sdmc:/switch";
        nroCurDepth_ = 0;
        nroReport_.rootOpened = true;
        nroReport_.directoriesVisited = 1;
        return true;
    }

    ScanStepStatus scanHomebrewNext(DiscoveredHomebrew &out, std::string &error) override {
        error.clear();
        if (!nroPhaseFiles_) {
            int processed = 0;
            while (processed < 64) {
                if (!nroCurDir_) {
                    if (nroPendingDirs_.empty()) {
                        nroPhaseFiles_ = true;
                        std::sort(nroPendingFiles_.begin(), nroPendingFiles_.end(),
                                  [](const NroFileEntry &a, const NroFileEntry &b) { return a.path < b.path; });
                        if (nroReport_.complete) writeNroFileList(nroPendingFiles_);
                        LOG_INFO("scanHomebrew: dirs done dirs=%zu entries=%zu nros=%zu truncated=%d ms=%llu",
                                 nroReport_.directoriesVisited, nroReport_.entriesVisited,
                                 nroPendingFiles_.size(), nroReport_.complete ? 0 : 1,
                                 static_cast<unsigned long long>(ticksToMs(armGetSystemTick() - nroTicksStart_)));
                        break;
                    }
                    PendingDir next = std::move(nroPendingDirs_.back());
                    nroPendingDirs_.pop_back();
                    nroCurDir_ = opendir(next.path.c_str());
                    if (!nroCurDir_) {
                        ++nroReport_.inaccessibleDirectories;
                        nroReport_.complete = false;
                        continue;
                    }
                    nroCurPath_ = std::move(next.path);
                    nroCurDepth_ = next.depth;
                    ++nroReport_.directoriesVisited;
                    continue;
                }
                errno = 0;
                dirent *e = readdir(nroCurDir_);
                if (!e) {
                    if (errno != 0) {
                        nroReport_.complete = false;
                        if (nroReport_.firstError == 0) nroReport_.firstError = errno;
                    }
                    closedir(nroCurDir_);
                    nroCurDir_ = nullptr;
                    continue;
                }
                ++processed;
                if (nroReport_.entriesVisited >= desknx::nro_scan::MaxEntries) {
                    nroReport_.complete = false;
                    nroReport_.limitReached = true;
                    break;
                }
                ++nroReport_.entriesVisited;
                const std::string name = e->d_name;
                if (name.empty() || name == "." || name == ".." || name[0] == '.') continue;
                if (nroCurDepth_ == 0 && name == "DeskNX") continue;
                const std::string full = nroCurPath_ + "/" + name;
                auto type = desknx::nro_scan::classifyEntryType(*e);
                struct stat st {};
                bool haveStat = false;
                if (type == desknx::nro_scan::EntryType::Unknown) {
                    ++nroReport_.statChecks;
                    ++nroReport_.fallbackStatChecks;
                    if (stat(full.c_str(), &st) != 0) {
                        const int err = errno;
                        if (err == ENOENT) {
                            ++nroReport_.changedEntries;
                        } else {
                            nroReport_.complete = false;
                            if (nroReport_.firstError == 0) nroReport_.firstError = err;
                        }
                        continue;
                    }
                    haveStat = true;
                    if (S_ISDIR(st.st_mode)) type = desknx::nro_scan::EntryType::Directory;
                    else if (S_ISREG(st.st_mode)) type = desknx::nro_scan::EntryType::Regular;
                    else type = desknx::nro_scan::EntryType::Other;
                    if (type == desknx::nro_scan::EntryType::Regular && desknx::nro_scan::hasNroExtension(name))
                        ++nroReport_.nroStatChecks;
                } else {
                    ++nroReport_.dTypeClassifiedEntries;
                }
                if (type == desknx::nro_scan::EntryType::Directory) {
                    if (nroCurDepth_ >= desknx::nro_scan::MaxDepth) {
                        ++nroReport_.directoriesBeyondDepth;
                        nroReport_.complete = false;
                        continue;
                    }
                    if (nroReport_.directoriesVisited + nroPendingDirs_.size() >=
                        desknx::nro_scan::MaxDirectories) {
                        nroReport_.complete = false;
                        nroReport_.limitReached = true;
                        continue;
                    }
                    nroPendingDirs_.push_back(PendingDir{full, nroCurDepth_ + 1});
                    continue;
                }
                if (type != desknx::nro_scan::EntryType::Regular || !desknx::nro_scan::hasNroExtension(name))
                    continue;
                if (isOwnNroName(name)) continue;
                if (!haveStat) {
                    ++nroReport_.statChecks;
                    ++nroReport_.nroStatChecks;
                    if (stat(full.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) {
                        const int err = errno;
                        if (err == ENOENT) ++nroReport_.changedEntries;
                        else if (err != 0) {
                            nroReport_.complete = false;
                            if (nroReport_.firstError == 0) nroReport_.firstError = err;
                        }
                        continue;
                    }
                }
                if (nroPendingFiles_.size() >= desknx::nro_scan::MaxFiles) {
                    nroReport_.complete = false;
                    nroReport_.limitReached = true;
                    continue;
                }
                nroPendingFiles_.push_back(NroFileEntry{full, static_cast<u64>(st.st_size),
                                                        static_cast<u64>(st.st_mtime)});
                ++nroReport_.filesFound;
            }
            if (!nroPhaseFiles_) return ScanStepStatus::Working;
        }

        if (nroDirPos_ >= nroPendingFiles_.size()) {
            if (nroCacheDirty_) {
                writeNroCache();
                nroCacheDirty_ = false;
            }
            LOG_INFO("scanHomebrew: done found=%zu dirs=%zu entries=%zu truncated=%d ms=%llu", nroOutCount_,
                     nroReport_.directoriesVisited, nroReport_.entriesVisited, nroReport_.complete ? 0 : 1,
                     static_cast<unsigned long long>(ticksToMs(armGetSystemTick() - nroTicksStart_)));
            return ScanStepStatus::Done;
        }

        const NroFileEntry &f = nroPendingFiles_[nroDirPos_++];
        DiscoveredHomebrew h;
        h.path = f.path;
        h.size = f.size;
        h.sizeKnown = true;
        NroCacheEntry ce;
        bool haveCe = false;
        auto it = nroCache_.find(f.path);
        if (!nroScanForce_ && it != nroCache_.end() && it->second.size == f.size && it->second.mtime == f.mtime) {
            ce = it->second;
            haveCe = true;
        }
        if (!haveCe) {
            NroMeta meta;
            readNroMeta(f.path, f.size, language_, meta);
            ce.title = meta.title;
            ce.author = meta.author;
            ce.version = meta.version;
            ce.hasIcon = meta.hasIcon;
            ce.size = f.size;
            ce.mtime = f.mtime;
            nroCache_[f.path] = ce;
            nroCacheDirty_ = true;
        }
        h.title = ce.title.empty() ? fileStem(f.path) : ce.title;
        h.author = ce.author;
        h.version = ce.version;
        h.hasIcon = ce.hasIcon;
        ++nroOutCount_;
        out = std::move(h);
        return ScanStepStatus::Item;
    }

    bool loadGameIcon(const std::string &gameId, Image &out) override {
        u64 id = 0;
        if (!parseGameId(gameId, id) || id == 0) return false;
        const std::string customPath = customCoverPathForItem(gameId);
        if (!customPath.empty() && loadImageFile(customPath, out)) return true;
        const std::string key = hexTitleId(id);
        if (readCachedIcon(key, out)) return true;
        if (!nsOk_) return false;
        std::unique_ptr<NsApplicationControlData> ctl(new (std::nothrow) NsApplicationControlData());
        if (!ctl) return false;
        std::memset(ctl.get(), 0, sizeof(NsApplicationControlData));
        u64 actual = 0;
        const Result rc = fetchControlData(id, ctl.get(), actual);
        if (R_FAILED(rc)) return false;
        const u64 iconStart = offsetof(NsApplicationControlData, icon);
        if (actual <= iconStart) return false;
        u64 len = actual - iconStart;
        if (len > sizeof(ctl->icon)) len = sizeof(ctl->icon);
        if (len <= kMaxIconBytes) saveCachedIcon(key, ctl->icon, static_cast<size_t>(len));
        const bool ok = decodeJpegImage(ctl->icon, static_cast<int>(len), out);
        if (!ok) LOG_DEBUG("platform: game icon decode failed for %s", gameId.c_str());
        return ok;
    }

    bool loadHomebrewIcon(const std::string &path, Image &out) override {
        if (!isValidHomebrewPath(path)) return false;
        struct stat st {};
        if (stat(path.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) return false;
        const std::string cachePath = homebrewIconCachePath(path, static_cast<u64>(st.st_size), static_cast<u64>(st.st_mtime));
        if (readCachedJpegPath(cachePath, out)) return true;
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
        saveCachedJpegPath(cachePath, bytes.data(), bytes.size());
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

    LaunchOutcome launchGame(const std::string &gameId) override { return launchGameAs(gameId, std::string()); }

    LaunchOutcome launchGameAs(const std::string &gameId, const std::string &profileUid) override {
        LaunchOutcome o;
        u64 id = 0;
        if (!parseGameId(gameId, id) || id == 0) {
            o.error = tr("Некорректный идентификатор игры.", "Invalid game identifier.");
            LOG_WARN("launchGame: invalid id %s", gameId.c_str());
            return o;
        }
        AccountUid chosen {};
        bool haveChosen = false;
        if (!profileUid.empty() && parseAccountUid(profileUid, chosen) && accountUidIsValid(&chosen)) {
            haveChosen = true;
        }
        if (!haveChosen && accOk_) {
            AccountUid candidate {};
            if (R_SUCCEEDED(accountGetPreselectedUser(&candidate)) && accountUidIsValid(&candidate)) {
                chosen = candidate;
                haveChosen = true;
            } else if (R_SUCCEEDED(accountGetLastOpenedUser(&candidate)) && accountUidIsValid(&candidate)) {
                chosen = candidate;
                haveChosen = true;
            }
        }
        const AppletType at = appletGetAppletType();
        const bool appMode = (at == AppletType_Application || at == AppletType_SystemApplication);
        LOG_INFO("launchGame: begin id=%s mode=%s selectedUid=%s chosen=%d", hexTitleId(id).c_str(),
                 appMode ? "application" : "applet", haveChosen ? hexAccountUid(chosen).c_str() : "none",
                 haveChosen ? 1 : 0);
        Result rc = 0;
        if (appMode) {
            bool usedUserPath = false;
            if (haveChosen) {
                LOG_INFO("launchGame: appletRequestLaunchApplicationWithUserAndArgumentForDebug");
                rc = appletRequestLaunchApplicationWithUserAndArgumentForDebug(id, &chosen, 1, false, nullptr, 0);
                if (R_SUCCEEDED(rc)) {
                    usedUserPath = true;
                } else {
                    logWriteResult(LogLevel::Warn, "launchGame: launchWithUser failed, falling back to current user", rc);
                }
            }
            if (!usedUserPath) {
                LOG_INFO("launchGame: appletRequestLaunchApplication");
                rc = appletRequestLaunchApplication(id, nullptr);
            }
            LOG_INFO("launchGame: app mode result userPath=%d rc=0x%X", usedUserPath ? 1 : 0, rc);
        } else {
            // Library-applet mode: ask qlaunch via SAMS RequestToLaunchApplication
            // (message 0x20) with the chosen account uid when supported.
            if (haveChosen && hosversionAtLeast(11, 0, 0)) {
                LOG_INFO("launchGame: libappletRequestToLaunchApplication uid=%s", hexAccountUid(chosen).c_str());
                rc = libappletRequestToLaunchApplication(id, chosen, nullptr, 0, 0);
                if (R_SUCCEEDED(rc)) {
                    LOG_INFO("launchGame: SAMS 0x20 accepted");
                } else {
                    logWriteResult(LogLevel::Warn, "launchGame: SAMS 0x20 failed, using library applet launch", rc);
                }
            }
            if (R_FAILED(rc)) {
                LOG_INFO("launchGame: appletRequestLaunchApplication (library applet)");
                rc = appletRequestLaunchApplication(id, nullptr);
            }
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

    std::vector<ConsoleProfile> listProfiles() override {
        if (profilesLoaded_) return profiles_;
        if (!accOk_) return profiles_;
        profilesLoaded_ = true;
        AccountUid uids[8] {};
        s32 actual = 0;
        const Result rc = accountListAllUsers(uids, 8, &actual);
        if (R_FAILED(rc) || actual <= 0) {
            logWriteResult(LogLevel::Warn, "platform: accountListAllUsers failed", rc);
            return profiles_;
        }
        const s32 count = std::min<s32>(actual, 8);
        for (s32 i = 0; i < count; ++i) {
            if (!accountUidIsValid(&uids[i])) continue;
            ConsoleProfile p;
            p.uid = hexAccountUid(uids[i]);
            p.nickname = "Player " + std::to_string(profiles_.size() + 1);
            AccountProfile prof {};
            if (R_SUCCEEDED(accountGetProfile(&prof, uids[i]))) {
                AccountProfileBase base {};
                AccountUserData udata {};
                if (R_SUCCEEDED(accountProfileGet(&prof, &udata, &base)) && base.nickname[0] != '\0') {
                    p.nickname = boundedField(base.nickname, sizeof(base.nickname));
                }
                u32 imgSize = 0;
                if (R_SUCCEEDED(accountProfileGetImageSize(&prof, &imgSize)) && imgSize > 0 && imgSize <= 0x40000) {
                    std::vector<unsigned char> buf(imgSize);
                    u32 got = 0;
                    if (R_SUCCEEDED(accountProfileLoadImage(&prof, buf.data(), buf.size(), &got)) && got > 0 &&
                        got <= buf.size()) {
                        if (decodeJpegImage(buf.data(), static_cast<int>(got), p.avatar) && p.avatar.valid()) {
                            p.avatarValid = true;
                        }
                    }
                }
                accountProfileClose(&prof);
            }
            profiles_.push_back(std::move(p));
        }
        LOG_INFO("platform: profiles loaded=%zu", profiles_.size());
        return profiles_;
    }

    std::string defaultProfileUid() override {
        if (!accOk_) return "";
        AccountUid uid {};
        if (R_SUCCEEDED(accountGetPreselectedUser(&uid)) && accountUidIsValid(&uid)) return hexAccountUid(uid);
        if (R_SUCCEEDED(accountGetLastOpenedUser(&uid)) && accountUidIsValid(&uid)) return hexAccountUid(uid);
        return "";
    }

    bool profileSelectionApplies() const override {
        // Library-applet mode asks qlaunch via SAMS 0x20 with an explicit account uid.
        // In Application (title override) mode launchGameAs uses the user-targeted
        // debug launch API, which was accepted (rc=0) on HOS 23.5, with a fallback.
        if (!hosversionAtLeast(11, 0, 0)) return false;
        const AppletType at = appletGetAppletType();
        return at == AppletType_LibraryApplet || at == AppletType_Application || at == AppletType_SystemApplication;
    }

    bool openGallery() override {
        const u64 t0 = armGetSystemTick();
        LOG_INFO("platform: openGallery begin");
        const Result rc = albumLaShowAllAlbumFiles();
        logWriteResult(R_SUCCEEDED(rc) ? LogLevel::Info : LogLevel::Warn, "platform: openGallery result", rc);
        LOG_INFO("platform: openGallery elapsed_ms=%llu",
                 static_cast<unsigned long long>(ticksToMs(armGetSystemTick() - t0)));
        return R_SUCCEEDED(rc);
    }

    bool openControllersMenu() override {
        LOG_INFO("platform: openControllersMenu begin");
        HidLaControllerSupportArg arg {};
        hidLaCreateControllerSupportArg(&arg);
        HidLaControllerSupportResultInfo result {};
        const Result rc = hidLaShowControllerSupport(&result, &arg);
        logWriteResult(R_SUCCEEDED(rc) ? LogLevel::Info : LogLevel::Warn, "platform: openControllersMenu result", rc);
        return R_SUCCEEDED(rc);
    }

    bool requestReboot() override {
        LOG_INFO("platform: requestReboot begin");
        const Result rc = appletRequestToReboot();
        logWriteResult(R_SUCCEEDED(rc) ? LogLevel::Info : LogLevel::Warn, "platform: requestReboot result", rc);
        return R_SUCCEEDED(rc);
    }

    bool requestShutdown() override {
        LOG_INFO("platform: requestShutdown begin");
        const Result rc = appletRequestToShutdown();
        logWriteResult(R_SUCCEEDED(rc) ? LogLevel::Info : LogLevel::Warn, "platform: requestShutdown result", rc);
        return R_SUCCEEDED(rc);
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

    void sgdbSearch(const std::string &apiKey, const std::string &title) override {
        SgdbJob job;
        job.request = 1;
        job.apiKey = apiKey;
        job.title = title;
        startSgdbJob(std::move(job), SgdbPhase::Searching, 0, 0, -1, 0);
    }

    void sgdbLoadAssets(const std::string &apiKey, uint64_t gameId, int kind) override {
        SgdbJob job;
        job.request = 2;
        job.apiKey = apiKey;
        job.gameId = gameId;
        job.kind = kind;
        startSgdbJob(std::move(job), SgdbPhase::LoadingAssets, gameId, kind, -1, 0);
    }

    void sgdbLoadPreview(int assetIndex) override {
        if (assetIndex < 0 || assetIndex >= static_cast<int>(sgdbSnap_.assets.size())) return;
        const SgdbAsset asset = sgdbSnap_.assets[static_cast<size_t>(assetIndex)];
        SgdbJob job;
        job.request = 3;
        job.kind = sgdbSnap_.kind;
        job.assetIndex = assetIndex;
        job.url = asset.thumb.empty() ? asset.url : asset.thumb;
        job.tmpPath = kCoverPreviewTmp;
        job.finalPath = kCoverPreviewPath;
        job.previewToken = ++sgdbPreviewToken_;
        startSgdbJob(std::move(job), SgdbPhase::LoadingPreview, 0, job.kind, assetIndex, job.previewToken);
    }

    void sgdbApply(const std::string &itemId, int assetIndex) override {
        if (assetIndex < 0 || assetIndex >= static_cast<int>(sgdbSnap_.assets.size())) return;
        const SgdbAsset asset = sgdbSnap_.assets[static_cast<size_t>(assetIndex)];
        const std::string finalPath = customCoverPathForItem(itemId);
        if (finalPath.empty()) return;
        SgdbJob job;
        job.request = 4;
        job.kind = sgdbSnap_.kind;
        job.assetIndex = assetIndex;
        job.itemId = itemId;
        job.url = asset.url;
        job.finalPath = finalPath;
        job.tmpPath = finalPath + ".tmp";
        startSgdbJob(std::move(job), SgdbPhase::Applying, 0, job.kind, assetIndex, 0);
    }

    SgdbSnapshot sgdbPoll() override {
        if (__atomic_load_n(&sgdbPublished_, __ATOMIC_ACQUIRE)) {
            sgdbSnap_ = sgdbPending_;
            __atomic_store_n(&sgdbPublished_, 0, __ATOMIC_RELEASE);
            if (sgdbThreadRunning_) {
                threadWaitForExit(&sgdbThread_);
                threadClose(&sgdbThread_);
                sgdbThreadRunning_ = false;
            }
        }
        return sgdbSnap_;
    }

    bool loadImageFile(const std::string &path, Image &out) override {
        FILE *f = std::fopen(path.c_str(), "rb");
        if (!f) return false;
        if (std::fseek(f, 0, SEEK_END) != 0) {
            std::fclose(f);
            return false;
        }
        const long sz = std::ftell(f);
        if (sz <= 0 || static_cast<size_t>(sz) > kMaxImageFileBytes) {
            std::fclose(f);
            return false;
        }
        std::fseek(f, 0, SEEK_SET);
        std::vector<unsigned char> bytes(static_cast<size_t>(sz));
        const size_t got = std::fread(bytes.data(), 1, bytes.size(), f);
        std::fclose(f);
        if (got != bytes.size()) return false;
        return decodeJpegImage(bytes.data(), static_cast<int>(bytes.size()), out);
    }

    std::vector<AlbumScreenshot> listAlbumScreenshots() override {
        struct Entry {
            AlbumScreenshot shot;
            long long mtime = 0;
        };
        std::vector<Entry> found;
        const char *roots[2] = {kAlbumRoot, kMediaDir};
        for (int ri = 0; ri < 2; ++ri) {
            const std::string root = roots[ri];
            size_t entries = 0, dirs = 0, files = 0, statFailed = 0, matched = 0;
            auto scanDir = [&](auto &self, const std::string &dir, int depth) -> void {
                DIR *d = opendir(dir.c_str());
                if (!d) {
                    LOG_WARN("platform: album opendir failed path=%s errno=%d", dir.c_str(), errno);
                    return;
                }
                while (struct dirent *ent = readdir(d)) {
                    const std::string name = ent->d_name;
                    if (name.empty() || name[0] == '.') continue;
                    ++entries;
                    const std::string full = dir + "/" + name;
                    struct stat st {};
                    if (stat(full.c_str(), &st) != 0) {
                        ++statFailed;
                        continue;
                    }
                    if (S_ISDIR(st.st_mode)) {
                        ++dirs;
                        if (depth < 3) self(self, full, depth + 1);
                    } else if (S_ISREG(st.st_mode)) {
                        ++files;
                        if (hasImageExtNoCase(name)) {
                            ++matched;
                            if (found.size() < 300) {
                                found.push_back(Entry{AlbumScreenshot{full, baseNameNoExt(name)},
                                                      static_cast<long long>(st.st_mtime)});
                            }
                        }
                    }
                }
                closedir(d);
            };
            scanDir(scanDir, root, 0);
            LOG_INFO("platform: album scan root=%s entries=%zu dirs=%zu files=%zu matched=%zu stat_fail=%zu",
                     root.c_str(), entries, dirs, files, matched, statFailed);
        }
        std::sort(found.begin(), found.end(), [](const Entry &a, const Entry &b) {
            if (a.mtime != b.mtime) return a.mtime > b.mtime;
            return a.shot.path > b.shot.path;
        });
        std::vector<AlbumScreenshot> out;
        out.reserve(found.size());
        for (Entry &e : found) out.push_back(std::move(e.shot));
        LOG_INFO("platform: album screenshots=%zu", out.size());
        return out;
    }

    std::vector<CustomFont> listCustomFonts() override {
        std::vector<CustomFont> out;
        DIR *d = opendir(kFontsDir);
        if (!d) return out;
        while (struct dirent *ent = readdir(d)) {
            const std::string name = ent->d_name;
            if (name.empty() || name[0] == '.') continue;
            const size_t dot = name.find_last_of('.');
            if (dot == std::string::npos) continue;
            std::string ext = name.substr(dot);
            for (char &c : ext) {
                if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
            }
            if (ext != ".ttf") continue;
            const std::string full = std::string(kFontsDir) + "/" + name;
            if (!pathIsFile(full)) continue;
            out.push_back(CustomFont{name, baseNameNoExt(name), full});
        }
        closedir(d);
        std::sort(out.begin(), out.end(), [](const CustomFont &a, const CustomFont &b) { return a.id < b.id; });
        LOG_INFO("platform: custom fonts=%zu", out.size());
        return out;
    }

    bool loadFontFile(const std::string &path, std::vector<uint8_t> &out) override {
        std::string data;
        if (!readWholeFile(path, data) || data.empty() || data.size() > 16u * 1024u * 1024u) return false;
        out.assign(data.begin(), data.end());
        return true;
    }

    bool loadAlbumScreenshot(const std::string &path, int maxWidth, Image &out) override {
        const int mw = std::clamp(maxWidth, 16, 960);
        struct stat st {};
        const bool haveStat = stat(path.c_str(), &st) == 0;
        if (mw <= 320 && haveStat) {
            const std::string cache = albumThumbCachePath(path, static_cast<long long>(st.st_mtime), mw);
            if (loadCachedRawImage(cache, mw, out)) return true;
        }
        FILE *f = std::fopen(path.c_str(), "rb");
        if (!f) return false;
        if (std::fseek(f, 0, SEEK_END) != 0) {
            std::fclose(f);
            return false;
        }
        const long sz = std::ftell(f);
        if (sz <= 0 || static_cast<size_t>(sz) > kMaxImageFileBytes) {
            std::fclose(f);
            return false;
        }
        std::fseek(f, 0, SEEK_SET);
        std::vector<unsigned char> bytes(static_cast<size_t>(sz));
        const size_t got = std::fread(bytes.data(), 1, bytes.size(), f);
        std::fclose(f);
        if (got != bytes.size()) return false;
        int w = 0, h = 0, ch = 0;
        unsigned char *px = stbi_load_from_memory(bytes.data(), static_cast<int>(bytes.size()), &w, &h, &ch, 4);
        if (!px) return false;
        if (w <= 0 || h <= 0 || w > 4096 || h > 4096) {
            stbi_image_free(px);
            return false;
        }
        const bool ok = resizeRgbaToWidth(px, w, h, mw, out);
        stbi_image_free(px);
        if (ok && mw <= 320 && haveStat) {
            const std::string cache = albumThumbCachePath(path, static_cast<long long>(st.st_mtime), mw);
            saveCachedRawImage(cache, out);
        }
        return ok;
    }

    void sgdbClearCover(const std::string &itemId) override {
        const std::string path = customCoverPathForItem(itemId);
        if (!path.empty()) remove(path.c_str());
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

    struct GameCacheEntry {
        std::string title, author, version;
        u64 size = 0;
        bool sizeKnown = false;
    };
    struct NroCacheEntry {
        u64 size = 0, mtime = 0;
        std::string title, author, version;
        bool hasIcon = false;
    };
    struct PendingDir {
        std::string path;
        int depth = 0;
    };
    struct NroFileEntry {
        std::string path;
        u64 size = 0, mtime = 0;
    };

    void loadGameCache() {
        if (gameCacheLoaded_) return;
        gameCacheLoaded_ = true;
        std::string data;
        if (!readWholeFile(kGamesCachePath, data)) return;
        size_t pos = 0;
        size_t lines = 0;
        while (pos < data.size() && lines < 4096) {
            size_t nl = data.find('\n', pos);
            if (nl == std::string::npos) nl = data.size();
            std::string line = data.substr(pos, nl - pos);
            if (!line.empty() && line.back() == '\r') line.pop_back();
            pos = nl + 1;
            ++lines;
            auto f = splitTabs(line);
            if (f.size() < 6 || f[0].size() != 16) continue;
            GameCacheEntry e;
            e.title = f[1];
            e.author = f[2];
            e.version = f[3];
            e.size = std::strtoull(f[4].c_str(), nullptr, 10);
            e.sizeKnown = f[5] == "1";
            gameCache_[f[0]] = std::move(e);
        }
        LOG_INFO("scanGames: cache loaded entries=%zu", gameCache_.size());
    }

    bool writeGameCache() {
        ensureCacheDirs();
        std::string out;
        out.reserve(gameCache_.size() * 96 + 32);
        for (const auto &kv : gameCache_) {
            out += kv.first;
            out += '\t';
            out += tsvClean(kv.second.title);
            out += '\t';
            out += tsvClean(kv.second.author);
            out += '\t';
            out += tsvClean(kv.second.version);
            out += '\t';
            out += std::to_string(kv.second.size);
            out += '\t';
            out += kv.second.sizeKnown ? "1" : "0";
            out += '\n';
        }
        if (!writeFileSynced(kGamesCacheTmp, out)) return false;
        remove(kGamesCachePath);
        return rename(kGamesCacheTmp, kGamesCachePath) == 0;
    }

    void loadNroCache() {
        if (nroCacheLoaded_) return;
        nroCacheLoaded_ = true;
        std::string data;
        if (!readWholeFile(kNroCachePath, data)) return;
        size_t pos = 0;
        size_t lines = 0;
        while (pos < data.size() && lines < 4096) {
            size_t nl = data.find('\n', pos);
            if (nl == std::string::npos) nl = data.size();
            std::string line = data.substr(pos, nl - pos);
            if (!line.empty() && line.back() == '\r') line.pop_back();
            pos = nl + 1;
            ++lines;
            auto f = splitTabs(line);
            if (f.size() < 7 || f[0].empty()) continue;
            NroCacheEntry e;
            e.size = std::strtoull(f[1].c_str(), nullptr, 10);
            e.mtime = std::strtoull(f[2].c_str(), nullptr, 10);
            e.title = f[3];
            e.author = f[4];
            e.version = f[5];
            e.hasIcon = f[6] == "1";
            nroCache_[f[0]] = std::move(e);
        }
        LOG_INFO("scanHomebrew: cache loaded entries=%zu", nroCache_.size());
    }

    bool writeNroCache() {
        ensureCacheDirs();
        std::string out;
        out.reserve(nroCache_.size() * 128 + 32);
        for (const auto &kv : nroCache_) {
            out += kv.first;
            out += '\t';
            out += std::to_string(kv.second.size);
            out += '\t';
            out += std::to_string(kv.second.mtime);
            out += '\t';
            out += tsvClean(kv.second.title);
            out += '\t';
            out += tsvClean(kv.second.author);
            out += '\t';
            out += tsvClean(kv.second.version);
            out += '\t';
            out += kv.second.hasIcon ? "1" : "0";
            out += '\n';
        }
        if (!writeFileSynced(kNroCacheTmp, out)) return false;
        remove(kNroCachePath);
        return rename(kNroCacheTmp, kNroCachePath) == 0;
    }

    bool loadNroFileList(std::vector<NroFileEntry> &out) {
        std::string data;
        if (!readWholeFile(kNroFilesCachePath, data)) return false;
        out.clear();
        size_t pos = 0;
        bool headerOk = false;
        while (pos < data.size() && out.size() < desknx::nro_scan::MaxFiles) {
            size_t nl = data.find('\n', pos);
            if (nl == std::string::npos) nl = data.size();
            std::string line = data.substr(pos, nl - pos);
            if (!line.empty() && line.back() == '\r') line.pop_back();
            pos = nl + 1;
            if (!headerOk) {
                headerOk = (line == "v1");
                if (!headerOk) return false;
                continue;
            }
            if (line.empty()) continue;
            auto f = splitTabs(line);
            if (f.size() < 3 || f[0].rfind("sdmc:/switch/", 0) != 0) continue;
            NroFileEntry e;
            e.path = f[0];
            e.size = std::strtoull(f[1].c_str(), nullptr, 10);
            e.mtime = std::strtoull(f[2].c_str(), nullptr, 10);
            out.push_back(std::move(e));
        }
        return headerOk;
    }

    bool writeNroFileList(const std::vector<NroFileEntry> &files) {
        ensureCacheDirs();
        std::string out = "v1\n";
        out.reserve(files.size() * 96 + 16);
        for (const NroFileEntry &f : files) {
            out += f.path;
            out += '\t';
            out += std::to_string(f.size);
            out += '\t';
            out += std::to_string(f.mtime);
            out += '\n';
        }
        if (!writeFileSynced(kNroFilesCacheTmp, out)) return false;
        remove(kNroFilesCachePath);
        return rename(kNroFilesCacheTmp, kNroFilesCachePath) == 0;
    }

    void closeNroDir() {
        if (nroCurDir_) {
            closedir(nroCurDir_);
            nroCurDir_ = nullptr;
        }
    }

    std::unordered_map<std::string, GameCacheEntry> gameCache_;
    bool gameCacheLoaded_ = false;
    bool gameCacheDirty_ = false;
    bool gameForce_ = false;
    std::vector<u64> gameIds_;
    size_t gameIdx_ = 0;
    size_t gameFailures_ = 0;
    size_t gameCacheHits_ = 0;
    u64 gameTicksStart_ = 0, gameTicksCtl_ = 0, gameTicksOcc_ = 0;
    std::unique_ptr<NsApplicationControlData> gameCtl_;

    std::unordered_map<std::string, NroCacheEntry> nroCache_;
    bool nroCacheLoaded_ = false;
    bool nroCacheDirty_ = false;
    bool nroScanForce_ = false;
    bool nroPhaseFiles_ = false;
    DIR *nroCurDir_ = nullptr;
    std::string nroCurPath_;
    int nroCurDepth_ = 0;
    std::vector<PendingDir> nroPendingDirs_;
    std::vector<NroFileEntry> nroPendingFiles_;
    size_t nroDirPos_ = 0;
    size_t nroOutCount_ = 0;
    desknx::nro_scan::Report nroReport_;
    u64 nroTicksStart_ = 0;

    struct SgdbJob {
        int request = 0;
        int kind = 0;
        int assetIndex = -1;
        int previewToken = 0;
        uint64_t revision = 0;
        uint64_t gameId = 0;
        std::string apiKey;
        std::string title;
        std::string itemId;
        std::string url;
        std::string tmpPath;
        std::string finalPath;
    };

    bool ensureSgdbNetwork() {
        if (!sgdbSocketInited_) {
            const Result rc = socketInitializeDefault();
            logWriteResult(R_SUCCEEDED(rc) ? LogLevel::Info : LogLevel::Warn, "platform: socketInitializeDefault", rc);
            if (R_SUCCEEDED(rc)) sgdbSocketInited_ = true;
        }
        if (sgdbSocketInited_ && !sgdbCurlInited_) {
            if (curl_global_init(CURL_GLOBAL_DEFAULT) == CURLE_OK) sgdbCurlInited_ = true;
        }
        return sgdbSocketInited_ && sgdbCurlInited_;
    }

    static std::string sgdbErrorText(const std::string &raw) {
        if (raw.find("API key rejected") != std::string::npos) return languageStaticRu() ? "SteamGridDB отклонил API-ключ" : "SteamGridDB rejected the API key";
        if (raw.find("response too large") != std::string::npos) return languageStaticRu() ? "Ответ SteamGridDB слишком большой" : "SteamGridDB response is too large";
        if (raw.find("cancelled") != std::string::npos) return languageStaticRu() ? "Запрос отменён" : "Request cancelled";
        if (raw.find("HTTP ") != std::string::npos) return raw;
        return raw;
    }

    static bool languageStaticRu() {
        // Worker errors are stored in the snapshot; the UI localizes common phrases.
        return true;
    }

    bool startSgdbJob(SgdbJob job, SgdbPhase phase, uint64_t gameId, int kind, int assetIndex, int previewToken) {
        if (sgdbThreadRunning_) {
            if (__atomic_load_n(&sgdbPublished_, __ATOMIC_ACQUIRE)) {
                const SgdbSnapshot tmp = sgdbPoll();
                (void)tmp;
            } else {
                SgdbSnapshot e;
                e.phase = SgdbPhase::Error;
                e.request = job.request;
                e.error = sgdbErrorText("SteamGridDB: previous request is still running");
                e.revision = ++sgdbRevision_;
                sgdbSnap_ = std::move(e);
                return false;
            }
        }
        SgdbSnapshot st;
        st.phase = phase;
        st.request = job.request;
        st.kind = kind;
        st.assetIndex = assetIndex;
        st.previewToken = previewToken;
        st.matches = sgdbSnap_.matches;
        st.assets = sgdbSnap_.assets;
        st.previewPath = sgdbSnap_.previewPath;
        st.revision = ++sgdbRevision_;
        if (job.request == 1) {
            st.matches.clear();
            st.assets.clear();
        } else if (job.request == 2) {
            st.assets.clear();
        }
        sgdbSnap_ = std::move(st);
        if (!ensureSgdbNetwork()) {
            sgdbSnap_.phase = SgdbPhase::Error;
            sgdbSnap_.error = tr("Сеть недоступна", "Network unavailable");
            return false;
        }
        job.revision = sgdbSnap_.revision;
        sgdbJob_ = std::move(job);
        Result rc = threadCreate(&sgdbThread_, &SwitchPlatform::sgdbThreadEntry, this, gSgdbThreadStack,
                                 sizeof(gSgdbThreadStack), 0x30, -2);
        if (R_SUCCEEDED(rc)) rc = threadStart(&sgdbThread_);
        if (R_FAILED(rc)) {
            sgdbSnap_.phase = SgdbPhase::Error;
            sgdbSnap_.error = tr("Не удалось запустить сетевой поток", "Could not start network worker");
            logWriteResult(LogLevel::Warn, "platform: sgdb thread start failed", rc);
            return false;
        }
        sgdbThreadRunning_ = true;
        LOG_INFO("platform: sgdb worker started request=%d", job.request);
        return true;
    }

    static void sgdbThreadEntry(void *arg) { static_cast<SwitchPlatform *>(arg)->runSgdbJob(); }

    static bool isSupportedSgdbImage(const SgdbAsset &asset) {
        std::string m = asset.mime;
        for (char &c : m) {
            if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        }
        if (m == "image/png" || m == "image/jpeg" || m == "image/jpg") return true;
        if (!m.empty()) return false;
        std::string u = asset.url;
        size_t q = u.find('?');
        if (q != std::string::npos) u.resize(q);
        for (char &c : u) {
            if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        }
        return (u.size() >= 4 && (u.compare(u.size() - 4, 4, ".png") == 0 || u.compare(u.size() - 4, 4, ".jpg") == 0)) ||
               (u.size() >= 5 && u.compare(u.size() - 5, 5, ".jpeg") == 0);
    }

    static bool fileLooksLikeImage(const std::string &path) {
        FILE *f = std::fopen(path.c_str(), "rb");
        if (!f) return false;
        unsigned char h[8] {};
        const size_t got = std::fread(h, 1, sizeof(h), f);
        std::fclose(f);
        const bool png = got >= 8 && h[0] == 0x89 && h[1] == 'P' && h[2] == 'N' && h[3] == 'G' && h[4] == 0x0D &&
                         h[5] == 0x0A && h[6] == 0x1A && h[7] == 0x0A;
        const bool jpeg = got >= 3 && h[0] == 0xFF && h[1] == 0xD8 && h[2] == 0xFF;
        return png || jpeg;
    }

    void runSgdbJob() {
        SgdbSnapshot res;
        res.request = sgdbJob_.request;
        res.kind = sgdbJob_.kind;
        res.assetIndex = sgdbJob_.assetIndex;
        res.previewToken = sgdbJob_.previewToken;
        res.revision = sgdbJob_.revision;
        res.matches = sgdbSnap_.matches;
        res.assets = sgdbSnap_.assets;
        res.previewPath = sgdbSnap_.previewPath;
        std::string err;
        if (sgdbJob_.request == 1) {
            std::vector<desknx::steamgriddb::GameResult> games;
            if (desknx::steamgriddb::searchGames(sgdbJob_.apiKey, sgdbJob_.title, games, err)) {
                for (const auto &g : games) {
                    SgdbMatch m;
                    m.id = g.id;
                    m.name = g.name;
                    m.matchScore = g.matchScore;
                    res.matches.push_back(std::move(m));
                }
                res.assets.clear();
                res.phase = SgdbPhase::MatchesReady;
                LOG_INFO("sgdb: search done results=%zu", res.matches.size());
            } else {
                res.phase = SgdbPhase::Error;
                res.error = sgdbErrorText(err);
            }
        } else if (sgdbJob_.request == 2) {
            std::vector<desknx::steamgriddb::ArtworkAsset> assets;
            const auto kind = sgdbJob_.kind == 1 ? desknx::steamgriddb::ArtworkKind::Hero
                                                 : desknx::steamgriddb::ArtworkKind::Grid;
            if (desknx::steamgriddb::fetchAssets(sgdbJob_.apiKey, sgdbJob_.gameId, kind, assets, err)) {
                res.assets.clear();
                for (const auto &a : assets) {
                    SgdbAsset out;
                    out.id = a.id;
                    out.url = a.url;
                    out.thumb = a.thumb;
                    out.mime = a.mime;
                    out.width = a.width;
                    out.height = a.height;
                    out.score = a.score;
                    if (!isSupportedSgdbImage(out)) continue;
                    res.assets.push_back(std::move(out));
                }
                res.phase = SgdbPhase::AssetsReady;
                LOG_INFO("sgdb: assets kind=%d count=%zu", sgdbJob_.kind, res.assets.size());
            } else {
                res.phase = SgdbPhase::Error;
                res.error = sgdbErrorText(err);
            }
        } else if (sgdbJob_.request == 3) {
            ensureCacheDirs();
            remove(sgdbJob_.tmpPath.c_str());
            if (desknx::steamgriddb::downloadImage(sgdbJob_.url, sgdbJob_.tmpPath, err)) {
                remove(sgdbJob_.finalPath.c_str());
                if (rename(sgdbJob_.tmpPath.c_str(), sgdbJob_.finalPath.c_str()) == 0) {
                    res.previewPath = sgdbJob_.finalPath;
                    res.phase = SgdbPhase::PreviewReady;
                } else {
                    remove(sgdbJob_.tmpPath.c_str());
                    res.phase = SgdbPhase::Error;
                    res.error = err.empty() ? "Cannot save preview" : err;
                }
            } else {
                res.phase = SgdbPhase::Error;
                res.error = sgdbErrorText(err);
            }
        } else if (sgdbJob_.request == 4) {
            ensureCacheDirs();
            remove(sgdbJob_.tmpPath.c_str());
            if (desknx::steamgriddb::downloadImage(sgdbJob_.url, sgdbJob_.tmpPath, err) &&
                fileLooksLikeImage(sgdbJob_.tmpPath)) {
                remove(sgdbJob_.finalPath.c_str());
                if (rename(sgdbJob_.tmpPath.c_str(), sgdbJob_.finalPath.c_str()) == 0) {
                    res.phase = SgdbPhase::Applied;
                    LOG_INFO("sgdb: cover applied %s", sgdbJob_.itemId.c_str());
                } else {
                    remove(sgdbJob_.tmpPath.c_str());
                    res.phase = SgdbPhase::Error;
                    res.error = tr("Не удалось сохранить обложку", "Could not save the cover");
                }
            } else {
                remove(sgdbJob_.tmpPath.c_str());
                res.phase = SgdbPhase::Error;
                res.error = err.empty() ? tr("Файл не является PNG/JPEG", "File is not PNG/JPEG") : sgdbErrorText(err);
            }
        } else {
            res.phase = SgdbPhase::Error;
            res.error = "Invalid SteamGridDB request";
        }
        if (res.phase == SgdbPhase::Error) {
            LOG_WARN("sgdb: request=%d failed: %s", res.request, res.error.c_str());
        } else if (res.request == 3) {
            LOG_INFO("sgdb: preview ready token=%d", res.previewToken);
        }
        sgdbPending_ = std::move(res);
        __atomic_store_n(&sgdbPublished_, 1, __ATOMIC_RELEASE);
    }

    SgdbJob sgdbJob_;
    SgdbSnapshot sgdbPending_;
    SgdbSnapshot sgdbSnap_;
    Thread sgdbThread_ {};
    bool sgdbThreadRunning_ = false;
    bool sgdbSocketInited_ = false;
    bool sgdbCurlInited_ = false;
    int sgdbPublished_ = 0;
    int sgdbPreviewToken_ = 0;
    uint64_t sgdbRevision_ = 0;

    std::vector<ConsoleProfile> profiles_;
    bool profilesLoaded_ = false;
};

} // namespace

std::unique_ptr<Platform> createPlatform() { return std::unique_ptr<Platform>(new SwitchPlatform()); }
