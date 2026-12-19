// DeskNX platform backend for Nintendo Switch (devkitPro / libnx).
//
// Real services only: ns for installed applications, romfs for bundled fonts,
// hid/pad/touch for input, psm/nifm/setsys/time for system tiles, swkbd for
// text entry, envSetNextLoad for NRO chain-loading and applet/SAMS launch
// requests for installed titles. Every optional sensor fails into an honest
// "unknown" state instead of inventing values.

#include "platform.h"
#include "cache_policy.h"
#include "log.h"
#include "model.h"
#include "qlaunch_assets.h"
#include "stock_applet_args.h"
#include "album_guard.h"
#include "switch_cache_codec.h"
#include "album_util.h"
#include "update_util.h"
#include "github_updater.h"
#include "version.h"
#include "../include/desknx/NroScanner.hpp"
#include "../include/desknx/SteamGridDbClient.hpp"

#include "../vendor/stb_image.h"

#include <switch.h>
#include <switch/applets/album_la.h>
#include <switch/applets/friends_la.h>
#include <switch/applets/hid_la.h>
#include <switch/applets/libapplet.h>
#include <switch/applets/mii_la.h>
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

#ifdef DESKNX_QLAUNCH
size_t desknxHomeHeapBytes();
#endif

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
constexpr const char *kHbmenuPath = "sdmc:/hbmenu.nro";
constexpr const char *kHbmenuTmp = "sdmc:/hbmenu.nro.tmp";
constexpr const char *kHbmenuBackup = "sdmc:/hbmenu.nro.bak";
constexpr const char *kHbmenuBackupTmp = "sdmc:/hbmenu.nro.bak.tmp";

// DeskNX HOME-menu (qlaunch) package paths.
constexpr const char *kAtmosContentsDir = "sdmc:/atmosphere/contents";
constexpr const char *kQlaunchTargetDir = "sdmc:/atmosphere/contents/0100000000001000";
constexpr const char *kQlaunchTargetNsp = "sdmc:/atmosphere/contents/0100000000001000/exefs.nsp";
constexpr const char *kQlaunchBackupDir = "sdmc:/atmosphere/contents/0100000000001000.desknx-backup";
constexpr const char *kQlDataDir = "sdmc:/switch/DeskNX/qlaunch";
constexpr const char *kQlRomfsDir = "sdmc:/switch/DeskNX/qlaunch/romfs";
constexpr const char *kQlFontsDir = "sdmc:/switch/DeskNX/qlaunch/romfs/fonts";
constexpr const char *kQlHblDir = "sdmc:/switch/DeskNX/qlaunch/hbl-applet";
constexpr const char *kQlNextPath = "sdmc:/switch/DeskNX/qlaunch_next.txt";
constexpr const char *kQlChainPidPath = "sdmc:/switch/DeskNX/qlaunch_chain.pid";
constexpr const char *kQlFlagPath = "sdmc:/switch/DeskNX/qlaunch.installed";
constexpr const char *kPhotoViewerRoot = "sdmc:/atmosphere/contents/010000000000100D";
constexpr const char *kPhotoViewerExefs = "sdmc:/atmosphere/contents/010000000000100D/exefs";
constexpr const char *kHblNspPath = "sdmc:/atmosphere/hbl.nsp";
constexpr const char *kNroSourceCandidates[] = {"sdmc:/switch/de/desknx.nro", "sdmc:/switch/desknx.nro"};
constexpr const char *kQlaunchSourceCandidates[] = {"sdmc:/switch/de/desknx_qlaunch.nsp",
                                                     "sdmc:/switch/desknx_qlaunch.nsp",
                                                     "sdmc:/switch/DeskNX/desknx_qlaunch.nsp"};
constexpr const char *kFontFilesQl[] = {"fonts/Inter-Regular.ttf", "fonts/Inter-Medium.ttf",
                                        "fonts/Inter-SemiBold.ttf", "fonts/Inter-Bold.ttf"};
// GitHub updater temporal files (removed after install or on cancel).
constexpr const char *kUpdateTempDir = "sdmc:/switch/DeskNX/cache/update";
constexpr const char *kUpdateTempNro = "sdmc:/switch/DeskNX/cache/update/desknx.nro.tmp";
constexpr const char *kUpdateTempNsp = "sdmc:/switch/DeskNX/cache/update/desknx_qlaunch.nsp.tmp";
constexpr const char *kUpdateNroTarget = "sdmc:/switch/de/desknx.nro";
constexpr const char *kUpdateNspTarget = "sdmc:/switch/de/desknx_qlaunch.nsp";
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

bool ensureDirTree(const std::string &path) {
    if (path.empty()) return false;
    if (pathIsDirectory(path)) return true;
    std::string cur;
    size_t i = 0;
    if (path.rfind("sdmc:/", 0) == 0) {
        cur = "sdmc:/";
        i = 6;
    }
    for (; i <= path.size(); ++i) {
        if (i == path.size() || path[i] == '/') {
            if (!cur.empty() && cur != "sdmc:/" && !pathIsDirectory(cur)) mkdir(cur.c_str(), 0777);
            if (i < path.size()) cur += '/';
        } else {
            cur += path[i];
        }
    }
    return pathIsDirectory(path);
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

// Remove leftovers from interrupted cache/temp writes. Config itself is handled
// atomically by saveConfigFile, so only abandoned temp artefacts are touched.
void cleanupStaleTempFiles() {
    size_t removed = 0;
    auto wipe = [&](const std::string &dir) {
        DIR *d = opendir(dir.c_str());
        if (!d) return;
        while (struct dirent *ent = readdir(d)) {
            const std::string name = ent->d_name;
            if (name.size() > 4 && name.compare(name.size() - 4, 4, ".tmp") == 0) {
                if (remove((dir + "/" + name).c_str()) == 0) ++removed;
            }
        }
        closedir(d);
    };
    wipe(kCacheDir);
    wipe(kCacheIconsDir);
    wipe(kCacheWallpapersDir);
    wipe(kCoversDir);
    wipe(kUpdateTempDir);
    if (removed) LOG_INFO("platform: removed stale tmp files=%zu", removed);
}

// Automatic cache quotas: evict oldest cached icons / wallpaper thumbnails over
// their byte budgets and drop transient SteamGridDB preview images at startup.
// User-applied covers (covers/<titleid>.img) are never touched here.
void pruneCaches() {
    auto trimDir = [](const std::string &dir, uint64_t maxBytes, const char *label) {
        DIR *d = opendir(dir.c_str());
        if (!d) return;
        std::vector<desknx::CacheFileInfo> files;
        files.reserve(64);
        while (struct dirent *ent = readdir(d)) {
            const std::string name = ent->d_name;
            if (name.empty() || name[0] == '.') continue;
            const std::string full = dir + "/" + name;
            struct stat st {};
            if (stat(full.c_str(), &st) != 0 || !S_ISREG(st.st_mode) || st.st_size <= 0) continue;
            files.push_back(desknx::CacheFileInfo{name, static_cast<uint64_t>(st.st_size),
                                                  static_cast<int64_t>(st.st_mtime)});
        }
        closedir(d);
        const std::vector<std::string> evict = desknx::cacheFilesToEvict(std::move(files), maxBytes);
        size_t removed = 0;
        uint64_t freed = 0;
        for (const std::string &name : evict) {
            const std::string full = dir + "/" + name;
            struct stat st {};
            const bool haveStat = stat(full.c_str(), &st) == 0;
            const uint64_t sz = haveStat && st.st_size > 0 ? static_cast<uint64_t>(st.st_size) : 0;
            if (remove(full.c_str()) == 0) {
                ++removed;
                freed += sz;
            }
        }
        if (removed) {
            LOG_INFO("platform: cache trimmed category=%s removed=%zu freed=%llu bytes quota=%llu", label, removed,
                     static_cast<unsigned long long>(freed), static_cast<unsigned long long>(maxBytes));
        }
    };
    trimDir(kCacheIconsDir, 24ull * 1024ull * 1024ull, "icons");
    trimDir(kCacheWallpapersDir, 16ull * 1024ull * 1024ull, "wallpapers");

    // SteamGridDB previews are always regenerated on demand; keeping them only
    // wastes space in covers/.
    DIR *d = opendir(kCoversDir);
    if (d) {
        size_t removed = 0;
        uint64_t freed = 0;
        while (struct dirent *ent = readdir(d)) {
            const std::string name = ent->d_name;
            if (name.rfind("_preview_", 0) != 0) continue;
            const std::string full = std::string(kCoversDir) + "/" + name;
            struct stat st {};
            const bool haveStat = stat(full.c_str(), &st) == 0;
            if (haveStat && !S_ISREG(st.st_mode)) continue;
            const uint64_t sz = haveStat && st.st_size > 0 ? static_cast<uint64_t>(st.st_size) : 0;
            if (remove(full.c_str()) == 0) {
                ++removed;
                freed += sz;
            }
        }
        closedir(d);
        if (removed) {
            LOG_INFO("platform: cache trimmed category=previews removed=%zu freed=%llu bytes", removed,
                     static_cast<unsigned long long>(freed));
        }
    }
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
    const std::string tmp = filePath + ".tmp";
    FILE *f = std::fopen(tmp.c_str(), "wb");
    if (!f) return false;
    bool ok = std::fwrite(data, 1, len, f) == len;
    if (ok) ok = std::fflush(f) == 0;
    if (std::fclose(f) != 0) ok = false;
    if (!ok) {
        remove(tmp.c_str());
        return false;
    }
    remove(filePath.c_str());
    if (rename(tmp.c_str(), filePath.c_str()) != 0) {
        remove(tmp.c_str());
        return false;
    }
    return true;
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

// Streaming 64 KiB copy used for the Homebrew Menu integration (the NRO is a
// few MiB, so avoid holding both copies in RAM). Writes tmp, fsyncs, then
// replaces dest; returns false on any short read/write or empty source.
bool copyFileAtomic(const std::string &from, const std::string &tmp, const std::string &dest, uint64_t *bytesOut) {
    if (bytesOut) *bytesOut = 0;
    FILE *in = std::fopen(from.c_str(), "rb");
    if (!in) return false;
    FILE *out = std::fopen(tmp.c_str(), "wb");
    if (!out) {
        std::fclose(in);
        return false;
    }
    unsigned char buf[65536];
    uint64_t total = 0;
    bool ok = true;
    for (;;) {
        const size_t got = std::fread(buf, 1, sizeof(buf), in);
        if (got > 0) {
            if (std::fwrite(buf, 1, got, out) != got) {
                ok = false;
                break;
            }
            total += got;
        }
        if (got < sizeof(buf)) {
            if (std::ferror(in)) ok = false;
            break;
        }
    }
    std::fclose(in);
    if (ok) ok = std::fflush(out) == 0;
    if (ok) {
        const int fd = fileno(out);
        if (fd >= 0) fsync(fd);
    }
    if (std::fclose(out) != 0) ok = false;
    if (!ok || total == 0) {
        remove(tmp.c_str());
        return false;
    }
    if (rename(tmp.c_str(), dest.c_str()) != 0) {
        // FAT-backed SD may refuse overwriting rename; fall back to remove+rename.
        remove(dest.c_str());
        if (rename(tmp.c_str(), dest.c_str()) != 0) {
            remove(tmp.c_str());
            return false;
        }
    }
    if (bytesOut) *bytesOut = total;
    return true;
}

bool hashFileFnv(const std::string &path, uint64_t &sizeOut, uint64_t &hashOut) {
    sizeOut = 0;
    hashOut = 0;
    FILE *f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    uint64_t h = 1469598103934665603ull;
    uint64_t total = 0;
    unsigned char buf[65536];
    for (;;) {
        const size_t got = std::fread(buf, 1, sizeof(buf), f);
        if (got > 0) {
            total += got;
            if (total > 128ull * 1024ull * 1024ull) {
                std::fclose(f);
                return false;
            }
            for (size_t i = 0; i < got; ++i) {
                h ^= buf[i];
                h *= 1099511628211ull;
            }
        }
        if (got < sizeof(buf)) {
            if (std::ferror(f)) {
                std::fclose(f);
                return false;
            }
            break;
        }
    }
    std::fclose(f);
    sizeOut = total;
    hashOut = h;
    return true;
}

void secureZero(void *ptr, size_t len) {
    volatile uint8_t *p = static_cast<volatile uint8_t *>(ptr);
    while (len-- > 0) *p++ = 0;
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
    // Check header dimensions before stb allocates the decoded RGBA buffer.
    int iw = 0, ih = 0, ic = 0;
    if (!stbi_info_from_memory(data, len, &iw, &ih, &ic)) return false;
    if (!desknx::img::dimensionsAllowed(iw, ih, 2048, 4ull * 1024ull * 1024ull)) return false;
    int w = 0, h = 0, channels = 0;
    unsigned char *px = stbi_load_from_memory(data, len, &w, &h, &channels, 4);
    if (!px) return false;
    if (!desknx::img::dimensionsAllowed(w, h, 2048, 4ull * 1024ull * 1024ull)) {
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

// Best-effort identification of an existing /hbmenu.nro for the menu integration:
// a DeskNX build carries NACP title "DeskNX". A stock hbmenu or unrelated NRO
// returns false, so it is preserved as hbmenu.nro.bak before being replaced.
bool nroLooksLikeDeskNx(const std::string &path) {
    struct stat st {};
    if (stat(path.c_str(), &st) != 0 || !S_ISREG(st.st_mode) || st.st_size <= 0) return false;
    NroMeta meta;
    readNroMeta(path, static_cast<u64>(st.st_size), "en", meta);
    return lowerCopy(trimCopy(meta.title)) == "desknx";
}

const char *pickMsg(bool ru, const char *ruText, const char *enText) { return ru ? ruText : enText; }

bool readSmallText(const std::string &path, std::string &out, size_t maxBytes = 1024) {
    out.clear();
    FILE *f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    char buf[512];
    while (out.size() < maxBytes) {
        const size_t got = std::fread(buf, 1, std::min(sizeof(buf), maxBytes - out.size()), f);
        if (got == 0) break;
        out.append(buf, got);
    }
    std::fclose(f);
    while (!out.empty() && (out.back() == '\n' || out.back() == '\r' || out.back() == ' ')) out.pop_back();
    return true;
}

bool writeTextAtomic(const std::string &path, const std::string &data) {
    const std::string tmp = path + ".tmp";
    if (!writeFileSynced(tmp, data)) return false;
    if (rename(tmp.c_str(), path.c_str()) == 0) return true;
    remove(path.c_str());
    if (rename(tmp.c_str(), path.c_str()) == 0) return true;
    remove(tmp.c_str());
    return false;
}

bool fileContentEquals(const std::string &a, const std::string &b) {
    uint64_t sa = 0, ha = 0, sb = 0, hb = 0;
    if (!hashFileFnv(a, sa, ha) || !hashFileFnv(b, sb, hb)) return false;
    return sa == sb && ha == hb;
}

bool findNroSource(std::string &path) {
    for (const char *cand : kNroSourceCandidates) {
        if (pathIsFile(cand)) {
            struct stat st {};
            if (stat(cand, &st) == 0 && st.st_size > 1000) {
                path = cand;
                return true;
            }
        }
    }
    path.clear();
    return false;
}

bool validateNspHeaderFile(const std::string &path) {
    std::string err;
    return desknx::update::validateNspFile(path, desknx::update::MaxNspBytes, err);
}

bool findQlaunchSource(std::string &path) {
    for (const char *cand : kQlaunchSourceCandidates) {
        if (validateNspHeaderFile(cand)) {
            path = cand;
            return true;
        }
    }
    path.clear();
    return false;
}

void removeDirTree(const std::string &dir, int depth = 0) {
    if (depth > 6) return;
    DIR *d = opendir(dir.c_str());
    if (!d) return;
    while (struct dirent *ent = readdir(d)) {
        const std::string name = ent->d_name;
        if (name.empty() || name == "." || name == "..") continue;
        const std::string full = dir + "/" + name;
        struct stat st {};
        if (stat(full.c_str(), &st) == 0 && S_ISDIR(st.st_mode)) removeDirTree(full, depth + 1);
        else remove(full.c_str());
    }
    closedir(d);
    rmdir(dir.c_str());
}

// ---- DeskNX HOME-menu (qlaunch) package helpers ----

[[maybe_unused]] bool loadRawFileBytes(const std::string &full, std::vector<uint8_t> &out) {
    FILE *f = std::fopen(full.c_str(), "rb");
    if (!f) return false;
    if (std::fseek(f, 0, SEEK_END) != 0) {
        std::fclose(f);
        return false;
    }
    const long sz = std::ftell(f);
    if (sz <= 0 || sz > 16 * 1024 * 1024) {
        std::fclose(f);
        return false;
    }
    std::fseek(f, 0, SEEK_SET);
    out.assign(static_cast<size_t>(sz), 0);
    const size_t got = std::fread(out.data(), 1, out.size(), f);
    std::fclose(f);
    if (got != out.size()) {
        out.clear();
        return false;
    }
    return true;
}

bool prepareQlFonts(bool ru, std::string &error) {
    for (const char *rel : kFontFilesQl) {
        const std::string dst = std::string(kQlRomfsDir) + "/" + rel;
        if (pathIsFile(dst)) {
            struct stat st {};
            if (stat(dst.c_str(), &st) == 0 && st.st_size > 4096) continue;
        }
#ifdef DESKNX_QLAUNCH
        error = pickMsg(ru, "Не найдены шрифты HOME-меню в sdmc:/switch/DeskNX/qlaunch/romfs.",
                        "HOME menu fonts are missing in sdmc:/switch/DeskNX/qlaunch/romfs.");
        return false;
#else
        std::vector<uint8_t> bytes;
        if (!loadRawFileBytes(std::string("romfs:/") + rel, bytes)) {
            error = pickMsg(ru, "Не удалось прочитать встроенные шрифты DeskNX.",
                            "Could not read the bundled DeskNX fonts.");
            return false;
        }
        const size_t slash = dst.find_last_of('/');
        if (slash == std::string::npos || !ensureDirTree(dst.substr(0, slash))) {
            error = pickMsg(ru, "Не удалось создать папку шрифтов HOME-меню на SD-карте.",
                            "Could not create the HOME menu font folder on the SD card.");
            return false;
        }
        if (!writeTextAtomic(dst, std::string(reinterpret_cast<const char *>(bytes.data()), bytes.size()))) {
            error = pickMsg(ru, "Не удалось записать шрифты HOME-меню на SD-карту.",
                            "Could not write the HOME menu fonts to the SD card.");
            return false;
        }
#endif
    }
    return true;
}

bool prepareQlHblAssets(bool ru, std::string &error) {
    const std::string mainPath = std::string(kQlHblDir) + "/main";
    const std::string npdmPath = std::string(kQlHblDir) + "/main.npdm";
    auto validPair = [&]() {
        if (!pathIsFile(mainPath) || !pathIsFile(npdmPath)) return false;
        std::string mainHead, npdmHead;
        if (!readSmallText(mainPath, mainHead, 4) || mainHead.size() < 4) return false;
        if (!readSmallText(npdmPath, npdmHead, 4) || npdmHead.size() < 4) return false;
        return std::memcmp(mainHead.data(), "NSO0", 4) == 0 && std::memcmp(npdmHead.data(), "META", 4) == 0;
    };
    if (validPair()) return true;
    std::string hbl;
    if (!readWholeFile(kHblNspPath, hbl) || hbl.empty()) {
        error = pickMsg(ru, "Не найден sdmc:/atmosphere/hbl.nsp (нужен hbloader Atmosphère для Homebrew).",
                        "sdmc:/atmosphere/hbl.nsp was not found (Atmosphère hbloader is required for Homebrew).");
        LOG_WARN("qlaunch: hbl.nsp missing");
        return false;
    }
    std::string mainData, npdmData, parseErr;
    if (!desknx::qlaunch::prepareHblApplet(hbl, mainData, npdmData, parseErr)) {
        LOG_WARN("qlaunch: hbl.nsp unpack failed: %s", parseErr.c_str());
        error = pickMsg(ru, "Не удалось подготовить hbloader из sdmc:/atmosphere/hbl.nsp.",
                        "Could not prepare hbloader from sdmc:/atmosphere/hbl.nsp.");
        return false;
    }
    if (!ensureDirTree(kQlHblDir)) {
        error = pickMsg(ru, "Не удалось создать папку sdmc:/switch/DeskNX/qlaunch/hbl-applet.",
                        "Could not create sdmc:/switch/DeskNX/qlaunch/hbl-applet.");
        return false;
    }
    if (!writeTextAtomic(mainPath, mainData) || !writeTextAtomic(npdmPath, npdmData)) {
        error = pickMsg(ru, "Не удалось записать hbloader в папку DeskNX.",
                        "Could not write hbloader into the DeskNX folder.");
        return false;
    }
    LOG_INFO("qlaunch: hbl-applet prepared main=%zu npdm=%zu", mainData.size(), npdmData.size());
    return true;
}

bool prepareQlHbmenuLoader(bool ru, std::string &error) {
    std::string src;
    if (!findNroSource(src)) {
        error = pickMsg(ru, "Не найден desknx.nro в sdmc:/switch/de/ (он нужен как hbmenu.nro для запуска Homebrew).",
                        "desknx.nro was not found in sdmc:/switch/de/ (needed as hbmenu.nro to launch Homebrew).");
        return false;
    }
    if (pathIsFile(kHbmenuPath)) {
        if (fileContentEquals(kHbmenuPath, src)) return true;
        const bool targetIsDeskNx = nroLooksLikeDeskNx(kHbmenuPath);
        if (!targetIsDeskNx && !pathIsFile(kHbmenuBackup)) {
            uint64_t bytes = 0;
            if (!copyFileAtomic(kHbmenuPath, kHbmenuBackupTmp, kHbmenuBackup, &bytes)) {
                error = pickMsg(ru, "Не удалось сохранить прежний hbmenu в hbmenu.nro.bak.",
                                "Could not back up the previous hbmenu as hbmenu.nro.bak.");
                return false;
            }
            LOG_INFO("qlaunch: hbmenu backup created bytes=%llu", static_cast<unsigned long long>(bytes));
        }
    }
    uint64_t bytes = 0;
    if (!copyFileAtomic(src, kHbmenuTmp, kHbmenuPath, &bytes) || !fileContentEquals(kHbmenuPath, src)) {
        error = pickMsg(ru, "Не удалось записать DeskNX в sdmc:/hbmenu.nro.",
                        "Could not write DeskNX to sdmc:/hbmenu.nro.");
        return false;
    }
    LOG_INFO("qlaunch: hbmenu loader installed src=%s bytes=%llu", src.c_str(),
             static_cast<unsigned long long>(bytes));
    return true;
}

void removeQlPhotoViewerOverride();

bool photoViewerOverrideOursOrAbsent() {
    const std::string mainPath = std::string(kPhotoViewerExefs) + "/main";
    const std::string npdmPath = std::string(kPhotoViewerExefs) + "/main.npdm";
    if (!pathIsFile(mainPath) && !pathIsFile(npdmPath)) return true;
    const std::string ourMain = std::string(kQlHblDir) + "/main";
    const std::string ourNpdm = std::string(kQlHblDir) + "/main.npdm";
    return pathIsFile(mainPath) && pathIsFile(npdmPath) && pathIsFile(ourMain) && pathIsFile(ourNpdm) &&
           fileContentEquals(mainPath, ourMain) && fileContentEquals(npdmPath, ourNpdm);
}

[[maybe_unused]] bool installPhotoViewerOverride(bool ru, std::string &error) {
    const std::string ourMain = std::string(kQlHblDir) + "/main";
    const std::string ourNpdm = std::string(kQlHblDir) + "/main.npdm";
    if (!pathIsFile(ourMain) || !pathIsFile(ourNpdm)) {
        error = pickMsg(ru, "Не подготовлен hbloader (sdmc:/switch/DeskNX/qlaunch/hbl-applet).",
                        "hbloader is not prepared (sdmc:/switch/DeskNX/qlaunch/hbl-applet).");
        return false;
    }
    if (!photoViewerOverrideOursOrAbsent()) {
        error = pickMsg(ru, "Папка PhotoViewer override уже занята другим файлом.",
                        "The PhotoViewer override folder is already occupied by another file.");
        return false;
    }
    if (!ensureDirTree(kPhotoViewerExefs)) {
        error = pickMsg(ru, "Не удалось создать временную папку hbloader для запуска Homebrew.",
                        "Could not create the temporary hbloader folder for launching Homebrew.");
        return false;
    }
    uint64_t bytes = 0;
    if (!copyFileAtomic(ourMain, std::string(kPhotoViewerExefs) + "/main.tmp", std::string(kPhotoViewerExefs) + "/main",
                        &bytes) ||
        !copyFileAtomic(ourNpdm, std::string(kPhotoViewerExefs) + "/main.npdm.tmp",
                        std::string(kPhotoViewerExefs) + "/main.npdm", &bytes)) {
        removeQlPhotoViewerOverride();
        error = pickMsg(ru, "Не удалось установить hbloader поверх PhotoViewer.",
                        "Could not install hbloader over PhotoViewer.");
        return false;
    }
    return true;
}

void removeQlPhotoViewerOverride() {
    if (!photoViewerOverrideOursOrAbsent()) return;
    const std::string mainPath = std::string(kPhotoViewerExefs) + "/main";
    const std::string npdmPath = std::string(kPhotoViewerExefs) + "/main.npdm";
    if (pathIsFile(mainPath)) remove(mainPath.c_str());
    if (pathIsFile(npdmPath)) remove(npdmPath.c_str());
    rmdir(kPhotoViewerExefs);
    rmdir(kPhotoViewerRoot);
}

[[maybe_unused]] void writeQlNextRequest(const std::string &path) {
    remove(kQlChainPidPath);
    writeTextAtomic(kQlNextPath, path + "\n");
}

void removeQlRequestFiles() {
    remove(kQlNextPath);
    remove(kQlChainPidPath);
}

#ifdef DESKNX_QLAUNCH
uint64_t qlReadUnixTime() {
    Service srv {}, clock {};
    if (R_FAILED(smGetService(&srv, "time:u"))) return 0;
    const Result openRc = serviceDispatch(&srv, 0, .out_num_objects = 1, .out_objects = &clock);
    serviceClose(&srv);
    if (R_FAILED(openRc)) {
        if (serviceIsActive(&clock)) serviceClose(&clock);
        return 0;
    }
    u64 ts = 0;
    const Result rc = serviceDispatchOut(&clock, 0, ts);
    serviceClose(&clock);
    return R_SUCCEEDED(rc) ? ts : 0;
}

bool qlReadCalendar(u64 &tsOut, TimeCalendarTime *calOut, TimeCalendarAdditionalInfo *infoOut) {
    tsOut = 0;
    Service srv {}, clock {}, zone {};
    if (R_FAILED(smGetService(&srv, "time:u"))) return false;
    Result rc = serviceDispatch(&srv, 0, .out_num_objects = 1, .out_objects = &clock);
    if (R_SUCCEEDED(rc)) rc = serviceDispatch(&srv, 3, .out_num_objects = 1, .out_objects = &zone);
    serviceClose(&srv);
    if (R_FAILED(rc)) {
        if (serviceIsActive(&clock)) serviceClose(&clock);
        if (serviceIsActive(&zone)) serviceClose(&zone);
        return false;
    }
    u64 ts = 0;
    rc = serviceDispatchOut(&clock, 0, ts); // ISystemClock::GetCurrentTime
    if (R_FAILED(rc)) {
        serviceClose(&clock);
        serviceClose(&zone);
        return false;
    }
    // ITimeZoneService::ToCalendarTimeWithMyRule (cmd 101) without touching
    // libnx's global time sessions: those stay uninitialized in host mode.
    struct CalendarOut {
        TimeCalendarTime caltime;
        TimeCalendarAdditionalInfo info;
    } out {};
    rc = serviceDispatchInOut(&zone, 101, ts, out);
    serviceClose(&clock);
    serviceClose(&zone);
    if (R_SUCCEEDED(rc)) {
        if (calOut) *calOut = out.caltime;
        if (infoOut) *infoOut = out.info;
        tsOut = ts;
    }
    return R_SUCCEEDED(rc);
}

// Bounded-wait library applet helpers: libnx's appletCreateLibraryApplet/
// appletHolderStart wait on AM's launchable event with UINT64_MAX, which could
// freeze the HOME menu if the event is missed while foreground changes. These
// use the same IPC commands with a finite timeout (and fall back to an error
// toast instead of hanging the whole system UI).
Result qlWaitLibraryAppletLaunchable(u64 timeoutNs) {
    Service *self = appletGetServiceSession_SelfController();
    if (!self || !serviceIsActive(self)) return MAKERESULT(Module_Libnx, LibnxError_NotInitialized);
    Handle handle = INVALID_HANDLE;
    serviceAssumeDomain(self);
    Result rc = serviceDispatch(self, 9, .out_handle_attrs = { SfOutHandleAttr_HipcCopy },
                                .out_handles = &handle);
    if (R_FAILED(rc)) return rc;
    Event event {};
    eventLoadRemote(&event, handle, false);
    rc = eventWait(&event, timeoutNs);
    eventClose(&event);
    return rc;
}

Result qlCreateForegroundApplet(AppletHolder &holder, AppletId id, u64 timeoutNs) {
    holder = {};
    Result rc = qlWaitLibraryAppletLaunchable(timeoutNs);
    if (R_FAILED(rc)) return rc;
    holder.mode = LibAppletMode_AllForeground;
    const struct {
        u32 id;
        u32 mode;
    } in {static_cast<u32>(id), static_cast<u32>(holder.mode)};
    Service *creator = appletGetServiceSession_LibraryAppletCreator();
    if (!creator || !serviceIsActive(creator)) return MAKERESULT(Module_Libnx, LibnxError_NotInitialized);
    serviceAssumeDomain(creator);
    rc = serviceDispatchIn(creator, 0, in, .out_num_objects = 1, .out_objects = &holder.s);
    if (R_FAILED(rc)) {
        holder = {};
        return rc;
    }
    Handle evHandle = INVALID_HANDLE;
    serviceAssumeDomain(&holder.s);
    rc = serviceDispatch(&holder.s, 0, .out_handle_attrs = { SfOutHandleAttr_HipcCopy },
                         .out_handles = &evHandle);
    if (R_FAILED(rc)) {
        serviceClose(&holder.s);
        holder = {};
        return rc;
    }
    eventLoadRemote(&holder.StateChangedEvent, evHandle, false);
    return 0;
}

Result qlStartForegroundApplet(AppletHolder &holder, u64 timeoutNs) {
    Result rc = qlWaitLibraryAppletLaunchable(timeoutNs);
    if (R_FAILED(rc)) return rc;
    serviceAssumeDomain(&holder.s);
    return serviceDispatch(&holder.s, 10); // ILibraryAppletAccessor::Start
}
#endif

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

struct SgdbCancelToken {
    int cancelled = 0;
};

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

// Owned by the main thread while a worker is alive. The worker only touches
// this state object (passed by pointer) and never dereferences SwitchPlatform,
// so shutting down or superseding cannot leave a dangling `this`.
struct SgdbThreadState {
    SgdbJob job;
    std::vector<SgdbMatch> matches;
    std::vector<SgdbAsset> assets;
    std::string previewPath;
    SgdbSnapshot result;
    std::shared_ptr<SgdbCancelToken> cancel = std::make_shared<SgdbCancelToken>();
    int done = 0;
    bool ru = true;
};

std::string sgdbErrorCodeFor(const std::string &raw) {
    if (raw.find("API key rejected") != std::string::npos) return "key_rejected";
    if (raw.find("response too large") != std::string::npos) return "response_too_large";
    if (raw.find("Request cancelled") != std::string::npos) return "cancelled";
    if (raw.find("Enter an API key and game title") != std::string::npos) return "missing_query";
    if (raw.find("Missing API key or SteamGridDB game mapping") != std::string::npos) return "missing_mapping";
    if (raw.find("HTTP ") != std::string::npos) return "http_error";
    if (raw.find("Operation timed out") != std::string::npos || raw.find("Timeout") != std::string::npos) return "timeout";
    if (raw.find("Download failed:") != std::string::npos) return "download_failed";
    if (raw.find("SteamGridDB:") != std::string::npos) return "network";
    if (raw.find("Image exceeds 16 MiB") != std::string::npos) return "image_too_large";
    if (raw.find("Image server returned HTTP") != std::string::npos) return "image_http";
    if (raw.find("Server did not return a valid") != std::string::npos) return "image_invalid";
    if (raw.find("Cannot create temporary image") != std::string::npos) return "temp_failed";
    if (raw.find("Unsupported SteamGridDB image URL") != std::string::npos) return "unsupported_url";
    if (raw.find("invalid") != std::string::npos || raw.find("Cannot parse") != std::string::npos) return "parse_failed";
    return "unknown";
}

std::string localizedSgdbError(const std::string &raw, bool ru) {
    if (raw.find("API key rejected") != std::string::npos)
        return ru ? "SteamGridDB отклонил API-ключ" : "SteamGridDB rejected the API key";
    if (raw.find("response too large") != std::string::npos)
        return ru ? "Ответ SteamGridDB слишком большой" : "SteamGridDB response is too large";
    if (raw.find("Request cancelled") != std::string::npos) return ru ? "Запрос отменён" : "Request cancelled";
    if (raw.find("Enter an API key and game title") != std::string::npos)
        return ru ? "Укажите API-ключ и название игры" : "Enter an API key and game title";
    if (raw.find("Missing API key or SteamGridDB game mapping") != std::string::npos)
        return ru ? "Не указан API-ключ или игра SteamGridDB" : "Missing API key or SteamGridDB game mapping";
    if (raw.find("Operation timed out") != std::string::npos)
        return ru ? "Превышено время ожидания сети" : "Network request timed out";
    if (raw.find("SteamGridDB response invalid") != std::string::npos)
        return ru ? "Некорректный ответ SteamGridDB" : "Invalid SteamGridDB response";
    if (raw.find("Cannot parse SteamGridDB") != std::string::npos)
        return ru ? "Не удалось разобрать ответ SteamGridDB" : "Cannot parse SteamGridDB response";
    if (raw.find("Image exceeds 16 MiB") != std::string::npos)
        return ru ? "Изображение больше 16 МБ" : "Image exceeds 16 MiB";
    if (raw.find("Image server returned HTTP") != std::string::npos) {
        const size_t p = raw.find("HTTP");
        return ru ? "Сервер изображения вернул " + raw.substr(p) : raw;
    }
    if (raw.find("Server did not return a valid") != std::string::npos)
        return ru ? "Сервер вернул файл неподдерживаемого формата" : "Server did not return a valid PNG/JPEG image";
    if (raw.find("Download failed:") != std::string::npos)
        return ru ? "Ошибка загрузки изображения" : raw;
    if (raw.find("SteamGridDB:") != std::string::npos)
        return ru ? "Сетевая ошибка SteamGridDB" : raw;
    if (raw.find("Cannot create temporary image") != std::string::npos)
        return ru ? "Не удалось создать временный файл" : "Cannot create temporary image";
    if (raw.find("Unsupported SteamGridDB image URL") != std::string::npos)
        return ru ? "Неподдерживаемая ссылка на изображение" : "Unsupported SteamGridDB image URL";
    if (raw.find("HTTP ") != std::string::npos) return raw;
    if (raw.find("Could not save") != std::string::npos || raw.find("Cannot save") != std::string::npos)
        return ru ? "Не удалось сохранить файл" : raw;
    if (raw.find("File is not PNG/JPEG") != std::string::npos)
        return ru ? "Файл не является PNG/JPEG" : "File is not PNG/JPEG";
    return raw;
}

// ---- GitHub release updater worker ----
alignas(0x1000) u8 gUpdateThreadStack[0x80000];

struct UpdateThreadState {
    bool install = false;
    UpdateSnapshot result;
    std::shared_ptr<SgdbCancelToken> cancel = std::make_shared<SgdbCancelToken>();
    int phase = static_cast<int>(UpdatePhase::Checking);
    uint64_t downloaded = 0;
    uint64_t total = 0;
    uint64_t speedBps = 0;
    int done = 0;
    // Release metadata from the last successful check, reused by install so
    // pressing Install does not hit api.github.com a second time.
    desknx::update::ReleaseInfo release;
    bool hasRelease = false;
    // If launching on core 1 fails (restricted process core mask), the worker
    // starts on the default core at the normal 0x30 priority and is boosted to
    // boostPrio only around each network curl_easy_perform (release check,
    // fresh metadata, retries, NRO/NSP); restorePrio is restored immediately
    // after it (before metrics/fflush/fsync/fclose/SHA-256/validation). Both are
    // written once before threadStart; worker reads only.
    int boostPrio = -1;
    int restorePrio = -1;
};

bool updateShouldCancel(void *opaque) {
    auto *token = static_cast<SgdbCancelToken *>(opaque);
    return token && __atomic_load_n(&token->cancelled, __ATOMIC_ACQUIRE) != 0;
}

struct UpdateProgressContext {
    UpdateThreadState *state = nullptr;
    uint64_t base = 0;
    uint64_t combinedTotal = 0;
    u64 lastTick = 0;
    uint64_t lastGot = 0;
    uint64_t smoothedBps = 0;
};

void updateNetworkBeginCallback(void *opaque) {
    auto *state = static_cast<UpdateThreadState *>(opaque);
    if (!state || state->boostPrio < 0) return;
    const Result rc = svcSetThreadPriority(threadGetCurHandle(), static_cast<u32>(state->boostPrio));
    LOG_INFO("update: worker prio boosted=0x%02X rc=0x%08X", state->boostPrio, rc);
}

void updateNetworkDoneCallback(void *opaque) {
    auto *state = static_cast<UpdateThreadState *>(opaque);
    if (!state || state->restorePrio < 0) return;
    const Result rc = svcSetThreadPriority(threadGetCurHandle(), static_cast<u32>(state->restorePrio));
    LOG_INFO("update: worker prio restored=0x%02X rc=0x%08X", state->restorePrio, rc);
}

void updateProgressCallback(void *opaque, uint64_t got, uint64_t assetTotal) {
    auto *ctx = static_cast<UpdateProgressContext *>(opaque);
    if (!ctx || !ctx->state) return;
    __atomic_store_n(&ctx->state->downloaded, ctx->base + got, __ATOMIC_RELEASE);
    const uint64_t total = ctx->combinedTotal ? ctx->combinedTotal : ctx->base + assetTotal;
    if (total > 0) __atomic_store_n(&ctx->state->total, total, __ATOMIC_RELEASE);
    if (got == 0) {
        ctx->lastTick = 0;
        ctx->lastGot = 0;
        ctx->smoothedBps = 0;
        __atomic_store_n(&ctx->state->speedBps, 0, __ATOMIC_RELEASE);
        return;
    }
    const u64 now = armGetSystemTick();
    if (ctx->lastTick == 0 || now <= ctx->lastTick || got < ctx->lastGot) {
        ctx->lastTick = now;
        ctx->lastGot = got;
        return;
    }
    const uint64_t delta = got - ctx->lastGot;
    const u64 dtTicks = now - ctx->lastTick;
    ctx->lastTick = now;
    ctx->lastGot = got;
    if (delta == 0 || dtTicks == 0) return;
    const u64 freq = armGetSystemTickFreq() ? armGetSystemTickFreq() : 19200000ull;
    const uint64_t inst = (delta * freq) / dtTicks;
    ctx->smoothedBps = ctx->smoothedBps == 0 ? inst : (ctx->smoothedBps * 3 + inst) / 4;
    __atomic_store_n(&ctx->state->speedBps, ctx->smoothedBps, __ATOMIC_RELEASE);
}

bool updateReplaceFile(const std::string &from, const std::string &dest, std::string &error) {
    const size_t slash = dest.find_last_of('/');
    if (slash != std::string::npos && !ensureDirTree(dest.substr(0, slash))) {
        error = "Cannot create folder for " + dest;
        return false;
    }
    uint64_t bytes = 0;
    const u64 copyStart = armGetSystemTick();
    const bool copied = copyFileAtomic(from, dest + ".upd.tmp", dest, &bytes);
    const u64 copyMs = ticksToMs(armGetSystemTick() - copyStart);
    if (!copied) {
        LOG_WARN("update: replace dest=%s copy_ms=%llu verify_ms=0 ok=0", dest.c_str(),
                 static_cast<unsigned long long>(copyMs));
        error = "Cannot write " + dest;
        return false;
    }
    const u64 verifyStart = armGetSystemTick();
    const bool equal = fileContentEquals(dest, from);
    const u64 verifyMs = ticksToMs(armGetSystemTick() - verifyStart);
    LOG_INFO("update: replace dest=%s copy_ms=%llu verify_ms=%llu ok=%d", dest.c_str(),
             static_cast<unsigned long long>(copyMs), static_cast<unsigned long long>(verifyMs), equal ? 1 : 0);
    if (!equal) {
        error = "Verification failed for " + dest;
        return false;
    }
    return true;
}

bool updateQlaunchInstalledBeforeOverwrite() {
    if (!pathIsFile(kQlaunchTargetNsp)) return false;
    if (pathIsFile(kQlFlagPath)) return true;
#ifdef DESKNX_QLAUNCH
    return true;
#endif
    for (const char *cand : kQlaunchSourceCandidates) {
        if (pathIsFile(cand) && fileContentEquals(kQlaunchTargetNsp, cand)) return true;
    }
    return false;
}

void updateInstallDownloaded(UpdateThreadState *state, const desknx::update::ReleaseInfo &info,
                             const std::string &nroTemp, const std::string &nspTemp) {
    UpdateSnapshot &res = state->result;
    res.currentVersion = DESKNX_VERSION;
    res.latestVersion = info.version;
    res.releaseUrl = info.htmlUrl;
    res.notes = info.notes;
    res.hasNro = info.hasNro;
    res.hasNsp = info.hasNsp;
    res.updateAvailable = true;
    auto fail = [&](const std::string &code, const std::string &msg) {
        res.phase = UpdatePhase::Error;
        res.errorCode = code;
        res.error = msg;
    };
    if (updateShouldCancel(state->cancel.get())) {
        fail("cancelled", "Request cancelled");
        return;
    }
    // Must be decided before the source NSP is replaced.
    const bool qlaunchInstalled = info.hasNsp && updateQlaunchInstalledBeforeOverwrite();
    const u64 installStart = armGetSystemTick();
    LOG_INFO("update: install begin");
    __atomic_store_n(&state->speedBps, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&state->phase, static_cast<int>(UpdatePhase::Installing), __ATOMIC_RELEASE);
    std::string err;
    if (!updateReplaceFile(nroTemp, kUpdateNroTarget, err)) {
        fail("write_failed", err);
        return;
    }
    res.updatedNro = true;
    for (const char *cand : kNroSourceCandidates) {
        const std::string path = cand;
        if (path == kUpdateNroTarget || !pathIsFile(path) || !nroLooksLikeDeskNx(path)) continue;
        if (!updateReplaceFile(nroTemp, path, err)) {
            fail("write_failed", err);
            return;
        }
    }
    if (pathIsFile(kHbmenuPath) && nroLooksLikeDeskNx(kHbmenuPath)) {
        if (!updateReplaceFile(nroTemp, kHbmenuPath, err)) {
            fail("write_failed", err);
            return;
        }
        res.updatedHbmenu = true;
    }
    if (info.hasNsp) {
        if (!updateReplaceFile(nspTemp, kUpdateNspTarget, err)) {
            fail("write_failed", err);
            return;
        }
        res.updatedNsp = true;
        for (const char *cand : kQlaunchSourceCandidates) {
            const std::string path = cand;
            if (path == kUpdateNspTarget || !pathIsFile(path)) continue;
            (void)updateReplaceFile(nspTemp, path, err); // legacy copy: best effort
        }
        if (qlaunchInstalled) {
            if (!updateReplaceFile(nspTemp, kQlaunchTargetNsp, err)) {
                fail("write_failed", err);
                return;
            }
            if (!writeTextAtomic(kQlFlagPath, "DeskNX qlaunch\n"))
                LOG_WARN("update: could not refresh qlaunch flag");
            res.updatedQlaunch = true;
        }
    }
    res.phase = UpdatePhase::Done;
    res.updateAvailable = false;
    res.error.clear();
    res.errorCode.clear();
    LOG_INFO("update: install ok latest=%s nro=%d nsp=%d hbmenu=%d qlaunch=%d total_ms=%llu", info.version.c_str(),
             res.updatedNro ? 1 : 0, res.updatedNsp ? 1 : 0, res.updatedHbmenu ? 1 : 0, res.updatedQlaunch ? 1 : 0,
             static_cast<unsigned long long>(ticksToMs(armGetSystemTick() - installStart)));
}

void runUpdateJob(UpdateThreadState *state) {
    using namespace desknx::update;
    UpdateSnapshot &res = state->result;
    res = UpdateSnapshot{};
    res.currentVersion = DESKNX_VERSION;
    auto fail = [&](const std::string &code, const std::string &msg) {
        res.phase = UpdatePhase::Error;
        res.errorCode = code;
        res.error = msg;
    };
    SgdbCancelToken *cancel = state->cancel.get();
    ReleaseInfo info;
    std::string err, code;
    u64 coreMask = 0;
    svcGetInfo(&coreMask, InfoType_CoreMask, CUR_PROCESS_HANDLE, 0);
    LOG_INFO("update: job begin kind=%s core=%u core_mask=0x%llX", state->install ? "install" : "check",
             static_cast<unsigned>(svcGetCurrentProcessorNumber()), static_cast<unsigned long long>(coreMask));
    if (!state->install) {
        __atomic_store_n(&state->phase, static_cast<int>(UpdatePhase::Checking), __ATOMIC_RELEASE);
        if (!fetchLatestRelease(info, err, code, updateShouldCancel, cancel, updateNetworkBeginCallback, state,
                                updateNetworkDoneCallback, state)) {
            fail(code == "cancelled" ? "cancelled" : code, code == "cancelled" ? "Request cancelled" : err);
            LOG_WARN("update: check failed code=%s err=%s", res.errorCode.c_str(), res.error.c_str());
            return;
        }
        state->release = info;
        state->hasRelease = true;
        res.latestVersion = info.version;
        res.releaseUrl = info.htmlUrl;
        res.notes = info.notes;
        res.hasNro = info.hasNro;
        res.hasNsp = info.hasNsp;
        res.total = info.nroSize + info.nspSize;
        res.updateAvailable = isNewerVersion(info.version, DESKNX_VERSION);
        res.phase = res.updateAvailable ? UpdatePhase::Available : UpdatePhase::UpToDate;
        LOG_INFO("update: check done current=%s latest=%s available=%d", DESKNX_VERSION, info.version.c_str(),
                 res.updateAvailable ? 1 : 0);
        return;
    }
    __atomic_store_n(&state->phase, static_cast<int>(UpdatePhase::Downloading), __ATOMIC_RELEASE);
    if (state->hasRelease && releaseInfoUsableForInstall(state->release, DESKNX_VERSION)) {
        info = state->release;
        LOG_INFO("update: install using cached release version=%s", info.version.c_str());
    } else {
        if (state->hasRelease) LOG_WARN("update: cached release rejected; refetching metadata");
        if (!fetchLatestRelease(info, err, code, updateShouldCancel, cancel, updateNetworkBeginCallback, state,
                                updateNetworkDoneCallback, state)) {
            fail(code == "cancelled" ? "cancelled" : code, code == "cancelled" ? "Request cancelled" : err);
            return;
        }
        // A same/older release is not downloadable: let the common path below
        // report UpToDate. Any newer release must pass the same fail-closed
        // metadata validation as a cached one before URLs/sizes are trusted.
        if (isNewerVersion(info.version, DESKNX_VERSION) && !releaseInfoUsableForInstall(info, DESKNX_VERSION)) {
            fail("parse", "Release metadata rejected");
            return;
        }
        state->release = info;
        state->hasRelease = true;
    }
    res.latestVersion = info.version;
    res.releaseUrl = info.htmlUrl;
    res.notes = info.notes;
    res.hasNro = info.hasNro;
    res.hasNsp = info.hasNsp;
    res.updateAvailable = isNewerVersion(info.version, DESKNX_VERSION);
    if (!res.updateAvailable) {
        res.phase = UpdatePhase::UpToDate;
        res.updateAvailable = false;
        return;
    }
    const uint64_t combined = info.nroSize + info.nspSize;
    __atomic_store_n(&state->downloaded, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&state->total, combined, __ATOMIC_RELEASE);
    __atomic_store_n(&state->speedBps, 0, __ATOMIC_RELEASE);
    if (!ensureDirTree(kUpdateTempDir)) {
        fail("write_failed", "Cannot create update folder");
        return;
    }
    remove(kUpdateTempNro);
    remove(kUpdateTempNsp);
    AssetDownloader downloader;
    uint64_t gotNro = 0;
    UpdateProgressContext pctx{state, 0, combined};
    __atomic_store_n(&state->speedBps, 0, __ATOMIC_RELEASE);
    if (!downloader.download(info.nroUrl, "desknx.nro", kUpdateTempNro, MaxNroBytes, info.nroSize, info.nroDigest,
                             gotNro, err, code, updateProgressCallback, &pctx, updateShouldCancel, cancel,
                             updateNetworkBeginCallback, state, updateNetworkDoneCallback, state)) {
        __atomic_store_n(&state->speedBps, 0, __ATOMIC_RELEASE);
        remove(kUpdateTempNro);
        fail(code, err);
        return;
    }
    __atomic_store_n(&state->speedBps, 0, __ATOMIC_RELEASE);
    std::string verr;
    const u64 nroValidateStart = armGetSystemTick();
    const bool nroValid = validateNroFile(kUpdateTempNro, MaxNroBytes, verr) && nroLooksLikeDeskNx(kUpdateTempNro);
    LOG_INFO("update: validate name=nro ms=%llu ok=%d",
             static_cast<unsigned long long>(ticksToMs(armGetSystemTick() - nroValidateStart)), nroValid ? 1 : 0);
    if (!nroValid) {
        remove(kUpdateTempNro);
        fail("invalid_nro", verr.empty() ? "Downloaded NRO is not DeskNX" : verr);
        return;
    }
    if (updateShouldCancel(cancel)) {
        remove(kUpdateTempNro);
        fail("cancelled", "Request cancelled");
        return;
    }
    if (info.hasNsp) {
        uint64_t gotNsp = 0;
        UpdateProgressContext pctx2{state, gotNro, combined};
        __atomic_store_n(&state->speedBps, 0, __ATOMIC_RELEASE);
        if (!downloader.download(info.nspUrl, "desknx_qlaunch.nsp", kUpdateTempNsp, MaxNspBytes, info.nspSize,
                                 info.nspDigest, gotNsp, err, code, updateProgressCallback, &pctx2, updateShouldCancel,
                                 cancel, updateNetworkBeginCallback, state, updateNetworkDoneCallback, state)) {
            __atomic_store_n(&state->speedBps, 0, __ATOMIC_RELEASE);
            remove(kUpdateTempNro);
            remove(kUpdateTempNsp);
            fail(code, err);
            return;
        }
        __atomic_store_n(&state->speedBps, 0, __ATOMIC_RELEASE);
        std::string nerr;
        const u64 nspValidateStart = armGetSystemTick();
        const bool nspValid = validateNspFile(kUpdateTempNsp, MaxNspBytes, nerr);
        LOG_INFO("update: validate name=nsp ms=%llu ok=%d",
                 static_cast<unsigned long long>(ticksToMs(armGetSystemTick() - nspValidateStart)), nspValid ? 1 : 0);
        if (!nspValid) {
            remove(kUpdateTempNro);
            remove(kUpdateTempNsp);
            fail("invalid_nsp", nerr);
            return;
        }
    }
    if (updateShouldCancel(cancel)) {
        remove(kUpdateTempNro);
        remove(kUpdateTempNsp);
        fail("cancelled", "Request cancelled");
        return;
    }
    updateInstallDownloaded(state, info, kUpdateTempNro, kUpdateTempNsp);
    remove(kUpdateTempNro);
    remove(kUpdateTempNsp);
    rmdir(kUpdateTempDir);
}

// Smallest legal controller count is 0; each physical controller adds one.
class SwitchPlatform final : public Platform {
public:
    bool init() override {
        LOG_INFO("platform: init begin");
        Result rc = 0;
#ifdef DESKNX_QLAUNCH
        resourceRoot_ = std::string(kQlRomfsDir) + "/";
        LOG_INFO("platform: qlaunch host mode; resource root=%s", resourceRoot_.c_str());
#else
        LOG_INFO("platform: romfsInit");
        rc = romfsInit();
        romfsOk_ = R_SUCCEEDED(rc);
        logWriteResult(romfsOk_ ? LogLevel::Info : LogLevel::Warn, "platform: romfsInit", rc);
#endif
        if (!ensureConfigDir()) LOG_WARN("platform: config dir unavailable");
        else {
            ensureCacheDirs();
            cleanupStaleTempFiles();
            pruneCaches();
        }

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
            // Serial number / PRODINFO blanking check. Do not log the serial
            // itself: only the classification, length and masked/placeholder.
            SetSysSerialNumber sn {};
            if (R_SUCCEEDED(setsysGetSerialNumber(&sn))) {
                const std::string raw = boundedField(sn.number, sizeof(sn.number));
                const desknx::serial::Result serialInfo = desknx::serial::classify(raw);
                fw_.serialStatus = serialInfo.status;
                fw_.serialDisplay = serialInfo.display;
                LOG_INFO("platform: serial check state=%d raw_len=%zu display=%s",
                         static_cast<int>(serialInfo.status), raw.size(), serialInfo.display.c_str());
            } else {
                fw_.serialStatus = desknx::serial::Status::Unknown;
                LOG_WARN("platform: setsysGetSerialNumber failed");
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

#ifdef DESKNX_QLAUNCH
        // The HOME menu lives for the whole session; do not hold the time
        // service's six sessions (other applets/Homebrew need them). Time is
        // read through short-lived sessions on demand.
        timeOk_ = false;
        LOG_INFO("platform: time service on demand (qlaunch)");
#else
        LOG_INFO("platform: timeInitialize");
        rc = timeInitialize();
        timeOk_ = R_SUCCEEDED(rc);
        logWriteResult(timeOk_ ? LogLevel::Info : LogLevel::Warn, "platform: timeInitialize", rc);
#endif

        LOG_INFO("platform: accountInitialize");
#ifdef DESKNX_QLAUNCH
        rc = accountInitialize(AccountServiceType_System);
#else
        rc = accountInitialize(AccountServiceType_Application);
#endif
        accOk_ = R_SUCCEEDED(rc);
        logWriteResult(accOk_ ? LogLevel::Info : LogLevel::Warn, "platform: accountInitialize", rc);

        LOG_INFO("platform: pad/touch init");
        padConfigureInput(1, HidNpadStyleSet_NpadStandard);
        padInitializeDefault(&pad_);
        hidInitializeTouchScreen();
        touchActive_ = false;
        // Six-axis sensors for the optional wallpaper parallax. Handheld and a
        // connected full-key controller are enough; failures are non-fatal.
        {
            auto startSix = [&](HidSixAxisSensorHandle &handle, HidNpadIdType id, HidNpadStyleTag style, bool &ok,
                                const char *label) {
                handle = HidSixAxisSensorHandle{};
                Result r = hidGetSixAxisSensorHandles(&handle, 1, id, style);
                if (R_SUCCEEDED(r)) r = hidStartSixAxisSensor(handle);
                ok = R_SUCCEEDED(r);
                if (ok) LOG_INFO("platform: sixaxis %s ok", label);
                else LOG_WARN("platform: sixaxis %s unavailable rc=0x%X", label, static_cast<unsigned>(r));
            };
            startSix(sixHandheld_, HidNpadIdType_Handheld, HidNpadStyleTag_NpadHandheld, sixHandheldOk_, "handheld");
            startSix(sixFullKey_, HidNpadIdType_No1, HidNpadStyleTag_NpadFullKey, sixFullKeyOk_, "fullkey");
        }

        LOG_INFO("platform: appletGetAppletType");
        appletMode_ = appletGetAppletType();
        // Lifecycle baseline: only transitions observed after init are reported.
        // Guard against an unset focus/performance value before the first
        // appletMainLoop() message so boot does not look like a resume.
        lastFocusState_ = appletGetFocusState();
        if (lastFocusState_ != AppletFocusState_InFocus && lastFocusState_ != AppletFocusState_OutOfFocus &&
            lastFocusState_ != AppletFocusState_Background)
            lastFocusState_ = AppletFocusState_InFocus;
        lastOperationMode_ = appletGetOperationMode();
        lastPerfMode_ = appletGetPerformanceMode();
        if (lastPerfMode_ != ApmPerformanceMode_Normal && lastPerfMode_ != ApmPerformanceMode_Boost)
            lastPerfMode_ = ApmPerformanceMode_Normal;
        LOG_INFO("platform: lifecycle baseline focus=%d mode=%d perf=%d", static_cast<int>(lastFocusState_),
                 static_cast<int>(lastOperationMode_), static_cast<int>(lastPerfMode_));
        LOG_INFO("platform: services ns=%d psm=%d nifm=%d setsys=%d time=%d acc=%d appletMode=%d",
                 nsOk_ ? 1 : 0, psmOk_ ? 1 : 0, nifmOk_ ? 1 : 0, setsysOk_ ? 1 : 0, timeOk_ ? 1 : 0,
                 accOk_ ? 1 : 0, static_cast<int>(appletMode_));
#ifdef DESKNX_QLAUNCH
        qlInitHost();
#endif
        LOG_INFO("platform: init done");
        return true;
    }

    void shutdown() override {
        LOG_INFO("platform: shutdown begin");
#ifdef DESKNX_QLAUNCH
        qlShutdownHost();
#endif
        if (sixHandheldOk_) {
            hidStopSixAxisSensor(sixHandheld_);
            sixHandheldOk_ = false;
        }
        if (sixFullKeyOk_) {
            hidStopSixAxisSensor(sixFullKey_);
            sixFullKeyOk_ = false;
        }
        cancelAndJoinUpdateWorker();
        cancelAndJoinSgdbWorker();
        if (sgdbCurlInited_) {
            curl_global_cleanup();
            sgdbCurlInited_ = false;
        }
        if (sgdbSocketInited_) {
            socketExit();
            sgdbSocketInited_ = false;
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
        std::string full = resourceRoot_ + path;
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
#ifdef DESKNX_QLAUNCH
        TimeCalendarTime cal {};
        TimeCalendarAdditionalInfo info {};
        u64 ts = 0;
        if (!qlReadCalendar(ts, &cal, &info)) return false;
#else
        // time is initialized by the libnx runtime already; calling it again is refcounted.
        u64 ts = 0;
        if (R_FAILED(timeGetCurrentTime(TimeType_UserSystemClock, &ts))) return false;
        TimeCalendarTime cal {};
        TimeCalendarAdditionalInfo info {};
        if (R_FAILED(timeToCalendarTimeWithMyRule(ts, &cal, &info))) return false;
#endif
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
#ifdef DESKNX_QLAUNCH
        return qlReadUnixTime();
#else
        u64 ts = 0;
        if (R_SUCCEEDED(timeGetCurrentTime(TimeType_UserSystemClock, &ts))) return ts;
        return 0;
#endif
    }

    void setLanguage(const std::string &lang) override { language_ = (lang == "en") ? "en" : "ru"; }

    SystemInfo querySystemInfo(bool full) override {
        SystemInfo si;
#ifdef DESKNX_QLAUNCH
        si.fullApplication = true; // system HOME-menu host has full system access
#else
        const AppletType at = appletGetAppletType();
        si.fullApplication = (at == AppletType_Application || at == AppletType_SystemApplication);
#endif
#ifdef DESKNX_QLAUNCH
        si.atmosphere = true; // the qlaunch override package only loads under Atmosphère
#else
        si.atmosphere = hosversionIsAtmosphere();
#endif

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
            // Read-only DNS profile info (nifm:u): refreshed only on full polls
            // (init, wake refresh, manual Refresh, opening the Network & DNS
            // guide) so the 4-second background tick does not pay extra nifm IPC.
            // The profile struct includes the Wi-Fi passphrase; it is wiped after
            // extracting only the profile name and DNS fields.
            if (full) {
                DnsSettingsInfo fresh;
                NifmNetworkProfileData prof {};
                if (R_SUCCEEDED(nifmGetCurrentNetworkProfile(&prof))) {
                    const std::string profName = boundedField(prof.network_name, sizeof(prof.network_name));
                    const Uuid zeroUuid {};
                    const bool uuidSet = std::memcmp(&prof.uuid, &zeroUuid, sizeof(prof.uuid)) != 0;
                    if (uuidSet || !profName.empty() || prof.ip_setting_data.mtu != 0) {
                        fresh.known = true;
                        fresh.profileName = profName;
                        fresh.automatic = prof.ip_setting_data.dns_setting.is_automatic != 0;
                        auto ipv4Bytes = [](const NifmIpV4Address &a) {
                            char buf[20];
                            std::snprintf(buf, sizeof(buf), "%u.%u.%u.%u", static_cast<unsigned>(a.addr[0]),
                                          static_cast<unsigned>(a.addr[1]), static_cast<unsigned>(a.addr[2]),
                                          static_cast<unsigned>(a.addr[3]));
                            return std::string(buf);
                        };
                        if (!fresh.automatic) {
                            fresh.primary = ipv4Bytes(prof.ip_setting_data.dns_setting.primary_dns_server);
                            fresh.secondary = ipv4Bytes(prof.ip_setting_data.dns_setting.secondary_dns_server);
                        } else {
                            // Automatic mode: optionally show the currently assigned
                            // resolver addresses (DHCP) when available.
                            u32 curAddr = 0, mask = 0, gw = 0, d1 = 0, d2 = 0;
                            if (R_SUCCEEDED(nifmGetCurrentIpConfigInfo(&curAddr, &mask, &gw, &d1, &d2)) &&
                                (d1 || d2)) {
                                auto ipv4U32 = [](u32 v) {
                                    char buf[20];
                                    std::snprintf(buf, sizeof(buf), "%u.%u.%u.%u", v & 0xFFu, (v >> 8) & 0xFFu,
                                                  (v >> 16) & 0xFFu, (v >> 24) & 0xFFu);
                                    return std::string(buf);
                                };
                                fresh.primary = d1 ? ipv4U32(d1) : std::string();
                                fresh.secondary = d2 ? ipv4U32(d2) : std::string();
                            }
                        }
                    }
                }
                secureZero(&prof, sizeof(prof));
                dnsCache_ = std::move(fresh);
            }
            si.dns = dnsCache_;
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

        // Bluetooth adapter state and how many connected controllers are linked
        // over Bluetooth (as opposed to USB or the console rail).
        if (setsysOk_) {
            bool bt = false;
            if (R_SUCCEEDED(setsysGetBluetoothEnableFlag(&bt))) {
                si.btKnown = true;
                si.btEnabled = bt;
            }
        }
        {
            int btCount = 0;
            for (int id = static_cast<int>(HidNpadIdType_No1); id <= static_cast<int>(HidNpadIdType_No8); ++id) {
                const HidNpadIdType nid = static_cast<HidNpadIdType>(id);
                if (hidGetNpadStyleSet(nid) == 0) continue;
                u8 iface = 0;
                if (R_SUCCEEDED(hidGetNpadInterfaceType(nid, &iface)) && iface == HidNpadInterfaceType_Bluetooth)
                    ++btCount;
            }
            si.btControllersKnown = si.controllersKnown;
            si.btControllerCount = btCount;
        }

        si.firmwareKnown = fw_.firmwareKnown;
        si.firmware = fw_.firmware;
        si.nicknameKnown = fw_.nicknameKnown;
        si.nickname = fw_.nickname;
        si.serialStatus = fw_.serialStatus;
        si.serialDisplay = fw_.serialDisplay;
        if (full) {
            LOG_INFO("platform: system info net=%d battery=%d mem=%d storage=%d controllers=%d firmware=%d nickname=%d serial=%d",
                     si.netKnown ? 1 : 0, si.batteryKnown ? 1 : 0, si.memoryKnown ? 1 : 0, si.storageKnown ? 1 : 0,
                     si.controllersKnown ? 1 : 0, si.firmwareKnown ? 1 : 0, si.nicknameKnown ? 1 : 0,
                     static_cast<int>(si.serialStatus));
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
        // Any remaining controller button (SL/SR on detached Joy-Con, extra
        // controller-specific buttons) still counts as "any button" on the
        // passwordless lock screen; UI navigation ignores this bit.
        const u64 knownButtons =
            HidNpadButton_A | HidNpadButton_B | HidNpadButton_X | HidNpadButton_Y | HidNpadButton_L |
            HidNpadButton_R | HidNpadButton_ZL | HidNpadButton_ZR | HidNpadButton_Plus | HidNpadButton_Minus |
            HidNpadButton_Up | HidNpadButton_Down | HidNpadButton_Left | HidNpadButton_Right |
            HidNpadButton_StickL | HidNpadButton_StickR | HidNpadButton_StickLUp | HidNpadButton_StickLDown |
            HidNpadButton_StickLLeft | HidNpadButton_StickLRight | HidNpadButton_StickRUp |
            HidNpadButton_StickRDown | HidNpadButton_StickRLeft | HidNpadButton_StickRRight;
        if (b & ~knownButtons) h |= Btn::Extra;
#ifdef DESKNX_QLAUNCH
        // The HOME button is delivered as an applet message, not as an HID
        // button bit. Feed a one-frame pulse when DeskNX is already foreground
        // so HOME also works as the passwordless lock-screen "any button".
        if (qlHomePressPending_) {
            qlHomePressPending_ = false;
            h |= Btn::Home;
        }
#endif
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

    uint32_t pollLifecycle() override {
#ifdef DESKNX_QLAUNCH
        uint32_t ev = qlLifecyclePending_;
        qlLifecyclePending_ = 0;
#else
        uint32_t ev = 0;
        // A multi-second gap between polls means this process was suspended
        // (console sleep or another foreground title/applet). Treat it as a
        // wake so the optional lock screen can re-lock in NRO mode too.
        const u64 nowTick = armGetSystemTick();
        const u64 freq = armGetSystemTickFreq();
        if (pollTickValid_ && nowTick > lastPollTick_ && freq > 0 && nowTick - lastPollTick_ >= freq * 3ull) {
            // Known blocking applet launches (Album/Controllers/Mii/Profile or
            // SAMS system screens) are not console sleep; skip exactly the first
            // gap caused by returning from them.
            if (skipWakeOnce_) skipWakeOnce_ = false;
            else ev |= LifecycleWake;
        }
        lastPollTick_ = nowTick;
        pollTickValid_ = true;
        const AppletFocusState fs = appletGetFocusState();
        if (fs != lastFocusState_) {
            if (lastFocusState_ == AppletFocusState_InFocus && fs != AppletFocusState_InFocus)
                ev |= LifecycleFocusLost;
            else if (lastFocusState_ != AppletFocusState_InFocus && fs == AppletFocusState_InFocus)
                ev |= LifecycleFocusGained;
            lastFocusState_ = fs;
        }
#endif
        const AppletOperationMode om = appletGetOperationMode();
        if (om != lastOperationMode_) {
            ev |= (om == AppletOperationMode_Console) ? LifecycleDocked : LifecycleHandheld;
            lastOperationMode_ = om;
        }
        const ApmPerformanceMode pm = appletGetPerformanceMode();
        if (pm != lastPerfMode_) {
            ev |= LifecyclePerformanceChanged;
            lastPerfMode_ = pm;
        }
        return ev;
    }

    bool readMotion(MotionSample &out) override {
        out = MotionSample{};
        auto tryHandle = [&](const HidSixAxisSensorHandle &handle) -> bool {
            HidSixAxisSensorState st{};
            if (hidGetSixAxisSensorStates(handle, &st, 1) == 0) return false;
            out.valid = true;
            out.ax = st.acceleration.x;
            out.ay = st.acceleration.y;
            out.az = st.acceleration.z;
            return true;
        };
        const u64 style = padGetStyleSet(&pad_);
        if ((style & HidNpadStyleTag_NpadHandheld) && sixHandheldOk_ && tryHandle(sixHandheld_)) return true;
        if ((style & HidNpadStyleTag_NpadFullKey) && sixFullKeyOk_ && tryHandle(sixFullKey_)) return true;
        // Fallback for tabletop/docked sessions where the style set may be empty.
        if (sixHandheldOk_ && tryHandle(sixHandheld_)) return true;
        if (sixFullKeyOk_ && tryHandle(sixFullKey_)) return true;
        out = MotionSample{};
        return false;
    }

    HomebrewMenuState queryHomebrewMenuState() override {
        HomebrewMenuState st;
        st.supported = true;
        st.backupAvailable = pathIsFile(kHbmenuBackup);
        st.targetPresent = pathIsFile(kHbmenuPath);
        uint64_t srcSize = 0, srcHash = 0;
        static const char *candidates[] = {"sdmc:/switch/de/desknx.nro", "sdmc:/switch/desknx.nro"};
        for (const char *cand : candidates) {
            if (!pathIsFile(cand)) continue;
            uint64_t sz = 0, h = 0;
            if (!hashFileFnv(cand, sz, h) || sz == 0) continue;
            st.sourceAvailable = true;
            st.sourcePath = cand;
            srcSize = sz;
            srcHash = h;
            break;
        }
        if (st.targetPresent) {
            uint64_t dstSize = 0, dstHash = 0;
            const bool dstOk = hashFileFnv(kHbmenuPath, dstSize, dstHash);
            if (st.sourceAvailable && dstOk && dstSize == srcSize && dstHash == srcHash) {
                st.installed = true;
                st.upToDate = true;
            } else if (dstOk && nroLooksLikeDeskNx(kHbmenuPath)) {
                st.installed = true;
                st.upToDate = !st.sourceAvailable;
            }
        }
        return st;
    }

    bool installHomebrewMenu(std::string &error) override {
        error.clear();
        const HomebrewMenuState st = queryHomebrewMenuState();
        if (!st.sourceAvailable) {
            error = language_ == "ru" ? "Не найден desknx.nro в sdmc:/switch/de/ для установки."
                                       : "desknx.nro was not found in sdmc:/switch/de/ to install from.";
            LOG_WARN("menu: install failed source missing");
            return false;
        }
        if (st.upToDate) {
            LOG_INFO("menu: install ok already up to date src=%s", st.sourcePath.c_str());
            return true;
        }
        uint64_t srcSize = 0, srcHash = 0;
        if (!hashFileFnv(st.sourcePath, srcSize, srcHash) || srcSize == 0) {
            error = language_ == "ru" ? "Не удалось прочитать desknx.nro." : "Could not read desknx.nro.";
            LOG_ERROR("menu: install failed source read");
            return false;
        }
        // Preserve the original non-DeskNX hbmenu once; existing backup is never overwritten.
        bool backupCreated = false;
        if (st.targetPresent && !st.installed && !st.backupAvailable) {
            uint64_t backupBytes = 0;
            if (!copyFileAtomic(kHbmenuPath, kHbmenuBackupTmp, kHbmenuBackup, &backupBytes)) {
                error = language_ == "ru" ? "Не удалось сохранить резервную копию hbmenu.nro.bak."
                                           : "Could not create the hbmenu.nro.bak backup.";
                LOG_ERROR("menu: backup failed");
                return false;
            }
            backupCreated = true;
            LOG_INFO("menu: backup created bytes=%llu", static_cast<unsigned long long>(backupBytes));
        }
        uint64_t copied = 0;
        if (!copyFileAtomic(st.sourcePath, kHbmenuTmp, kHbmenuPath, &copied) || copied != srcSize) {
            error = language_ == "ru" ? "Не удалось записать sdmc:/hbmenu.nro." : "Could not write sdmc:/hbmenu.nro.";
            LOG_ERROR("menu: install copy failed copied=%llu expected=%llu", static_cast<unsigned long long>(copied),
                      static_cast<unsigned long long>(srcSize));
            return false;
        }
        LOG_INFO("menu: install ok src=%s bytes=%llu backup_created=%d", st.sourcePath.c_str(),
                 static_cast<unsigned long long>(copied), backupCreated ? 1 : 0);
        return true;
    }

    bool restoreHomebrewMenu(std::string &error) override {
        error.clear();
        if (!pathIsFile(kHbmenuBackup)) {
            error = language_ == "ru" ? "Резервная копия hbmenu.nro.bak не найдена."
                                       : "Backup hbmenu.nro.bak was not found.";
            LOG_WARN("menu: restore failed backup missing");
            return false;
        }
        uint64_t copied = 0;
        if (!copyFileAtomic(kHbmenuBackup, kHbmenuTmp, kHbmenuPath, &copied)) {
            error = language_ == "ru" ? "Не удалось восстановить hbmenu.nro из резервной копии."
                                       : "Could not restore hbmenu.nro from the backup.";
            LOG_ERROR("menu: restore copy failed");
            return false;
        }
        LOG_INFO("menu: restore ok bytes=%llu", static_cast<unsigned long long>(copied));
        return true;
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

    void quarantineConfigAsCrash() override {
        const std::string mainP = cfgPath(kMainConfig);
        const std::string crashP = cfgPath("config.json.crash");
        remove(crashP.c_str());
        if (rename(mainP.c_str(), crashP.c_str()) != 0) {
            // rename failed (unlikely) — copy as fallback so the user's bad
            // configuration is preserved for inspection.
            std::string data;
            if (readWholeFile(mainP, data) && writeFileSynced(crashP, data)) remove(mainP.c_str());
        }
        LOG_WARN("platform: config quarantined as crash");
    }

    int loadBootAttempt() override {
        std::string data;
        if (!readWholeFile(cfgPath("boot.state"), data)) return 0;
        int v = 0;
        if (!parseIntStrict(trimCopy(data), v)) return 0;
        return std::clamp(v, 0, 99);
    }

    void saveBootAttempt(int attempts) override {
        if (!ensureConfigDir()) return;
        (void)writeFileSynced(cfgPath("boot.state"), std::to_string(std::clamp(attempts, 0, 99)));
    }

    void markBootHealthy() override { remove(cfgPath("boot.state").c_str()); }

    std::vector<CacheCategory> queryCacheStats() override {
        std::vector<CacheCategory> out;
        auto addCategory = [&](const std::string &id, const std::string &dir, const char *prefix, const char *suffix,
                               bool coverFilter = false) {
            CacheCategory cat;
            cat.id = id;
            DIR *d = opendir(dir.c_str());
            if (d) {
                while (struct dirent *ent = readdir(d)) {
                    const std::string name = ent->d_name;
                    if (name.empty() || name[0] == '.') continue;
                    const bool isTmp = name.size() > 4 && name.compare(name.size() - 4, 4, ".tmp") == 0;
                    if (isTmp) continue;
                    if (coverFilter) {
                        // Custom covers: <16hex>.img; skip _preview_* working files.
                        if (name.rfind("_preview_", 0) == 0) continue;
                        if (name.size() < 5 || name.compare(name.size() - 4, 4, ".img") != 0) continue;
                    } else {
                        if (prefix && name.rfind(prefix, 0) != 0) continue;
                        if (suffix) {
                            const size_t sl = std::strlen(suffix);
                            if (name.size() < sl || name.compare(name.size() - sl, sl, suffix) != 0) continue;
                        }
                    }
                    struct stat st {};
                    if (stat((dir + "/" + name).c_str(), &st) != 0 || !S_ISREG(st.st_mode)) continue;
                    cat.bytes += static_cast<uint64_t>(st.st_size);
                    ++cat.files;
                }
                closedir(d);
            }
            out.push_back(std::move(cat));
        };
        addCategory("icons", kCacheIconsDir, nullptr, nullptr);
        addCategory("thumbs", kCacheWallpapersDir, nullptr, nullptr);
        addCategory("previews", kCoversDir, "_preview_", nullptr);
        addCategory("covers", kCoversDir, nullptr, nullptr, true);
        CacheCategory meta;
        meta.id = "metadata";
        const char *metaFiles[3] = {kGamesCachePath, kNroCachePath, kNroFilesCachePath};
        for (const char *path : metaFiles) {
            struct stat st {};
            if (stat(path, &st) == 0 && S_ISREG(st.st_mode)) {
                meta.bytes += static_cast<uint64_t>(st.st_size);
                ++meta.files;
            }
        }
        out.push_back(std::move(meta));
        return out;
    }

    bool clearCache(const std::string &category) override {
        const std::string cat = category.empty() ? "all" : category;
        auto clearDir = [&](const std::string &dir, bool previewsOnly) {
            DIR *d = opendir(dir.c_str());
            if (!d) return;
            std::vector<std::string> names;
            while (struct dirent *ent = readdir(d)) {
                const std::string name = ent->d_name;
                if (name.empty() || name[0] == '.') continue;
                if (previewsOnly && name.rfind("_preview_", 0) != 0) continue;
                if (!previewsOnly && cat == "covers") continue;
                names.push_back(name);
            }
            closedir(d);
            for (const std::string &name : names) remove((dir + "/" + name).c_str());
        };
        if (cat == "all" || cat == "icons") clearDir(kCacheIconsDir, false);
        if (cat == "all" || cat == "thumbs") clearDir(kCacheWallpapersDir, false);
        if (cat == "all" || cat == "previews") clearDir(kCoversDir, true);
        if (cat == "all" || cat == "metadata") {
            const char *metaFiles[3] = {kGamesCachePath, kNroCachePath, kNroFilesCachePath};
            for (const char *path : metaFiles) remove(path);
        }
        LOG_INFO("platform: cache cleared category=%s", cat.c_str());
        return true;
    }

    bool saveDiagnosticsReport(const std::string &text) override {
        if (text.empty() || !ensureConfigDir()) return false;
        const std::string finalPath = cfgPath("diagnostics.txt");
        const std::string tmpPath = finalPath + ".tmp";
        if (!writeFileSynced(tmpPath, text)) return false;
        remove(finalPath.c_str());
        if (rename(tmpPath.c_str(), finalPath.c_str()) != 0) {
            remove(tmpPath.c_str());
            return false;
        }
        LOG_INFO("platform: diagnostics report saved (%zu bytes)", text.size());
        return true;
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

    bool deleteInstalledApplication(const std::string &gameId, std::string &error) override {
        error.clear();
        u64 id = 0;
        if (!parseGameId(gameId, id) || id == 0) {
            error = tr("Некорректный идентификатор игры.", "Invalid game identifier.");
            return false;
        }
        if (!nsOk_) {
            error = tr("Служба приложений недоступна.", "Application service unavailable.");
            return false;
        }
        const std::string key = hexTitleId(id);
        const Result rc = nsDeleteApplicationCompletely(id);
        char code[16];
        std::snprintf(code, sizeof(code), "0x%X", static_cast<unsigned>(rc));
        LOG_INFO("deleteApplication: game=%s rc=%s", key.c_str(), code);
        if (R_FAILED(rc)) {
            error = std::string(tr("Консоль отклонила удаление (", "The console rejected the removal (")) + code + ").";
            return false;
        }
        // Best-effort cleanup of DeskNX caches tied to the removed title.
        loadGameCache();
        gameCache_.erase(key);
        writeGameCache();
        const std::string cover = customCoverPathForItem(gameId);
        if (!cover.empty()) remove(cover.c_str());
        remove(iconCachePath(key).c_str());
        remove((std::string(kCoversDir) + "/_preview_" + key + ".img").c_str());
        return true;
    }

    bool deleteHomebrewFile(const std::string &path, std::string &error) override {
        error.clear();
        if (!isValidHomebrewPath(path)) {
            error = tr("Недопустимый путь Homebrew.", "Invalid homebrew path.");
            return false;
        }
        struct stat st {};
        if (stat(path.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) {
            error = tr("Файл Homebrew не найден на SD-карте.", "Homebrew file not found on the SD card.");
            return false;
        }
        const int rc = remove(path.c_str());
        LOG_INFO("deleteHomebrew: path=%s rc=%d", path.c_str(), rc);
        if (rc != 0) {
            error = tr("Не удалось удалить файл с SD-карты.", "Could not delete the file from the SD card.");
            return false;
        }
        return true;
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
#ifdef DESKNX_QLAUNCH
        AccountUid chosen {};
        if (!profileUid.empty() && parseAccountUid(profileUid, chosen) && accountUidIsValid(&chosen)) {
            // use selected console profile
        } else {
            chosen = AccountUid{};
        }
        std::string err;
        if (!qlLaunchApplication(id, chosen, err)) {
            o.error = err.empty() ? std::string(tr("Система отклонила запуск.", "The system rejected the launch.")) : err;
            return o;
        }
        exitAfterLaunch_ = false;
        o.ok = true;
        return o;
#else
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
#endif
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
#ifdef DESKNX_QLAUNCH
        // As the Home menu we push the PreselectedUser launch parameter into the
        // application accessor; AM applies it on start.
        return accOk_;
#else
        // Library-applet mode asks qlaunch via SAMS 0x20 with an explicit account uid.
        // In Application (title override) mode launchGameAs uses the user-targeted
        // debug launch API, which was accepted (rc=0) on HOS 23.5, with a fallback.
        if (!hosversionAtLeast(11, 0, 0)) return false;
        const AppletType at = appletGetAppletType();
        return at == AppletType_LibraryApplet || at == AppletType_Application || at == AppletType_SystemApplication;
#endif
    }

    bool openGallery() override {
        LOG_INFO("platform: openGallery begin");
#ifdef DESKNX_QLAUNCH
        if (qlAppletActive_ || !qlForeground_ || qlSleeping_) return false;
        // Refuse explicit ExeFS replacements. Atmosphere's separate HBL
        // binding depends on physical buttons and is not detectable by stat.
        for (const char *path : {"/exefs/main", "/exefs/main.npdm", "/exefs.nsp"}) {
            struct stat st {};
            if (stat((std::string(kPhotoViewerRoot) + path).c_str(), &st) == 0 || errno != ENOENT) {
                LOG_WARN("qlaunch: album blocked: PhotoViewer override or SD error (%s)", path);
                return false;
            }
        }
        const u8 arg = static_cast<u8>(AlbumLaArg_ShowAllAlbumFilesForHomeMenu);
        LibAppletArgs common {};
        libappletArgsCreate(&common, 0x10000);
        libappletArgsSetPlayStartupSound(&common, true);
        LOG_INFO("qlaunch: album HOME args ready held_r=%d", (padGetButtons(&pad_) & HidNpadButton_R) ? 1 : 0);
        return qlStartStockApplet(AppletId_LibraryAppletPhotoViewer, QlAppletKind::Album, &common, &arg,
                                  sizeof(arg));
#else
        const u64 t0 = armGetSystemTick();
        const Result rc = albumLaShowAllAlbumFiles();
        skipWakeOnce_ = true;
        logWriteResult(R_SUCCEEDED(rc) ? LogLevel::Info : LogLevel::Warn, "platform: openGallery result", rc);
        LOG_INFO("platform: openGallery elapsed_ms=%llu",
                 static_cast<unsigned long long>(ticksToMs(armGetSystemTick() - t0)));
        return R_SUCCEEDED(rc);
#endif
    }

    bool openControllersMenu() override {
        LOG_INFO("platform: openControllersMenu begin");
#ifdef DESKNX_QLAUNCH
        if (qlAppletActive_) {
            LOG_WARN("qlaunch: stock applet rejected kind=%s activeKind=%s",
                     qlAppletKindName(QlAppletKind::Controllers), qlAppletKindName(qlAppletKind_));
            return false;
        }
        const uint32_t hos = hosversionGet();
        HidLaControllerSupportArgPrivate priv {};
        priv.private_size = sizeof(priv);
        priv.arg_size = desknx::stockapplet::hidUsesV3Arg(hos) ? sizeof(HidLaControllerSupportArgV3)
                                                               : sizeof(HidLaControllerSupportArg);
        priv.mode = static_cast<u8>(HidLaControllerSupportMode_ShowControllerSupport);
        u32 styleSet = 0;
        HidNpadJoyHoldType holdType = HidNpadJoyHoldType_Vertical;
        Result hidRc = hidGetSupportedNpadStyleSet(&styleSet);
        if (R_SUCCEEDED(hidRc)) hidRc = hidGetNpadJoyHoldType(&holdType);
        if (R_FAILED(hidRc)) {
            LOG_WARN("qlaunch: stock applet start failed kind=%s stage=hid rc=0x%X",
                     qlAppletKindName(QlAppletKind::Controllers), static_cast<unsigned>(hidRc));
            return false;
        }
        priv.npad_style_set = styleSet;
        priv.npad_joy_hold_type = static_cast<u32>(holdType);
        LibAppletArgs common {};
        libappletArgsCreate(&common, desknx::stockapplet::hidLaVersion(hos));
        libappletArgsSetPlayStartupSound(&common, false);
        HidLaControllerSupportArg arg {};
        hidLaCreateControllerSupportArg(&arg);
        if (desknx::stockapplet::hidUsesV3Arg(hos)) {
            HidLaControllerSupportArgV3 argV3 {};
            std::memcpy(&argV3.hdr, &arg.hdr, sizeof(arg.hdr));
            std::memcpy(argV3.identification_color, arg.identification_color, sizeof(argV3.identification_color));
            argV3.enable_explain_text = arg.enable_explain_text;
            std::memcpy(argV3.explain_text, arg.explain_text, sizeof(argV3.explain_text));
            if (argV3.hdr.player_count_min > 4) argV3.hdr.player_count_min = 4;
            if (argV3.hdr.player_count_max > 4) argV3.hdr.player_count_max = 4;
            return qlStartStockApplet(AppletId_LibraryAppletController, QlAppletKind::Controllers, &common, &priv,
                                      sizeof(priv), &argV3, sizeof(argV3));
        }
        return qlStartStockApplet(AppletId_LibraryAppletController, QlAppletKind::Controllers, &common, &priv,
                                  sizeof(priv), &arg, sizeof(arg));
#else
        HidLaControllerSupportArg arg {};
        hidLaCreateControllerSupportArg(&arg);
        HidLaControllerSupportResultInfo result {};
        const Result rc = hidLaShowControllerSupport(&result, &arg);
        skipWakeOnce_ = true;
        logWriteResult(R_SUCCEEDED(rc) ? LogLevel::Info : LogLevel::Warn, "platform: openControllersMenu result", rc);
        return R_SUCCEEDED(rc);
#endif
    }

    bool openMiiEditor() override {
        LOG_INFO("platform: openMiiEditor begin");
#ifdef DESKNX_QLAUNCH
        MiiLaAppletInput in {};
        in.version = static_cast<s32>(desknx::stockapplet::miiAppletInputVersion(hosversionGet()));
        in.mode = static_cast<u32>(MiiLaAppletMode_ShowMiiEdit);
        in.special_key_code = static_cast<s32>(MiiSpecialKeyCode_Normal);
        return qlStartStockApplet(AppletId_LibraryAppletMiiEdit, QlAppletKind::Mii, nullptr, &in, sizeof(in));
#else
        const Result rc = miiLaShowMiiEdit(MiiSpecialKeyCode_Normal);
        skipWakeOnce_ = true;
        logWriteResult(R_SUCCEEDED(rc) ? LogLevel::Info : LogLevel::Warn, "platform: openMiiEditor result", rc);
        return R_SUCCEEDED(rc);
#endif
    }

    bool openUserProfile(const std::string &profileUid) override {
        AccountUid uid {};
        if (!profileUid.empty()) parseAccountUid(profileUid, uid);
        if (!accountUidIsValid(&uid) && accOk_) {
            AccountUid cand {};
            if (R_SUCCEEDED(accountGetPreselectedUser(&cand)) && accountUidIsValid(&cand)) uid = cand;
            else if (R_SUCCEEDED(accountGetLastOpenedUser(&cand)) && accountUidIsValid(&cand)) uid = cand;
        }
        if (!accountUidIsValid(&uid)) {
            LOG_WARN("platform: openUserProfile no valid account");
            return false;
        }
        LOG_INFO("platform: openUserProfile begin uid=%s", hexAccountUid(uid).c_str());
#ifdef DESKNX_QLAUNCH
        const uint32_t hos = hosversionGet();
        FriendsLaArg arg {};
        arg.hdr.type = static_cast<u32>(FriendsLaArgType_ShowMyProfile);
        arg.hdr.uid = uid;
        LibAppletArgs common {};
        libappletArgsCreate(&common, desknx::stockapplet::friendsLaVersion(hos));
        libappletArgsSetPlayStartupSound(&common, true);
        if (desknx::stockapplet::friendsUsesV1Arg(hos)) {
            FriendsLaArgV1 argV1 {};
            argV1.hdr = arg.hdr;
            return qlStartStockApplet(AppletId_LibraryAppletMyPage, QlAppletKind::Profile, &common, &argV1,
                                      sizeof(argV1));
        }
        return qlStartStockApplet(AppletId_LibraryAppletMyPage, QlAppletKind::Profile, &common, &arg,
                                  sizeof(arg));
#else
        const Result rc = friendsLaShowMyProfile(uid);
        skipWakeOnce_ = true;
        logWriteResult(R_SUCCEEDED(rc) ? LogLevel::Info : LogLevel::Warn, "platform: openUserProfile result", rc);
        return R_SUCCEEDED(rc);
#endif
    }

    StockAppletResult openSystemSettings() override { return requestQlaunchSam(0x0bu, "openSystemSettings"); }
    StockAppletResult openSystemUpdate() override { return requestQlaunchSam(0x0bu, "openSystemUpdate"); }
    StockAppletResult openStockHomeMenu() override { return requestQlaunchSam(0x02u, "openStockHomeMenu"); }

    bool requestReboot() override {
        LOG_INFO("platform: requestReboot begin");
#ifdef DESKNX_QLAUNCH
        Result rc = appletStartRebootSequence();
        if (R_FAILED(rc)) {
            logWriteResult(LogLevel::Warn, "qlaunch: appletStartRebootSequence failed; trying spsm", rc);
            if (R_SUCCEEDED(spsmInitialize())) {
                rc = spsmShutdown(true);
                spsmExit();
            }
        }
        logWriteResult(R_SUCCEEDED(rc) ? LogLevel::Info : LogLevel::Warn, "platform: requestReboot result", rc);
        return R_SUCCEEDED(rc);
#else
        const Result rc = appletRequestToReboot();
        logWriteResult(R_SUCCEEDED(rc) ? LogLevel::Info : LogLevel::Warn, "platform: requestReboot result", rc);
        return R_SUCCEEDED(rc);
#endif
    }

    bool requestShutdown() override {
        LOG_INFO("platform: requestShutdown begin");
#ifdef DESKNX_QLAUNCH
        Result rc = appletStartShutdownSequence();
        if (R_FAILED(rc)) {
            logWriteResult(LogLevel::Warn, "qlaunch: appletStartShutdownSequence failed; trying spsm", rc);
            if (R_SUCCEEDED(spsmInitialize())) {
                rc = spsmShutdown(false);
                spsmExit();
            }
        }
        logWriteResult(R_SUCCEEDED(rc) ? LogLevel::Info : LogLevel::Warn, "platform: requestShutdown result", rc);
        return R_SUCCEEDED(rc);
#else
        const Result rc = appletRequestToShutdown();
        logWriteResult(R_SUCCEEDED(rc) ? LogLevel::Info : LogLevel::Warn, "platform: requestShutdown result", rc);
        return R_SUCCEEDED(rc);
#endif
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
#ifdef DESKNX_QLAUNCH
        const bool ru = language_ == "ru";
        if (qlAppletActive_) {
            const bool homebrewActive = qlAppletKind_ == QlAppletKind::Homebrew;
            o.error = homebrewActive
                          ? tr("Homebrew уже запущен.", "Homebrew is already running.")
                          : tr("Сначала закройте открытый системный апплет.", "Close the open system applet first.");
            LOG_WARN("qlaunch: homebrew launch rejected activeKind=%s", qlAppletKindName(qlAppletKind_));
            return o;
        }
        if (!pathIsFile(kHbmenuPath) || !nroLooksLikeDeskNx(kHbmenuPath)) {
            o.error = tr("Файл sdmc:/hbmenu.nro не является DeskNX Loader. Переустановите DeskNX как HOME-меню.",
                         "sdmc:/hbmenu.nro is not the DeskNX Loader. Reinstall DeskNX as the HOME menu.");
            LOG_WARN("qlaunch: hbmenu.nro is not the DeskNX loader");
            return o;
        }
        std::string err;
        if (!prepareQlHblAssets(ru, err) || !installPhotoViewerOverride(ru, err)) {
            o.error = err.empty() ? std::string(tr("Не удалось подготовить запуск Homebrew.", "Could not prepare the Homebrew launch.")) : err;
            return o;
        }
        writeQlNextRequest(path);
        qlApplet_ = {};
        Result rc = qlCreateForegroundApplet(qlApplet_, AppletId_LibraryAppletPhotoViewer, 2'000'000'000ULL);
        if (R_SUCCEEDED(rc)) rc = qlStartForegroundApplet(qlApplet_, 2'000'000'000ULL);
        if (R_FAILED(rc)) {
            char code[24];
            std::snprintf(code, sizeof(code), "0x%X", rc);
            if (appletHolderActive(&qlApplet_)) appletHolderClose(&qlApplet_);
            qlApplet_ = {};
            removeQlRequestFiles();
            removeQlPhotoViewerOverride();
            o.error = std::string(tr("Не удалось запустить hbloader для Homebrew (", "Could not start hbloader for Homebrew (")) +
                      code + ").";
            LOG_WARN("qlaunch: homebrew applet start failed rc=%s", code);
            return o;
        }
        qlAppletActive_ = true;
        qlAppletExitRequested_ = false;
        qlAppletKind_ = QlAppletKind::Homebrew;
        qlAppletPath_ = path;
        exitAfterLaunch_ = false;
        LOG_INFO("qlaunch: homebrew applet started path=%s (applet mode via hbloader)", path.c_str());
        o.ok = true;
        return o;
#else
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
#endif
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
        const int kind = sgdbSnap_.kind;
        const int token = ++sgdbPreviewToken_;
        SgdbJob job;
        job.request = 3;
        job.kind = kind;
        job.assetIndex = assetIndex;
        job.url = asset.thumb.empty() ? asset.url : asset.thumb;
        // Unique per-request temporary names: a superseded download can never
        // race with the next preview over the same file.
        job.tmpPath = std::string(kCoversDir) + "/_preview_" + std::to_string(token) + ".tmp";
        job.finalPath = std::string(kCoversDir) + "/_preview_" + std::to_string(token) + ".img";
        job.previewToken = token;
        startSgdbJob(std::move(job), SgdbPhase::LoadingPreview, 0, kind, assetIndex, token);
    }

    void sgdbApply(const std::string &itemId, int assetIndex) override {
        if (assetIndex < 0 || assetIndex >= static_cast<int>(sgdbSnap_.assets.size())) return;
        const SgdbAsset asset = sgdbSnap_.assets[static_cast<size_t>(assetIndex)];
        const std::string finalPath = customCoverPathForItem(itemId);
        if (finalPath.empty()) return;
        const int kind = sgdbSnap_.kind;
        SgdbJob job;
        job.request = 4;
        job.kind = kind;
        job.assetIndex = assetIndex;
        job.itemId = itemId;
        job.url = asset.url;
        job.finalPath = finalPath;
        job.tmpPath = finalPath + ".tmp";
        startSgdbJob(std::move(job), SgdbPhase::Applying, 0, kind, assetIndex, 0);
    }

    void sgdbCancel() override {
        if (sgdbActive_) __atomic_store_n(&sgdbActive_->cancel->cancelled, 1, __ATOMIC_RELEASE);
    }

    SgdbSnapshot sgdbPoll() override {
        reapSgdbWorker();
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
        int iw = 0, ih = 0, ic = 0;
        if (!stbi_info_from_memory(bytes.data(), static_cast<int>(bytes.size()), &iw, &ih, &ic)) return false;
        if (!desknx::img::dimensionsAllowed(iw, ih)) return false;
        int w = 0, h = 0, ch = 0;
        unsigned char *px = stbi_load_from_memory(bytes.data(), static_cast<int>(bytes.size()), &w, &h, &ch, 4);
        if (!px) return false;
        if (!desknx::img::dimensionsAllowed(w, h)) {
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

    // ----- GitHub release updater -----

    void updateCheck() override {
        cancelAndJoinUpdateWorker();
        cachedReleaseValid_ = false;
        cachedRelease_ = desknx::update::ReleaseInfo{};
        cachedReleaseTick_ = 0;
        UpdateSnapshot base;
        base.currentVersion = DESKNX_VERSION;
        base.phase = UpdatePhase::Checking;
        if (startUpdateWorker(false, std::move(base))) LOG_INFO("update: check requested");
    }

    void updateInstall() override {
        if (updateActive_) return;
        UpdateSnapshot base = updateSnap_;
        base.phase = UpdatePhase::Downloading;
        base.downloaded = 0;
        base.speedBps = 0;
        base.updatedNro = base.updatedNsp = base.updatedHbmenu = base.updatedQlaunch = false;
        base.error.clear();
        base.errorCode.clear();
        if (startUpdateWorker(true, std::move(base))) LOG_INFO("update: install requested");
    }

    void updateCancel() override {
        if (updateActive_) __atomic_store_n(&updateActive_->cancel->cancelled, 1, __ATOMIC_RELEASE);
    }

    UpdateSnapshot updatePoll() override {
        if (updateActive_) {
            UpdateThreadState *st = updateActive_.get();
            if (__atomic_load_n(&st->done, __ATOMIC_ACQUIRE) != 0) {
                threadWaitForExit(&updateThread_);
                threadClose(&updateThread_);
                // Only successful checks populate the install cache. A failed
                // install is not cached, so Retry fetches fresh metadata
                // instead of looping on a removed/renamed asset.
                if (!st->install && st->hasRelease && st->result.phase != UpdatePhase::Error) {
                    cachedRelease_ = st->release;
                    cachedReleaseTick_ = armGetSystemTick();
                    cachedReleaseValid_ = true;
                }
                UpdateSnapshot res = st->result;
                res.revision = ++updateRevision_;
                updateSnap_ = std::move(res);
                updateActive_.reset();
                LOG_INFO("update: job finished phase=%d code=%s", static_cast<int>(updateSnap_.phase),
                         updateSnap_.errorCode.c_str());
            } else {
                const int ph = __atomic_load_n(&st->phase, __ATOMIC_ACQUIRE);
                updateSnap_.phase = static_cast<UpdatePhase>(ph);
                updateSnap_.downloaded = __atomic_load_n(&st->downloaded, __ATOMIC_ACQUIRE);
                updateSnap_.total = __atomic_load_n(&st->total, __ATOMIC_ACQUIRE);
                updateSnap_.speedBps = __atomic_load_n(&st->speedBps, __ATOMIC_ACQUIRE);
            }
        }
        return updateSnap_;
    }

    // ----- DeskNX as the HOME menu (qlaunch replacement package) -----

    HomeMenuState queryHomeMenuState() override {
        HomeMenuState st;
        st.supported = true;
        std::string src;
        if (findQlaunchSource(src)) {
            st.sourceAvailable = true;
            st.sourcePath = src;
        }
        st.targetPresent = pathIsFile(kQlaunchTargetNsp);
        if (st.targetPresent) {
            if (st.sourceAvailable && fileContentEquals(kQlaunchTargetNsp, src)) {
                st.installed = true;
                st.upToDate = true;
            } else if (pathIsFile(kQlFlagPath)) {
                st.installed = true;
                st.upToDate = false;
            }
#ifdef DESKNX_QLAUNCH
            else {
                // This process was started from the override itself; even if the
                // SD marker was lost, it is still our active HOME menu.
                st.installed = true;
                st.upToDate = false;
            }
#endif
        }
        st.hblReady = pathIsFile(std::string(kQlHblDir) + "/main") && pathIsFile(std::string(kQlHblDir) + "/main.npdm") &&
                      pathIsFile(std::string(kQlFontsDir) + "/Inter-Regular.ttf") && pathIsFile(kHbmenuPath);
        return st;
    }

    bool installHomeMenu(std::string &error) override {
        const bool ru = language_ == "ru";
        error.clear();
        std::string src;
        if (!findQlaunchSource(src)) {
            error = pickMsg(ru, "Не найден desknx_qlaunch.nsp в sdmc:/switch/de/ (скопируйте его на SD-карту).",
                            "desknx_qlaunch.nsp was not found in sdmc:/switch/de/ (copy it to the SD card).");
            LOG_WARN("qlaunch: install failed source missing");
            return false;
        }
        if (!validateNspHeaderFile(src)) {
            error = pickMsg(ru, "Файл desknx_qlaunch.nsp повреждён или не является NSP.",
                            "desknx_qlaunch.nsp is invalid or not an NSP.");
            LOG_ERROR("qlaunch: install source invalid %s", src.c_str());
            return false;
        }
        if (!ensureQlDataDirs()) {
            error = pickMsg(ru, "Не удалось создать папку sdmc:/switch/DeskNX/qlaunch.",
                            "Could not create sdmc:/switch/DeskNX/qlaunch.");
            return false;
        }
        if (!prepareQlFonts(ru, error)) return false;
        if (!prepareQlHblAssets(ru, error)) return false;
        if (!prepareQlHbmenuLoader(ru, error)) return false;
        removeQlPhotoViewerOverride();

        const bool flagPresent = pathIsFile(kQlFlagPath);
        const bool targetPresent = pathIsFile(kQlaunchTargetNsp);
        if (targetPresent && !flagPresent && !fileContentEquals(kQlaunchTargetNsp, src)) {
            if (pathIsDirectory(kQlaunchBackupDir) || pathIsFile(kQlaunchBackupDir)) {
                error = pickMsg(ru, "Найдена другая замена HOME-меню; удалите папку atmosphere/contents/0100000000001000 или её .desknx-backup вручную.",
                                "Another HOME menu override was found; remove atmosphere/contents/0100000000001000 or its .desknx-backup manually.");
                LOG_WARN("qlaunch: foreign override and backup both present");
                return false;
            }
            if (rename(kQlaunchTargetDir, kQlaunchBackupDir) != 0) {
                error = pickMsg(ru, "Не удалось сохранить прежнюю замену HOME-меню в .desknx-backup.",
                                "Could not move the previous HOME menu override to .desknx-backup.");
                return false;
            }
            LOG_INFO("qlaunch: previous HOME override saved as %s", kQlaunchBackupDir);
        }
        if (!ensureDirTree(kQlaunchTargetDir)) {
            error = pickMsg(ru, "Не удалось создать папку atmosphere/contents/0100000000001000.",
                            "Could not create atmosphere/contents/0100000000001000.");
            return false;
        }
        uint64_t copied = 0;
        if (!copyFileAtomic(src, std::string(kQlaunchTargetNsp) + ".tmp", kQlaunchTargetNsp, &copied) ||
            !fileContentEquals(kQlaunchTargetNsp, src)) {
            error = pickMsg(ru, "Не удалось записать exefs.nsp HOME-меню на SD-карту.",
                            "Could not write the HOME menu exefs.nsp to the SD card.");
            LOG_ERROR("qlaunch: install copy failed or verification mismatch");
            return false;
        }
        if (!writeTextAtomic(kQlFlagPath, "DeskNX qlaunch\n")) {
            remove(kQlaunchTargetNsp);
            error = pickMsg(ru, "Не удалось записать маркер установки HOME-меню.",
                            "Could not write the HOME menu install marker.");
            return false;
        }
        LOG_INFO("qlaunch: install ok src=%s bytes=%llu", src.c_str(), static_cast<unsigned long long>(copied));
        return true;
    }

    bool restoreHomeMenu(std::string &error) override {
        const bool ru = language_ == "ru";
        error.clear();
        const bool flagPresent = pathIsFile(kQlFlagPath);
        std::string src;
        const bool srcOk = findQlaunchSource(src);
        const bool targetPresent = pathIsFile(kQlaunchTargetNsp);
        const bool matchesSrc = srcOk && targetPresent && fileContentEquals(kQlaunchTargetNsp, src);
        bool hostRunning = false;
#ifdef DESKNX_QLAUNCH
        hostRunning = true; // we are executing from the qlaunch override
#endif
        if (!flagPresent && !matchesSrc && !(hostRunning && targetPresent)) {
            error = pickMsg(ru, "DeskNX не установлен как HOME-меню.",
                            "DeskNX is not installed as the HOME menu.");
            return false;
        }
        if (targetPresent) remove(kQlaunchTargetNsp);
        if (pathIsDirectory(kQlaunchBackupDir)) {
            removeDirTree(kQlaunchTargetDir);
            if (rename(kQlaunchBackupDir, kQlaunchTargetDir) != 0) {
                error = pickMsg(ru, "Не удалось вернуть прежнюю замену HOME-меню из .desknx-backup.",
                                "Could not restore the previous HOME menu override from .desknx-backup.");
                return false;
            }
            LOG_INFO("qlaunch: previous HOME override restored from backup");
        } else {
            remove((std::string(kQlaunchTargetNsp) + ".tmp").c_str());
            rmdir(kQlaunchTargetDir);
        }
        remove(kQlFlagPath);
        removeQlPhotoViewerOverride();
        removeQlRequestFiles();
        LOG_INFO("qlaunch: restore ok");
        return true;
    }

    bool canCachePages(size_t extraBytes) const override {
#ifdef DESKNX_QLAUNCH
        constexpr size_t MiB = 1024u * 1024u;
        const size_t heap = desknxHomeHeapBytes();
        if (heap < 160 * MiB) return false;
        const auto mi = mallinfo();
        const size_t used = size_t(mi.uordblks) + size_t(mi.hblkhd);
        const size_t budget = heap - 64 * MiB;
        return used < budget && extraBytes < budget - used;
#else
        (void)extraBytes;
        return false;
#endif
    }

    bool isHomeMenuHost() const override {
#ifdef DESKNX_QLAUNCH
        return true;
#else
        return false;
#endif
    }

    std::string suspendedHomeAppId() const override {
#ifdef DESKNX_QLAUNCH
        if (qlAppActive_ && qlAppTitleId_ != 0 && qlForeground_ && !qlAppletActive_) {
            return "game:" + hexTitleId(qlAppTitleId_);
        }
#endif
        return "";
    }

    bool closeSuspendedHomeApp(const std::string &expectedId, std::string &error) override {
#ifdef DESKNX_QLAUNCH
        error.clear();
        const std::string current = suspendedHomeAppId();
        if (current.empty()) {
            error = tr("Нет приложения, запущенного в фоне.", "No suspended application is running.");
            LOG_WARN("qlaunch: close suspended app ignored (none active)");
            return false;
        }
        if (!expectedId.empty() && expectedId != current) {
            error = tr("Запущенное приложение изменилось. Откройте меню ещё раз.",
                       "The running application changed. Open the menu again.");
            LOG_WARN("qlaunch: close suspended app mismatch expected=%s current=%s", expectedId.c_str(),
                     current.c_str());
            return false;
        }
        LOG_INFO("qlaunch: closing suspended app by user title=%s", hexTitleId(qlAppTitleId_).c_str());
        qlStopApplication();
        return true;
#else
        (void)expectedId;
        error = tr("Закрытие свёрнутого приложения доступно только в режиме HOME-меню DeskNX.",
                   "Closing a suspended application is available only in DeskNX HOME-menu mode.");
        return false;
#endif
    }

    bool requestSleep() override {
#ifdef DESKNX_QLAUNCH
        LOG_INFO("qlaunch: requestSleep begin");
        const Result rc = appletStartSleepSequence(true);
        logWriteResult(R_SUCCEEDED(rc) ? LogLevel::Info : LogLevel::Warn, "qlaunch: requestSleep", rc);
        if (R_SUCCEEDED(rc)) qlSleeping_ = true;
        return R_SUCCEEDED(rc);
#else
        return false;
#endif
    }

#ifdef DESKNX_QLAUNCH
    void menuHostPoll() override {
        for (int i = 0; i < 32; ++i) {
            u32 msg = 0;
            const Result rc = appletGetMessage(&msg);
            if (R_FAILED(rc)) break;
            qlHandleAppletMessage(msg);
        }
        for (int i = 0; i < 16; ++i) {
            if (!qlHandleGeneralChannel()) break;
        }
        for (int i = 0; i < 8; ++i) {
            AppletApplication req {};
            if (R_FAILED(appletPopLaunchRequestedApplication(&req))) break;
            u64 tid = 0;
            appletApplicationGetApplicationId(&req, &tid);
            appletApplicationClose(&req);
            if (!tid) continue;
            qlPendingLaunch_ = true;
            qlPendingLaunchTitle_ = tid;
            qlPendingLaunchUid_ = {};
            if (accOk_) {
                AccountUid cand {};
                if (R_SUCCEEDED(accountGetPreselectedUser(&cand)) && accountUidIsValid(&cand))
                    qlPendingLaunchUid_ = cand;
                else if (R_SUCCEEDED(accountGetLastOpenedUser(&cand)) && accountUidIsValid(&cand))
                    qlPendingLaunchUid_ = cand;
            }
            LOG_INFO("qlaunch: launch requested title=%s", hexTitleId(tid).c_str());
            if (qlAppletActive_) qlRequestAppletExit("launch-request");
        }
        qlFinishAppletHolderIfDone();
        qlCheckAlbumHandoff();
        if (qlPendingLaunch_ && !qlAppletActive_) {
            const uint64_t tid = qlPendingLaunchTitle_;
            const AccountUid uid = qlPendingLaunchUid_;
            qlPendingLaunch_ = false;
            qlPendingLaunchTitle_ = 0;
            std::string err;
            if (!qlLaunchApplication(tid, uid, err)) LOG_WARN("qlaunch: requested launch failed: %s", err.c_str());
        }
        qlCheckAppFinishedInPump();
        // Safety net: AM may consider us already focused without delivering a
        // ChangeIntoForeground message. Sync the real focus state only when no
        // game/applet owns the screen, or when a game is suspended behind HOME
        // (qlAppActive_ with qlAppSuspended_): while a foreground game is
        // running the applet focus state stays InFocus (stale) and must not
        // feed the render gate.
        const bool canSyncForeground =
            !qlSleeping_ && !qlForeground_ && !qlAppletActive_ && (!qlAppActive_ || qlAppSuspended_);
        if (canSyncForeground && appletGetFocusState() == AppletFocusState_InFocus) {
            LOG_INFO("qlaunch: foreground synced from focus state");
            qlSetForeground(true);
        }
        // Safety net: if AM dropped a foreground request (e.g. right at boot or
        // after a race with a closing applet), ask again once per second instead
        // of staying on a black screen forever. Allowed with no game or with a
        // game suspended behind HOME; a foreground game keeps it off.
        if (canSyncForeground && !qlForeground_) {
            const u64 now = armGetSystemTick();
            const u64 freq = armGetSystemTickFreq();
            const u64 interval = freq ? freq : 19200000ull;
            if (qlFgRequestTick_ == 0 || now - qlFgRequestTick_ >= interval) {
                qlFgRequestTick_ = now;
                const Result frc = appletRequestToGetForeground();
                if (R_FAILED(frc)) logWriteResult(LogLevel::Warn, "qlaunch: foreground retry", frc);
            }
        }
    }

    bool menuHostShouldRender() const override {
        if (qlAppletActive_ || qlSleeping_) return false;
        // Games stay suspended behind the HOME menu, so qlAppActive_ must not
        // block rendering here. Only qlForeground_ gates rendering: the applet
        // focus state stays InFocus (stale) while a foreground game is running,
        // so OR-ing it in here kept qlaunch rendering and presenting frames for
        // the whole game session. The focus-state sync lives in qlInitHost(),
        // qlRequestForeground() and the menuHostPoll() safety net; when a game
        // is suspended behind HOME, HOME/foreground requests set qlForeground_
        // to true, so rendering still resumes as before.
        return qlForeground_;
    }

    void menuHostWaitBackground() override {
        Waiter waiters[5] {};
        s32 n = 0;
        if (Event *ev = appletGetMessageEvent()) {
            if (eventActive(ev)) waiters[n++] = waiterForEvent(ev);
        }
        if (qlGeneralEventOk_ && eventActive(&qlGeneralEvent_)) waiters[n++] = waiterForEvent(&qlGeneralEvent_);
        if (qlAppletActive_ && eventActive(&qlApplet_.StateChangedEvent))
            waiters[n++] = waiterForEvent(&qlApplet_.StateChangedEvent);
        if (qlAppActive_ && appletApplicationActive(&qlApp_) && eventActive(&qlApp_.StateChangedEvent))
            waiters[n++] = waiterForEvent(&qlApp_.StateChangedEvent);
        if (n <= 0) {
            svcSleepThread(100'000'000ULL);
            return;
        }
        s32 idx = -1;
        const Result rc = waitObjects(&idx, waiters, n, 250'000'000ULL);
        if (R_FAILED(rc) && R_VALUE(rc) != KERNELRESULT(TimedOut)) svcSleepThread(20'000'000ULL);
    }
#endif

private:
    const char *tr(const char *ruText, const char *enText) const { return language_ == "ru" ? ruText : enText; }

    StockAppletResult requestQlaunchSam(u32 msg, const char *label) {
#ifdef DESKNX_QLAUNCH
        (void)msg;
        LOG_INFO("platform: %s unavailable (DeskNX is the HOME menu host)", label);
        return StockAppletResult::HomeMenuHost;
#else
        const AppletType type = appletGetAppletType();
        if (type != AppletType_LibraryApplet) {
            LOG_INFO("platform: %s requires applet mode (type=%d)", label, static_cast<int>(type));
            return StockAppletResult::RequiresAppletMode;
        }
        Result rc = 0;
        if (msg == 0x02u) rc = libappletRequestHomeMenu();
        else if (msg == 0x0bu) rc = libappletRequestJumpToSystemUpdate();
        else return StockAppletResult::Unavailable;
        // Returning from stock settings/HOME can take seconds; do not turn that
        // poll gap into a lock-screen wake event.
        skipWakeOnce_ = true;
        logWriteResult(R_SUCCEEDED(rc) ? LogLevel::Info : LogLevel::Warn, label, rc);
        LOG_INFO("platform: %s sams=0x%X result=%d", label, static_cast<unsigned>(msg), R_SUCCEEDED(rc) ? 1 : 0);
        return R_SUCCEEDED(rc) ? StockAppletResult::Opened : StockAppletResult::Unavailable;
#endif
    }

    bool ensureQlDataDirs() {
        return ensureDirTree(kQlDataDir) && ensureDirTree(kQlRomfsDir) && ensureDirTree(kQlFontsDir) &&
               ensureDirTree(kQlHblDir);
    }

#ifdef DESKNX_QLAUNCH
    enum class QlAppletKind : u8 {
        None = 0,
        Homebrew,
        Album,
        Controllers,
        Mii,
        Profile,
    };

    static const char *qlAppletKindName(QlAppletKind kind) {
        switch (kind) {
        case QlAppletKind::None:
            return "none";
        case QlAppletKind::Homebrew:
            return "homebrew";
        case QlAppletKind::Album:
            return "album";
        case QlAppletKind::Controllers:
            return "controllers";
        case QlAppletKind::Mii:
            return "mii";
        case QlAppletKind::Profile:
            return "profile";
        }
        return "unknown";
    }

    void qlCloseAppletHolder() {
        if (appletHolderActive(&qlApplet_)) {
            appletHolderClose(&qlApplet_);
        } else {
            if (eventActive(&qlApplet_.StateChangedEvent)) eventClose(&qlApplet_.StateChangedEvent);
            if (eventActive(&qlApplet_.PopInteractiveOutDataEvent)) eventClose(&qlApplet_.PopInteractiveOutDataEvent);
        }
        qlApplet_ = {};
    }

    bool qlStartStockApplet(AppletId id, QlAppletKind kind, const LibAppletArgs *commonArgs, const void *inData,
                            size_t inDataSize, const void *inData2 = nullptr, size_t inData2Size = 0) {
        const char *kindName = qlAppletKindName(kind);
        if (qlAppletActive_) {
            LOG_WARN("qlaunch: stock applet rejected kind=%s activeKind=%s", kindName,
                     qlAppletKindName(qlAppletKind_));
            return false;
        }
        auto fail = [&](const char *stage, Result rc) {
            qlCloseAppletHolder();
            qlAppletActive_ = false;
            qlAppletExitRequested_ = false;
            qlAppletKind_ = QlAppletKind::None;
            qlAppletPath_.clear();
            LOG_WARN("qlaunch: stock applet start failed kind=%s stage=%s rc=0x%X", kindName, stage,
                     static_cast<unsigned>(rc));
            return false;
        };
        qlCloseAppletHolder();
        const bool album = kind == QlAppletKind::Album;
        // Allow delayed readiness after wake, without two 2-second UI stalls.
        const u64 waitNs = album ? 500'000'000ULL : 2'000'000'000ULL;
        LOG_INFO("qlaunch: stock create begin kind=%s", kindName);
        const u64 createTick = armGetSystemTick();
        Result rc = qlCreateForegroundApplet(qlApplet_, id, waitNs);
        LOG_INFO("qlaunch: stock create_ms=%llu", (unsigned long long)ticksToMs(armGetSystemTick() - createTick));
        if (R_FAILED(rc)) return fail("create", rc);
        LOG_INFO("qlaunch: stock created kind=%s", kindName);
        if (commonArgs) {
            LibAppletArgs args = *commonArgs;
            rc = libappletArgsPush(&args, &qlApplet_);
            if (R_FAILED(rc)) return fail("args", rc);
        }
        if (inData && inDataSize) {
            rc = libappletPushInData(&qlApplet_, inData, inDataSize);
            if (R_FAILED(rc)) return fail("data", rc);
        }
        if (inData2 && inData2Size) {
            rc = libappletPushInData(&qlApplet_, inData2, inData2Size);
            if (R_FAILED(rc)) return fail("data2", rc);
        }
        LOG_INFO("qlaunch: stock start begin kind=%s", kindName);
        const u64 startTick = armGetSystemTick();
        rc = qlStartForegroundApplet(qlApplet_, waitNs);
        LOG_INFO("qlaunch: stock start_ms=%llu", (unsigned long long)ticksToMs(armGetSystemTick() - startTick));
        if (R_FAILED(rc)) return fail("start", rc);
        if (album) albumGuard_.start(ticksToMs(armGetSystemTick()));
        qlAppletActive_ = true;
        qlAppletExitRequested_ = false;
        qlAppletKind_ = kind;
        qlAppletPath_.clear();
        LOG_INFO("qlaunch: stock applet started kind=%s", kindName);
        return true;
    }

    void qlInitHost() {
        removeQlRequestFiles();
        removeQlPhotoViewerOverride();
        qlGeneralEvent_ = {};
        const Result ge = appletGetPopFromGeneralChannelEvent(&qlGeneralEvent_);
        qlGeneralEventOk_ = R_SUCCEEDED(ge);
        if (!qlGeneralEventOk_)
            logWriteResult(LogLevel::Warn, "qlaunch: general channel event unavailable", ge);
        // Keep libnx/AM default RequestToDisplay auto-approval. 1.8.7 switched
        // to manual approval + opaque transition-buffer clears, but launching a
        // title from the HOME menu could then leave the console on a frozen
        // black screen (reported on 1.8.8 with MGR-NX). The default path is the
        // one that worked in 1.8.3-1.8.6; launch step logs below pinpoint any
        // remaining handoff issue.
        LOG_INFO("qlaunch: display handoff mode=default");
        qlForeground_ = false;
        qlFirstForeground_ = false;
        qlSleeping_ = false;
        qlAppActive_ = false;
        qlAppTitleId_ = 0;
        qlAppSuspended_ = false;
        qlAppletActive_ = false;
        qlAppletExitRequested_ = false;
        qlAppletKind_ = QlAppletKind::None;
        qlAppletPath_.clear();
        qlPendingLaunch_ = false;
        qlLifecyclePending_ = 0;
        qlFgRequestTick_ = armGetSystemTick();
        const Result frc = appletRequestToGetForeground();
        logWriteResult(R_FAILED(frc) ? LogLevel::Warn : LogLevel::Info, "qlaunch: initial foreground request", frc);
        // On boot the HOME menu is already the focused applet, so AM may not
        // deliver AppletMessage_ChangeIntoForeground. Without this initial
        // sync qlForeground_ stayed false forever and nothing was rendered
        // (black screen after boot). Trust the real focus state as the baseline.
        const AppletFocusState focus = appletGetFocusState();
        LOG_INFO("qlaunch: initial focus=%d", static_cast<int>(focus));
        if (focus == AppletFocusState_InFocus) qlSetForeground(true);
        LOG_INFO("qlaunch: host ready (Home menu host)");
    }

    void qlShutdownHost() {
        qlCloseAppletHolder();
        qlAppletActive_ = false;
        qlAppletExitRequested_ = false;
        qlAppletKind_ = QlAppletKind::None;
        qlAppletPath_.clear();
        removeQlRequestFiles();
        removeQlPhotoViewerOverride();
        if (qlAppActive_ && appletApplicationActive(&qlApp_)) {
            appletApplicationTerminate(&qlApp_);
            appletApplicationClose(&qlApp_);
            qlApp_ = {};
            qlAppActive_ = false;
        }
        if (qlGeneralEventOk_) {
            eventClose(&qlGeneralEvent_);
            qlGeneralEventOk_ = false;
        }
    }

    void qlSetForeground(bool fg) {
        albumGuard_.observe(!fg, qlSleeping_);
        if (fg && qlSleeping_) {
            // Foreground/focus confirmation can arrive before or instead of the
            // wake applet message. Never leave the render gate stuck in sleep.
            qlSleeping_ = false;
            LOG_INFO("qlaunch: wake flag cleared by foreground");
            if ((qlLifecyclePending_ & LifecycleWake) == 0)
                qlLifecyclePending_ |= LifecycleFocusGained | LifecycleWake;
        }
        if (qlForeground_ == fg) return;
        qlForeground_ = fg;
        if (fg) {
            LOG_INFO("qlaunch: foreground focus=%d", static_cast<int>(appletGetFocusState()));
            if (qlFirstForeground_ && (qlLifecyclePending_ & LifecycleWake) == 0)
                qlLifecyclePending_ |= LifecycleFocusGained;
            qlFirstForeground_ = true;
            qlFgRequestTick_ = armGetSystemTick();
            if (qlAppActive_ && !qlAppletActive_) qlAppSuspended_ = true;
        } else {
            // Drop any unconsumed HOME pulse so it cannot unlock the lock
            // screen later when DeskNX returns to the foreground.
            qlHomePressPending_ = false;
            LOG_INFO("qlaunch: background focus=%d", static_cast<int>(appletGetFocusState()));
            qlLifecyclePending_ |= LifecycleFocusLost;
        }
    }

    void qlRequestForeground(const char *reason) {
        if (qlForeground_) return;
        qlFgRequestTick_ = armGetSystemTick();
        const Result rc = appletRequestToGetForeground();
        char code[24];
        std::snprintf(code, sizeof(code), "0x%X", rc);
        if (R_FAILED(rc)) LOG_WARN("qlaunch: request foreground source=%s rc=%s", reason, code);
        else LOG_INFO("qlaunch: request foreground source=%s ok", reason);
        // AM may accept the request without sending ChangeIntoForeground when
        // this process is already the focused applet (e.g. right after wake).
        if (R_SUCCEEDED(rc) && appletGetFocusState() == AppletFocusState_InFocus) qlSetForeground(true);
    }

    void qlStopApplication() {
        if (qlAppActive_ && appletApplicationActive(&qlApp_)) {
            LOG_INFO("qlaunch: stopping app title=%s", hexTitleId(qlAppTitleId_).c_str());
            const Result reqRc = appletApplicationRequestExit(&qlApp_);
            logWriteResult(R_FAILED(reqRc) ? LogLevel::Warn : LogLevel::Info, "qlaunch: app request exit", reqRc);
            bool finished = R_SUCCEEDED(eventWait(&qlApp_.StateChangedEvent, 3'000'000'000ULL));
            if (!finished) {
                const Result termRc = appletApplicationTerminate(&qlApp_);
                logWriteResult(R_FAILED(termRc) ? LogLevel::Warn : LogLevel::Info, "qlaunch: app terminate", termRc);
                finished = R_SUCCEEDED(eventWait(&qlApp_.StateChangedEvent, 2'000'000'000ULL));
            }
            if (finished && appletApplicationCheckFinished(&qlApp_)) appletApplicationJoin(&qlApp_);
            else LOG_WARN("qlaunch: app did not confirm exit; closing accessor");
            if (appletApplicationActive(&qlApp_)) appletApplicationClose(&qlApp_);
        }
        qlApp_ = {};
        qlAppActive_ = false;
        qlAppTitleId_ = 0;
        qlAppSuspended_ = false;
    }

    bool qlEnsureSaveData(uint64_t titleId, const AccountUid &uid, bool &acceptsUser) {
        acceptsUser = true;
        if (!nsOk_) return true;
        std::unique_ptr<NsApplicationControlData> ctl(new (std::nothrow) NsApplicationControlData());
        if (!ctl) {
            LOG_WARN("qlaunch: out of memory for control data during app launch");
            return false;
        }
        std::memset(ctl.get(), 0, sizeof(NsApplicationControlData));
        u64 actual = 0;
        const Result rc = fetchControlData(titleId, ctl.get(), actual);
        if (R_FAILED(rc) || actual < sizeof(NacpStruct)) {
            LOG_WARN("qlaunch: control data unavailable for save precreation title=%s",
                     hexTitleId(titleId).c_str());
            return false;
        }
        const NacpStruct &nacp = ctl->nacp;
        acceptsUser = nacp.startup_user_account != 0;
        const uint64_t owner = nacp.save_data_owner_id ? nacp.save_data_owner_id : titleId;
        auto ensureSave = [&](uint64_t appId, uint64_t ownerId, const AccountUid &userId, FsSaveDataType type,
                              FsSaveDataSpaceId spaceId, uint64_t size, uint64_t journal) -> bool {
            if (size == 0) return true;
            FsSaveDataAttribute attr {};
            attr.application_id = appId;
            attr.uid = userId;
            attr.system_save_data_id = 0;
            attr.save_data_type = static_cast<u8>(type);
            attr.save_data_rank = FsSaveDataRank_Primary;
            attr.save_data_index = 0;
            FsFileSystem fs {};
            Result grc = fsOpenSaveDataFileSystem(&fs, spaceId, &attr);
            if (R_SUCCEEDED(grc)) {
                fsFsClose(&fs);
                return true;
            }
            FsSaveDataCreationInfo cri {};
            cri.save_data_size = static_cast<s64>(size);
            cri.journal_size = static_cast<s64>(journal);
            cri.available_size = 0x4000;
            cri.owner_id = ownerId;
            cri.flags = 0;
            cri.save_data_space_id = static_cast<u8>(spaceId);
            FsSaveDataMetaInfo meta {};
            meta.size = (type == FsSaveDataType_Bcat) ? 0 : 0x40060;
            meta.type = (type == FsSaveDataType_Bcat) ? FsSaveDataMetaType_None : FsSaveDataMetaType_Thumbnail;
            grc = fsCreateSaveDataFileSystem(&attr, &cri, &meta);
            if (R_FAILED(grc)) {
                logWriteResult(LogLevel::Warn, "qlaunch: create save data", grc);
                return false;
            }
            return true;
        };
        const AccountUid empty {};
        bool ok = true;
        ok &= ensureSave(titleId, owner, uid, FsSaveDataType_Account, FsSaveDataSpaceId_User,
                         nacp.user_account_save_data_size, nacp.user_account_save_data_journal_size);
        ok &= ensureSave(titleId, owner, empty, FsSaveDataType_Device, FsSaveDataSpaceId_User,
                         nacp.device_save_data_size, nacp.device_save_data_journal_size);
        ok &= ensureSave(titleId, owner, empty, FsSaveDataType_Temporary, FsSaveDataSpaceId_Temporary,
                         nacp.temporary_storage_size, 0);
        ok &= ensureSave(titleId, owner, empty, FsSaveDataType_Cache, FsSaveDataSpaceId_User, nacp.cache_storage_size,
                         nacp.cache_storage_journal_size);
        if (nacp.bcat_delivery_cache_storage_size) {
            ok &= ensureSave(titleId, 0x010000000000000CULL, empty, FsSaveDataType_Bcat, FsSaveDataSpaceId_User,
                             nacp.bcat_delivery_cache_storage_size, 0x200000);
        }
        return ok;
    }

    bool qlLaunchApplication(uint64_t titleId, const AccountUid &uidIn, std::string &error) {
        error.clear();
        AccountUid uid = uidIn;
        if (!accountUidIsValid(&uid) && accOk_) {
            AccountUid cand {};
            if (R_SUCCEEDED(accountGetPreselectedUser(&cand)) && accountUidIsValid(&cand)) uid = cand;
            else if (R_SUCCEEDED(accountGetLastOpenedUser(&cand)) && accountUidIsValid(&cand)) uid = cand;
        }
        if (qlAppActive_ && appletApplicationActive(&qlApp_) && qlAppTitleId_ == titleId) {
            LOG_INFO("qlaunch: resume foreground begin title=%s", hexTitleId(titleId).c_str());
            appletUnlockForeground();
            const Result rc = appletApplicationRequestForApplicationToGetForeground(&qlApp_);
            if (R_FAILED(rc)) {
                char code[24];
                std::snprintf(code, sizeof(code), "0x%X", rc);
                error = std::string(tr("Не удалось возобновить игру (", "Could not resume the game (")) + code + ").";
                LOG_WARN("qlaunch: resume app failed rc=%s", code);
                return false;
            }
            qlAppSuspended_ = false;
            LOG_INFO("qlaunch: app resumed title=%s", hexTitleId(titleId).c_str());
            qlSetForeground(false);
            return true;
        }
        if (qlAppActive_) qlStopApplication();

        LOG_INFO("qlaunch: launch app title=%s uid=%s", hexTitleId(titleId).c_str(),
                 accountUidIsValid(&uid) ? hexAccountUid(uid).c_str() : "none");
        bool acceptsUser = true;
        const bool savesOk = qlEnsureSaveData(titleId, uid, acceptsUser);
        if (!savesOk) LOG_WARN("qlaunch: save data precreation incomplete title=%s", hexTitleId(titleId).c_str());
        LOG_INFO("qlaunch: launch save check title=%s ok=%d acceptsUser=%d", hexTitleId(titleId).c_str(),
                 savesOk ? 1 : 0, acceptsUser ? 1 : 0);
        if (nsOk_) {
            const Result touchRc = nsTouchApplication(titleId);
            if (R_FAILED(touchRc)) logWriteResult(LogLevel::Warn, "qlaunch: nsTouchApplication", touchRc);
        }
        qlApp_ = {};
        qlAppTitleId_ = titleId;
        qlAppSuspended_ = false;
        Result rc = appletCreateApplication(&qlApp_, titleId);
        if (R_FAILED(rc)) {
            char code[24];
            std::snprintf(code, sizeof(code), "0x%X", rc);
            error = std::string(tr("Система не смогла создать процесс игры (", "The system could not create the game process (")) +
                    code + ").";
            qlApp_ = {};
            qlAppTitleId_ = 0;
            LOG_WARN("qlaunch: create app failed rc=%s", code);
            return false;
        }
        LOG_INFO("qlaunch: launch created title=%s", hexTitleId(titleId).c_str());
        if (acceptsUser && accountUidIsValid(&uid)) {
            struct PreselectedUserArgument {
                u32 magic;
                u8 isSelected;
                u8 padding[3];
                AccountUid uid;
                u8 unused[0x70];
            } userArg {};
            static_assert(sizeof(userArg) == 0x88);
            userArg.magic = 0xC79497CA;
            userArg.isSelected = 1;
            userArg.uid = uid;
            AppletStorage storage {};
            Result prc = appletCreateStorage(&storage, sizeof(userArg));
            if (R_SUCCEEDED(prc)) {
                prc = appletStorageWrite(&storage, 0, &userArg, sizeof(userArg));
                if (R_SUCCEEDED(prc)) {
                    prc = appletApplicationPushLaunchParameter(&qlApp_,
                                                               AppletLaunchParameterKind_PreselectedUser, &storage);
                } else {
                    appletStorageClose(&storage);
                }
            }
            if (R_SUCCEEDED(prc))
                LOG_INFO("qlaunch: preselected user parameter sent uid=%s", hexAccountUid(uid).c_str());
            else
                logWriteResult(LogLevel::Warn, "qlaunch: preselected user parameter (non-fatal)", prc);
        }
        LOG_INFO("qlaunch: launch start begin title=%s", hexTitleId(titleId).c_str());
        appletUnlockForeground();
        rc = appletApplicationStart(&qlApp_);
        if (R_FAILED(rc)) {
            char code[24];
            std::snprintf(code, sizeof(code), "0x%X", rc);
            error = std::string(tr("Система не смогла запустить игру (", "The system could not start the game (")) + code + ").";
            LOG_WARN("qlaunch: app start failed rc=%s", code);
            if (appletApplicationActive(&qlApp_)) appletApplicationClose(&qlApp_);
            qlApp_ = {};
            qlAppTitleId_ = 0;
            return false;
        }
        LOG_INFO("qlaunch: launch started title=%s", hexTitleId(titleId).c_str());
        LOG_INFO("qlaunch: launch foreground request begin title=%s", hexTitleId(titleId).c_str());
        rc = appletApplicationRequestForApplicationToGetForeground(&qlApp_);
        if (R_FAILED(rc)) {
            char code[24];
            std::snprintf(code, sizeof(code), "0x%X", rc);
            error = std::string(tr("Игра запущена, но система не передала ей экран (", "The game started but the system did not give it the screen (")) +
                    code + ").";
            LOG_WARN("qlaunch: request app foreground failed rc=%s", code);
            appletApplicationTerminate(&qlApp_);
            (void)eventWait(&qlApp_.StateChangedEvent, 1'500'000'000ULL);
            if (appletApplicationActive(&qlApp_)) appletApplicationClose(&qlApp_);
            qlApp_ = {};
            qlAppTitleId_ = 0;
            return false;
        }
        qlAppActive_ = true;
        qlAppSuspended_ = false;
        LOG_INFO("qlaunch: launch foreground request ok title=%s", hexTitleId(titleId).c_str());
        LOG_INFO("qlaunch: app started title=%s uid=%s", hexTitleId(titleId).c_str(),
                 accountUidIsValid(&uid) ? hexAccountUid(uid).c_str() : "none");
        qlSetForeground(false);
        LOG_INFO("qlaunch: launch done title=%s", hexTitleId(titleId).c_str());
        return true;
    }

    void qlRequestAppletExit(const char *reason) {
        albumGuard_.reset();
        if (!qlAppletActive_ || qlAppletExitRequested_) return;
        qlAppletExitRequested_ = true;
        LOG_INFO("qlaunch: applet exit request kind=%s reason=%s", qlAppletKindName(qlAppletKind_), reason);
        const Result rc = appletHolderRequestExitOrTerminate(&qlApplet_, 500'000'000ULL);
        logWriteResult(R_FAILED(rc) ? LogLevel::Warn : LogLevel::Info, "qlaunch: applet exit request", rc);
        if (R_FAILED(rc)) {
            // A failed RequestExit must not latch the exit flag: allow another
            // HOME/launch request to retry, and try a direct terminate fallback.
            qlAppletExitRequested_ = false;
            const Result termRc = appletHolderTerminate(&qlApplet_);
            logWriteResult(R_FAILED(termRc) ? LogLevel::Warn : LogLevel::Info, "qlaunch: applet terminate fallback",
                           termRc);
            if (R_SUCCEEDED(termRc)) qlAppletExitRequested_ = true;
        }
    }

    void qlStartSleep(const char *why) {
        if (qlSleeping_) return;
        qlSleeping_ = true;
        albumGuard_.reset();
        LOG_INFO("qlaunch: sleep sequence source=%s", why);
        const Result rc = appletStartSleepSequence(true);
        logWriteResult(R_FAILED(rc) ? LogLevel::Warn : LogLevel::Info, "qlaunch: StartSleepSequence", rc);
        if (R_FAILED(rc)) qlSleeping_ = false;
    }

    void qlHandleHomeRequest(const char *source) {
        LOG_INFO("qlaunch: home request source=%s", source);
        if (qlForeground_ && !qlSleeping_ && !qlAppletActive_) {
            // HOME while DeskNX is already the foreground HOME menu: expose a
            // one-frame button pulse so it can unlock a passwordless lock screen.
            qlHomePressPending_ = true;
        }
        if (qlSleeping_) {
            qlSleeping_ = false;
            qlLifecyclePending_ |= LifecycleFocusGained | LifecycleWake;
            if (!qlForeground_) qlRequestForeground(source);
            return;
        }
        if (qlAppletActive_) {
            qlRequestAppletExit(source);
            return;
        }
        // HOME pressed while a game is in the foreground: mark it suspended so
        // the menuHostPoll safety nets may retry foreground delivery even if
        // the first ChangeIntoForeground is lost before qlSetForeground(true).
        if (qlAppActive_) qlAppSuspended_ = true;
        if (!qlForeground_) qlRequestForeground(source);
    }

    void qlHandleAppletMessage(uint32_t msg) {
        LOG_INFO("qlaunch: applet msg=%u focus=%d", msg, static_cast<int>(appletGetFocusState()));
        appletProcessMessage(msg); // updates libnx focus/operation/performance caches; ExitRequest return ignored
        if (msg == AppletMessage_FocusStateChanged)
            albumGuard_.observe(appletGetFocusState() != AppletFocusState_InFocus, qlSleeping_);
        switch (msg) {
        case 1: // ChangeIntoForeground
            qlSetForeground(true);
            break;
        case 2: // ChangeIntoBackground
            qlSetForeground(false);
            break;
        case 20: // HOME / menu request
            qlHandleHomeRequest("applet-message");
            break;
        case 22:
        case 27:
        case 28:
        case 29:
        case 32:
            qlStartSleep("applet-message");
            break;
        case 26: // wake/resume after sleep
            if (qlSleeping_) {
                qlSleeping_ = false;
                qlLifecyclePending_ |= LifecycleFocusGained | LifecycleWake;
                LOG_INFO("qlaunch: wake foreground=%d focus=%d", qlForeground_ ? 1 : 0,
                         static_cast<int>(appletGetFocusState()));
                if (!qlForeground_) qlRequestForeground("wake");
            }
            break;
        case 4:
            LOG_WARN("qlaunch: ignored applet ExitRequest");
            break;
        default:
            break;
        }
    }

    bool qlHandleGeneralChannel() {
        AppletStorage st {};
        if (R_FAILED(appletPopFromGeneralChannel(&st))) return false;
        struct Header {
            u32 magic;
            u32 version;
            u32 msg;
            u32 reserved;
        } hdr {};
        s64 sz = 0;
        appletStorageGetSize(&st, &sz);
        if (sz >= static_cast<s64>(sizeof(hdr))) appletStorageRead(&st, 0, &hdr, sizeof(hdr));
        appletStorageClose(&st);
        if (hdr.magic != 0x534D4153u) return true;
        LOG_INFO("qlaunch: general channel msg=%u", hdr.msg);
        switch (hdr.msg) {
        case 2: // RequestToHome
            qlHandleHomeRequest("general-home");
            break;
        case 3: // RequestToSleep
            qlStartSleep("general-channel");
            break;
        case 5: { // RequestToShutdown
            LOG_INFO("qlaunch: shutdown requested via general channel");
            const Result rc = appletStartShutdownSequence();
            logWriteResult(R_FAILED(rc) ? LogLevel::Warn : LogLevel::Info, "qlaunch: StartShutdownSequence", rc);
            break;
        }
        case 6: { // RequestToReboot
            LOG_INFO("qlaunch: reboot requested via general channel");
            const Result rc = appletStartRebootSequence();
            logWriteResult(R_FAILED(rc) ? LogLevel::Warn : LogLevel::Info, "qlaunch: StartRebootSequence", rc);
            break;
        }
        default:
            break;
        }
        return true;
    }

    void qlCheckAlbumHandoff() {
        if (!qlAppletActive_ || qlAppletKind_ != QlAppletKind::Album) return;
        albumGuard_.observe(!qlForeground_, qlSleeping_);
        using Action = desknx::album::Guard::Action;
        switch (albumGuard_.poll(ticksToMs(armGetSystemTick()))) {
        case Action::None: return;
        case Action::ExitPending: LOG_WARN("qlaunch: album exit pending"); return;
        case Action::GiveUp: LOG_WARN("qlaunch: album recovery exhausted; waiting for HOME or exit"); return;
        case Action::Probe: break;
        }
        // Recheck AM directly: libnx's focus cache may be stale. Never force
        // termination on elapsed time alone. HOME remains available for exit.
        Service *getter = appletGetServiceSession_CommonStateGetter();
        if (!getter || !serviceIsActive(getter)) {
            LOG_WARN("qlaunch: album focus service unavailable");
            return;
        }
        serviceAssumeDomain(getter);
        u8 focus = 0;
        const Result rc = serviceDispatchOut(getter, 9, focus);
        LOG_WARN("qlaunch: album handoff unconfirmed focus=%u rc=0x%X", unsigned(focus), unsigned(rc));
        if (R_FAILED(rc)) return;
        if (focus != AppletFocusState_InFocus) { albumGuard_.reset(); return; }
        if (appletHolderCheckFinished(&qlApplet_)) return;
        const Result exitRc = appletHolderRequestExit(&qlApplet_);
        logWriteResult(LogLevel::Warn, "qlaunch: album recovery request", exitRc);
        if (R_SUCCEEDED(exitRc)) {
            albumGuard_.exitAccepted();
            qlLifecyclePending_ |= LifecycleAlbumFailed;
        }
    }

    void qlFinishAppletHolderIfDone() {
        if (!qlAppletActive_) return;
        if (!appletHolderCheckFinished(&qlApplet_)) return;
        appletHolderJoin(&qlApplet_);
        const auto reason = appletHolderGetExitReason(&qlApplet_);
        albumGuard_.reset();
        LOG_INFO("qlaunch: applet result kind=%s reason=%d", qlAppletKindName(qlAppletKind_), int(reason));
        if (qlAppletKind_ == QlAppletKind::Album && !qlAppletExitRequested_ &&
            (reason == LibAppletExitReason_Unexpected || reason == LibAppletExitReason_Abnormal))
            qlLifecyclePending_ |= LifecycleAlbumFailed;
        appletHolderClose(&qlApplet_);
        qlApplet_ = {};
        qlAppletActive_ = false;
        const bool exitReq = qlAppletExitRequested_;
        qlAppletExitRequested_ = false;
        const QlAppletKind kind = qlAppletKind_;
        if (kind == QlAppletKind::Homebrew) {
            removeQlRequestFiles();
            removeQlPhotoViewerOverride();
        }
        LOG_INFO("qlaunch: applet finished kind=%s path=%s exitRequested=%d", qlAppletKindName(kind),
                 qlAppletPath_.c_str(), exitReq ? 1 : 0);
        qlAppletKind_ = QlAppletKind::None;
        qlAppletPath_.clear();
        if (!qlForeground_ && !qlPendingLaunch_) qlRequestForeground("applet-finished");
    }

    void qlCheckAppFinishedInPump() {
        if (!qlAppActive_ || !appletApplicationActive(&qlApp_)) return;
        if (!appletApplicationCheckFinished(&qlApp_)) return;
        appletApplicationJoin(&qlApp_);
        appletApplicationClose(&qlApp_);
        qlApp_ = {};
        qlAppActive_ = false;
        const uint64_t finishedId = qlAppTitleId_;
        qlAppTitleId_ = 0;
        qlAppSuspended_ = false;
        LOG_INFO("qlaunch: app finished title=%s", hexTitleId(finishedId).c_str());
        if (!qlAppletActive_) qlRequestForeground("app-finished");
    }
#endif

    std::string resourceRoot_ = "romfs:/";
#ifdef DESKNX_QLAUNCH
    AppletApplication qlApp_ {};
    bool qlAppActive_ = false;
    uint64_t qlAppTitleId_ = 0;
    bool qlAppSuspended_ = false;
    AppletHolder qlApplet_ {};
    bool qlAppletActive_ = false;
    desknx::album::Guard albumGuard_;
    bool qlAppletExitRequested_ = false;
    QlAppletKind qlAppletKind_ = QlAppletKind::None;
    std::string qlAppletPath_;
    Event qlGeneralEvent_ {};
    bool qlGeneralEventOk_ = false;
    bool qlForeground_ = false;
    bool qlFirstForeground_ = false;
    u64 qlFgRequestTick_ = 0;
    bool qlSleeping_ = false;
    uint32_t qlLifecyclePending_ = 0;
    bool qlHomePressPending_ = false;
    bool qlPendingLaunch_ = false;
    uint64_t qlPendingLaunchTitle_ = 0;
    AccountUid qlPendingLaunchUid_ {};
#endif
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
    DnsSettingsInfo dnsCache_;
    PadState pad_ {};
    bool touchActive_ = false;
    u32 touchFinger_ = 0;
    float lastTouchX_ = 0.0f;
    float lastTouchY_ = 0.0f;
    AppletFocusState lastFocusState_ = AppletFocusState_InFocus;
    AppletOperationMode lastOperationMode_ = AppletOperationMode_Handheld;
    ApmPerformanceMode lastPerfMode_ = ApmPerformanceMode_Normal;
    u64 lastPollTick_ = 0;
    bool pollTickValid_ = false;
    bool skipWakeOnce_ = false;

    using GameCacheEntry = desknx::switchcache::GameCacheRow;
    using NroCacheEntry = desknx::switchcache::NroCacheRow;
    struct PendingDir {
        std::string path;
        int depth = 0;
    };
    using NroFileEntry = desknx::switchcache::NroFileRow;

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
            pos = nl + 1;
            ++lines;
            std::string key;
            GameCacheEntry e;
            if (desknx::switchcache::parseGameCacheLine(line, key, e)) gameCache_[key] = std::move(e);
        }
        LOG_INFO("scanGames: cache loaded entries=%zu", gameCache_.size());
    }

    bool writeGameCache() {
        ensureCacheDirs();
        std::string out;
        out.reserve(gameCache_.size() * 96 + 32);
        for (const auto &kv : gameCache_) out += desknx::switchcache::formatGameCacheLine(kv.first, kv.second);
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
            pos = nl + 1;
            ++lines;
            std::string key;
            NroCacheEntry e;
            if (desknx::switchcache::parseNroCacheLine(line, key, e)) nroCache_[key] = std::move(e);
        }
        LOG_INFO("scanHomebrew: cache loaded entries=%zu", nroCache_.size());
    }

    bool writeNroCache() {
        ensureCacheDirs();
        std::string out;
        out.reserve(nroCache_.size() * 128 + 32);
        for (const auto &kv : nroCache_) out += desknx::switchcache::formatNroCacheLine(kv.first, kv.second);
        if (!writeFileSynced(kNroCacheTmp, out)) return false;
        remove(kNroCachePath);
        return rename(kNroCacheTmp, kNroCachePath) == 0;
    }

    bool loadNroFileList(std::vector<NroFileEntry> &out) {
        std::string data;
        if (!readWholeFile(kNroFilesCachePath, data)) return false;
        return desknx::switchcache::parseNroFileListText(data, out, desknx::nro_scan::MaxFiles);
    }

    bool writeNroFileList(const std::vector<NroFileEntry> &files) {
        ensureCacheDirs();
        const std::string out = desknx::switchcache::formatNroFileListText(files);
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

    void reapSgdbWorker() {
        if (!sgdbActive_) {
            sgdbThreadRunning_ = false;
            return;
        }
        if (__atomic_load_n(&sgdbActive_->done, __ATOMIC_ACQUIRE) == 0) return;
        threadWaitForExit(&sgdbThread_);
        threadClose(&sgdbThread_);
        sgdbSnap_ = sgdbActive_->result;
        sgdbActive_.reset();
        sgdbThreadRunning_ = false;
    }

    void cancelAndJoinSgdbWorker() {
        if (!sgdbActive_) {
            sgdbThreadRunning_ = false;
            return;
        }
        __atomic_store_n(&sgdbActive_->cancel->cancelled, 1, __ATOMIC_RELEASE);
        threadWaitForExit(&sgdbThread_);
        threadClose(&sgdbThread_);
        sgdbActive_.reset();
        sgdbThreadRunning_ = false;
        LOG_INFO("platform: sgdb worker stopped");
    }

    static void updateThreadEntry(void *arg) {
        auto *state = static_cast<UpdateThreadState *>(arg);
        runUpdateJob(state);
        __atomic_store_n(&state->done, 1, __ATOMIC_RELEASE);
    }

    void cancelAndJoinUpdateWorker() {
        if (!updateActive_) return;
        __atomic_store_n(&updateActive_->cancel->cancelled, 1, __ATOMIC_RELEASE);
        threadWaitForExit(&updateThread_);
        threadClose(&updateThread_);
        updateActive_.reset();
        LOG_INFO("update: worker stopped");
    }

    bool startUpdateWorker(bool install, UpdateSnapshot base) {
        base.revision = ++updateRevision_;
        if (!ensureSgdbNetwork()) {
            base.phase = UpdatePhase::Error;
            base.errorCode = "network";
            base.error = "Network unavailable";
            base.revision = ++updateRevision_;
            updateSnap_ = std::move(base);
            return false;
        }
        auto state = std::make_shared<UpdateThreadState>();
        state->install = install;
        state->phase = static_cast<int>(install ? UpdatePhase::Downloading : UpdatePhase::Checking);
        if (install) {
            if (cachedReleaseValid_) {
                const u64 freq = armGetSystemTickFreq() ? armGetSystemTickFreq() : 19200000ull;
                const u64 now = armGetSystemTick();
                const bool fresh = desknx::update::releaseCacheFresh(now, cachedReleaseTick_, freq,
                                                                     desknx::update::kReleaseCacheTtlSeconds);
                const bool usable = fresh && desknx::update::releaseInfoUsableForInstall(cachedRelease_, DESKNX_VERSION);
                const uint64_t ageS = fresh && now >= cachedReleaseTick_ ? (now - cachedReleaseTick_) / freq : 0;
                if (usable) {
                    state->release = cachedRelease_;
                    state->hasRelease = true;
                    LOG_INFO("update: install cache hit version=%s age_s=%llu", state->release.version.c_str(),
                             static_cast<unsigned long long>(ageS));
                } else {
                    LOG_INFO("update: install cache miss fresh=%d usable=%d", fresh ? 1 : 0, usable ? 1 : 0);
                }
                // Consume the cache on any install attempt: Retry after an
                // install error fetches fresh metadata instead of reusing a
                // possibly stale asset URL.
                cachedReleaseValid_ = false;
                cachedRelease_ = desknx::update::ReleaseInfo{};
                cachedReleaseTick_ = 0;
            } else {
                LOG_INFO("update: install cache miss reason=none");
            }
        }
        Result launchRc = 0;
        auto tryStart = [&](int cpuid, int prio) -> bool {
            std::memset(&updateThread_, 0, sizeof(updateThread_));
            Result rc = threadCreate(&updateThread_, &SwitchPlatform::updateThreadEntry, state.get(),
                                     gUpdateThreadStack, sizeof(gUpdateThreadStack), prio, cpuid);
            if (R_SUCCEEDED(rc)) {
                rc = threadStart(&updateThread_);
                if (R_FAILED(rc)) {
                    threadClose(&updateThread_);
                    std::memset(&updateThread_, 0, sizeof(updateThread_));
                }
            }
            launchRc = rc;
            return R_SUCCEEDED(rc);
        };
        // Run the network worker on core 1 when the process core mask allows
        // it (hbloader allows cores 0-2 in applet and application modes), so
        // the 60 Hz update overlay on core 0 cannot starve it. If core 1 is
        // denied, fall back to the default core at 0x30 and boost to 0x2A only
        // around each curl_easy_perform (begin/done callbacks); the done
        // callback restores 0x30 before fflush/fsync/fclose/hash/validation.
        // Set the priority fields before threadStart (worker reads them only).
        if (tryStart(1, 0x30)) {
            LOG_INFO("update: worker core=1 prio=0x30");
        } else {
            const Result core1Rc = launchRc;
            state->boostPrio = 0x2A;
            state->restorePrio = 0x30;
            if (tryStart(-2, 0x30)) {
                LOG_WARN("update: worker core=default prio=0x30 network_boost=0x2A (core1 rc=0x%08X)", core1Rc);
            } else {
                state->boostPrio = -1;
                state->restorePrio = -1;
            }
        }
        if (R_FAILED(launchRc)) {
            base.phase = UpdatePhase::Error;
            base.errorCode = "worker_start_failed";
            base.error = "Could not start update worker";
            base.revision = ++updateRevision_;
            updateSnap_ = std::move(base);
            logWriteResult(LogLevel::Warn, "update: worker start failed", launchRc);
            return false;
        }
        updateActive_ = state;
        updateSnap_ = std::move(base);
        return true;
    }

    bool startSgdbJob(SgdbJob job, SgdbPhase phase, uint64_t, int kind, int assetIndex, int previewToken) {
        // Supersede semantics: a new request cancels and reaps any previous
        // worker before touching shared state, instead of rejecting the user.
        cancelAndJoinSgdbWorker();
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
        st.error.clear();
        st.errorCode.clear();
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
            sgdbSnap_.errorCode = "network_unavailable";
            return false;
        }
        auto state = std::make_shared<SgdbThreadState>();
        state->job = std::move(job);
        state->job.revision = sgdbSnap_.revision;
        state->matches = sgdbSnap_.matches;
        state->assets = sgdbSnap_.assets;
        state->previewPath = sgdbSnap_.previewPath;
        state->ru = (language_ == "ru");
        Result rc = threadCreate(&sgdbThread_, &SwitchPlatform::sgdbThreadEntry, state.get(), gSgdbThreadStack,
                                 sizeof(gSgdbThreadStack), 0x30, -2);
        if (R_SUCCEEDED(rc)) {
            sgdbActive_ = state;
            sgdbThreadRunning_ = true;
            rc = threadStart(&sgdbThread_);
        }
        if (R_FAILED(rc)) {
            if (sgdbActive_) {
                threadClose(&sgdbThread_);
                sgdbActive_.reset();
            }
            sgdbThreadRunning_ = false;
            sgdbSnap_.phase = SgdbPhase::Error;
            sgdbSnap_.error = tr("Не удалось запустить сетевой поток", "Could not start network worker");
            sgdbSnap_.errorCode = "worker_start_failed";
            logWriteResult(LogLevel::Warn, "platform: sgdb thread start failed", rc);
            return false;
        }
        LOG_INFO("platform: sgdb worker started request=%d revision=%llu", state->job.request,
                 static_cast<unsigned long long>(state->job.revision));
        return true;
    }

    static void sgdbThreadEntry(void *arg) {
        auto *state = static_cast<SgdbThreadState *>(arg);
        runSgdbJob(state);
        __atomic_store_n(&state->done, 1, __ATOMIC_RELEASE);
    }

    static bool sgdbShouldCancel(void *ctx) {
        auto *token = static_cast<SgdbCancelToken *>(ctx);
        return token && __atomic_load_n(&token->cancelled, __ATOMIC_ACQUIRE) != 0;
    }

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

    static void runSgdbJob(SgdbThreadState *state) {
        const SgdbJob &job = state->job;
        const bool ru = state->ru;
        void *cancelCtx = state->cancel.get();
        const u64 started = armGetSystemTick();
        SgdbSnapshot res;
        res.request = job.request;
        res.kind = job.kind;
        res.assetIndex = job.assetIndex;
        res.previewToken = job.previewToken;
        res.revision = job.revision;
        res.matches = state->matches;
        res.assets = state->assets;
        res.previewPath = state->previewPath;
        std::string err;
        auto setError = [&](const std::string &raw, const char *overrideCode = nullptr) {
            res.phase = SgdbPhase::Error;
            res.error = localizedSgdbError(raw, ru);
            res.errorCode = overrideCode ? overrideCode : sgdbErrorCodeFor(raw);
        };
        auto cancelledNow = [&]() { return sgdbShouldCancel(cancelCtx); };

        if (job.request == 1) {
            std::vector<desknx::steamgriddb::GameResult> games;
            if (desknx::steamgriddb::searchGames(job.apiKey, job.title, games, err, &sgdbShouldCancel, cancelCtx) &&
                !cancelledNow()) {
                res.matches.clear();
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
                setError(err.empty() ? "Request cancelled" : err);
            }
        } else if (job.request == 2) {
            std::vector<desknx::steamgriddb::ArtworkAsset> assets;
            const auto kind = job.kind == 1 ? desknx::steamgriddb::ArtworkKind::Hero
                                             : desknx::steamgriddb::ArtworkKind::Grid;
            LOG_INFO("sgdb: assets request game=%llu kind=%d", static_cast<unsigned long long>(job.gameId), job.kind);
            if (desknx::steamgriddb::fetchAssets(job.apiKey, job.gameId, kind, assets, err, &sgdbShouldCancel,
                                                 cancelCtx) &&
                !cancelledNow()) {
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
                LOG_INFO("sgdb: assets kind=%d count=%zu", job.kind, res.assets.size());
            } else {
                setError(err.empty() ? "Request cancelled" : err);
            }
        } else if (job.request == 3) {
            ensureCacheDirs();
            remove(job.tmpPath.c_str());
            if (desknx::steamgriddb::downloadImage(job.url, job.tmpPath, err, &sgdbShouldCancel, cancelCtx) &&
                !cancelledNow()) {
                remove(job.finalPath.c_str());
                if (rename(job.tmpPath.c_str(), job.finalPath.c_str()) == 0) {
                    res.previewPath = job.finalPath;
                    res.phase = SgdbPhase::PreviewReady;
                } else {
                    remove(job.tmpPath.c_str());
                    setError("Cannot save preview", "save_failed");
                }
            } else {
                remove(job.tmpPath.c_str());
                setError(err.empty() ? "Request cancelled" : err);
            }
        } else if (job.request == 4) {
            ensureCacheDirs();
            remove(job.tmpPath.c_str());
            bool ok = desknx::steamgriddb::downloadImage(job.url, job.tmpPath, err, &sgdbShouldCancel, cancelCtx);
            if (ok && !fileLooksLikeImage(job.tmpPath)) {
                err.clear();
                ok = false;
            }
            if (ok && !cancelledNow()) {
                remove(job.finalPath.c_str());
                if (rename(job.tmpPath.c_str(), job.finalPath.c_str()) == 0) {
                    res.phase = SgdbPhase::Applied;
                    LOG_INFO("sgdb: cover applied %s", job.itemId.c_str());
                } else {
                    remove(job.tmpPath.c_str());
                    setError("Could not save the cover", "save_failed");
                }
            } else {
                remove(job.tmpPath.c_str());
                if (err.empty() && !cancelledNow()) {
                    setError("File is not PNG/JPEG", "image_invalid");
                } else {
                    setError(err.empty() ? "Request cancelled" : err);
                }
            }
        } else {
            setError("Invalid SteamGridDB request", "bad_request");
        }

        const u64 durationMs = ticksToMs(armGetSystemTick() - started);
        if (res.phase == SgdbPhase::Error) {
            LOG_WARN("sgdb: stage=%d request=%d code=%s failed: %s ms=%llu", res.request == 1 ? 0 : res.request == 2 ? 1 : res.request == 3 ? 2 : 3,
                     res.request, res.errorCode.c_str(), res.error.c_str(), static_cast<unsigned long long>(durationMs));
        } else {
            LOG_INFO("sgdb: stage=%d request=%d done ms=%llu", res.request == 1 ? 0 : res.request == 2 ? 1 : res.request == 3 ? 2 : 3,
                     res.request, static_cast<unsigned long long>(durationMs));
            if (res.request == 3) LOG_INFO("sgdb: preview ready token=%d", res.previewToken);
        }
        state->result = std::move(res);
    }

    HidSixAxisSensorHandle sixHandheld_ {};
    HidSixAxisSensorHandle sixFullKey_ {};
    bool sixHandheldOk_ = false;
    bool sixFullKeyOk_ = false;

    SgdbSnapshot sgdbSnap_;
    std::shared_ptr<SgdbThreadState> sgdbActive_;
    Thread sgdbThread_ {};
    bool sgdbThreadRunning_ = false;
    bool sgdbSocketInited_ = false;
    bool sgdbCurlInited_ = false;
    int sgdbPreviewToken_ = 0;
    uint64_t sgdbRevision_ = 0;

    UpdateSnapshot updateSnap_;
    desknx::update::ReleaseInfo cachedRelease_;
    uint64_t cachedReleaseTick_ = 0;
    bool cachedReleaseValid_ = false;
    std::shared_ptr<UpdateThreadState> updateActive_;
    Thread updateThread_ {};
    uint64_t updateRevision_ = 0;

    std::vector<ConsoleProfile> profiles_;
    bool profilesLoaded_ = false;
};

} // namespace

bool desknxQlaunchLoaderHandoff() {
#ifndef DESKNX_QLAUNCH
    u64 myPid = 0;
    svcGetProcessId(&myPid, CUR_PROCESS_HANDLE);
    std::string pidText;
    if (readSmallText(kQlChainPidPath, pidText) && !pidText.empty()) {
        char *end = nullptr;
        const unsigned long long recorded = std::strtoull(pidText.c_str(), &end, 10);
        if (end && *end == '\0' && recorded == static_cast<unsigned long long>(myPid)) {
            remove(kQlChainPidPath);
            remove(kQlNextPath);
            LOG_INFO("qlaunch: homebrew finished; loader returns to HOME menu");
            svcExitProcess();
            return true;
        }
    }
    std::string next;
    if (readSmallText(kQlNextPath, next)) {
        struct stat st {};
        const bool validPath = isValidHomebrewPath(next) && next != kHbmenuPath && next.find("..") == std::string::npos;
        if (validPath && stat(next.c_str(), &st) == 0 && S_ISREG(st.st_mode) && st.st_size > 0) {
            if (writeTextAtomic(kQlChainPidPath, std::to_string(myPid) + "\n")) {
                const std::string args = "\"" + next + "\"";
                const Result rc = envSetNextLoad(next.c_str(), args.c_str());
                if (R_SUCCEEDED(rc)) {
                    remove(kQlNextPath);
                    LOG_INFO("qlaunch: loader chain-loading %s", next.c_str());
                    return true;
                }
                logWriteResult(LogLevel::Warn, "qlaunch: loader envSetNextLoad failed", rc);
                remove(kQlChainPidPath);
            }
        } else {
            LOG_WARN("qlaunch: loader request invalid (%s)", next.c_str());
        }
        remove(kQlNextPath);
        remove(kQlChainPidPath);
        LOG_WARN("qlaunch: loader exits after failed request");
        svcExitProcess();
        return true;
    }
#endif
    return false;
}

std::unique_ptr<Platform> createPlatform() { return std::unique_ptr<Platform>(new SwitchPlatform()); }
