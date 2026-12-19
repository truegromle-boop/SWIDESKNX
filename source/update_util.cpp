#include "update_util.h"

#define JSON_NOEXCEPTION
#include "../vendor/json.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <vector>

namespace desknx::update {
namespace {

constexpr const char *kReleaseDownloadPrefix = "https://github.com/truegromle-boop/SWIDESKNX/releases/download/";
constexpr const char *kReleasePagePrefix = "https://github.com/truegromle-boop/SWIDESKNX/releases/";

std::string trim(const std::string &s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) --b;
    return s.substr(a, b - a);
}

bool startsWith(const std::string &s, const char *prefix) {
    const size_t n = std::strlen(prefix);
    return s.size() >= n && s.compare(0, n, prefix) == 0;
}

bool isHex64(const std::string &s) {
    if (s.size() != 64) return false;
    for (char c : s) {
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) return false;
    }
    return true;
}

std::string lowerHex(std::string s) {
    for (char &c : s) {
        if (c >= 'A' && c <= 'F') c = static_cast<char>(c - 'A' + 'a');
    }
    return s;
}

bool jsonString(const nlohmann::json &obj, const char *key, std::string &out) {
    if (!obj.is_object()) return false;
    const auto it = obj.find(key);
    if (it == obj.end() || !it->is_string()) return false;
    out = it->get<std::string>();
    return true;
}

// Parses an optional GitHub asset "digest" field: "sha256:<64 hex>" or null/absent.
bool parseDigest(const nlohmann::json &asset, std::string &outHex, std::string &error) {
    outHex.clear();
    const auto it = asset.find("digest");
    if (it == asset.end() || it->is_null()) return true;
    if (!it->is_string()) {
        error = "invalid asset digest";
        return false;
    }
    const std::string raw = it->get<std::string>();
    if (raw.empty()) return true;
    if (raw.size() != 7 + 64 || raw.compare(0, 7, "sha256:") != 0) {
        error = "unsupported asset digest";
        return false;
    }
    const std::string hex = raw.substr(7);
    if (!isHex64(hex)) {
        error = "invalid asset digest";
        return false;
    }
    outHex = lowerHex(hex);
    return true;
}

// ----- SHA-256 (FIPS 180-4) ---------------------------------------------------

constexpr uint32_t kShaK[64] = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
    0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
    0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
    0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
    0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
    0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
    0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
    0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u,
};

inline uint32_t rotr(uint32_t x, unsigned n) { return (x >> n) | (x << (32u - n)); }

void sha256Transform(uint32_t state[8], const uint8_t block[64]) {
    uint32_t w[64];
    for (int i = 0; i < 16; ++i) {
        w[i] = (static_cast<uint32_t>(block[i * 4]) << 24) | (static_cast<uint32_t>(block[i * 4 + 1]) << 16) |
               (static_cast<uint32_t>(block[i * 4 + 2]) << 8) | static_cast<uint32_t>(block[i * 4 + 3]);
    }
    for (int i = 16; i < 64; ++i) {
        const uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
        const uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = state[0], b = state[1], c = state[2], d = state[3];
    uint32_t e = state[4], f = state[5], g = state[6], h = state[7];
    for (int i = 0; i < 64; ++i) {
        const uint32_t s1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
        const uint32_t ch = (e & f) ^ (~e & g);
        const uint32_t t1 = h + s1 + ch + kShaK[i] + w[i];
        const uint32_t s0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
        const uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        const uint32_t t2 = s0 + maj;
        h = g;
        g = f;
        f = e;
        e = d + t1;
        d = c;
        c = b;
        b = a;
        a = t1 + t2;
    }
    state[0] += a; state[1] += b; state[2] += c; state[3] += d;
    state[4] += e; state[5] += f; state[6] += g; state[7] += h;
}

struct Sha256 {
    uint32_t state[8] = {0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
                         0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u};
    uint8_t block[64] {};
    size_t used = 0;
    uint64_t bits = 0;

    void update(const uint8_t *data, size_t len) {
        bits += static_cast<uint64_t>(len) * 8ull;
        while (len > 0) {
            const size_t take = std::min(len, sizeof(block) - used);
            std::memcpy(block + used, data, take);
            used += take;
            data += take;
            len -= take;
            if (used == sizeof(block)) {
                sha256Transform(state, block);
                used = 0;
            }
        }
    }

    void finish(uint8_t out[32]) {
        const uint64_t bitLen = bits;
        const uint8_t one = 0x80;
        update(&one, 1);
        const uint8_t zero = 0;
        while (used != 56) update(&zero, 1);
        uint8_t lenBytes[8];
        for (int i = 0; i < 8; ++i) lenBytes[i] = static_cast<uint8_t>(bitLen >> (56 - i * 8));
        bits -= 8; // length bytes are part of padding only, not message length
        update(lenBytes, 8);
        for (int i = 0; i < 8; ++i) {
            out[i * 4] = static_cast<uint8_t>(state[i] >> 24);
            out[i * 4 + 1] = static_cast<uint8_t>(state[i] >> 16);
            out[i * 4 + 2] = static_cast<uint8_t>(state[i] >> 8);
            out[i * 4 + 3] = static_cast<uint8_t>(state[i]);
        }
    }
};

} // namespace

std::string normalizeVersion(const std::string &tag) {
    std::string t = trim(tag);
    if (!t.empty() && (t[0] == 'v' || t[0] == 'V')) t.erase(0, 1);
    return t;
}

std::string versionLabel(const std::string &version) {
    const std::string v = normalizeVersion(version);
    if (v.empty()) return "";
    return "v" + v;
}

bool parseVersion(const std::string &text, int parts[4]) {
    for (int i = 0; i < 4; ++i) parts[i] = 0;
    std::string t = normalizeVersion(text);
    if (t.empty()) return false;
    int count = 0;
    size_t i = 0;
    while (i < t.size()) {
        if (t[i] == '-' || t[i] == '+') {
            // Ignore pre-release/build metadata after the numeric part.
            return count > 0;
        }
        if (t[i] == '.') return false;
        if (count >= 4) return false;
        if (t[i] < '0' || t[i] > '9') return false;
        int value = 0;
        int digits = 0;
        while (i < t.size() && t[i] >= '0' && t[i] <= '9') {
            if (digits >= 9) return false; // keep within int range
            value = value * 10 + (t[i] - '0');
            ++digits;
            ++i;
        }
        parts[count++] = value;
        if (i == t.size()) break;
        if (t[i] != '.') {
            if (t[i] == '-' || t[i] == '+') return true;
            return false;
        }
        ++i;
        if (i == t.size()) return false; // trailing dot
    }
    return count > 0;
}

int compareVersions(const std::string &a, const std::string &b) {
    int pa[4], pb[4];
    if (!parseVersion(a, pa) || !parseVersion(b, pb)) return 0;
    for (int i = 0; i < 4; ++i) {
        if (pa[i] < pb[i]) return -1;
        if (pa[i] > pb[i]) return 1;
    }
    return 0;
}

bool isNewerVersion(const std::string &latest, const std::string &current) {
    return compareVersions(latest, current) > 0;
}

bool isAllowedAssetUrl(const std::string &url, const std::string &expectedName) {
    if (expectedName != "desknx.nro" && expectedName != "desknx_qlaunch.nsp") return false;
    if (url.size() > 512 || !startsWith(url, kReleaseDownloadPrefix)) return false;
    const std::string rest = url.substr(std::strlen(kReleaseDownloadPrefix));
    if (rest.find_first_of(" \t\r\n?#\\") != std::string::npos) return false;
    if (rest.find("..") != std::string::npos) return false;
    const std::string suffix = "/" + expectedName;
    if (rest.size() <= suffix.size() || rest.compare(rest.size() - suffix.size(), suffix.size(), suffix) != 0) return false;
    // Must be exactly <tag>/<asset>: non-empty tag without extra path segments.
    const std::string tag = rest.substr(0, rest.size() - suffix.size());
    if (tag.empty() || tag.find('/') != std::string::npos) return false;
    return true;
}

bool releaseCacheFresh(uint64_t nowTick, uint64_t savedTick, uint64_t tickFreq, uint64_t ttlSeconds) {
    if (tickFreq == 0 || savedTick == 0 || nowTick < savedTick) return false;
    if (ttlSeconds > (~uint64_t{0}) / tickFreq) return true;
    return nowTick - savedTick <= ttlSeconds * tickFreq;
}

bool releaseInfoUsableForInstall(const ReleaseInfo &info, const std::string &currentVersion) {
    if (!info.hasNro || info.nroSize == 0 || info.nroSize > MaxNroBytes) return false;
    if (!isNewerVersion(info.version, currentVersion)) return false;
    if (!isAllowedAssetUrl(info.nroUrl, "desknx.nro")) return false;
    if (info.hasNsp) {
        if (info.nspSize == 0 || info.nspSize > MaxNspBytes) return false;
        if (!isAllowedAssetUrl(info.nspUrl, "desknx_qlaunch.nsp")) return false;
    }
    return true;
}

bool parseLatestReleaseJson(const std::string &jsonText, ReleaseInfo &out, std::string &error) {
    out = ReleaseInfo{};
    error.clear();
    if (jsonText.empty() || jsonText.size() > MaxReleaseJsonBytes) {
        error = "invalid release response";
        return false;
    }
    const nlohmann::json j = nlohmann::json::parse(jsonText, nullptr, false);
    if (j.is_discarded() || !j.is_object()) {
        error = "invalid release response";
        return false;
    }
    if (!jsonString(j, "tag_name", out.tag) || trim(out.tag).empty()) {
        error = "release tag missing";
        return false;
    }
    out.tag = trim(out.tag);
    out.version = normalizeVersion(out.tag);
    int parts[4];
    if (!parseVersion(out.version, parts)) {
        error = "release tag is not a version";
        return false;
    }
    std::string html;
    if (jsonString(j, "html_url", html)) {
        if (startsWith(html, kReleasePagePrefix) && html.size() <= 300) out.htmlUrl = html;
    }
    std::string body;
    if (jsonString(j, "body", body)) {
        if (body.size() > 2000) body.resize(2000);
        out.notes = body;
    }
    const auto assetsIt = j.find("assets");
    if (assetsIt == j.end() || !assetsIt->is_array()) {
        error = "release assets missing";
        return false;
    }
    for (const auto &asset : *assetsIt) {
        if (!asset.is_object()) continue;
        std::string name, url;
        if (!jsonString(asset, "name", name) || !jsonString(asset, "browser_download_url", url)) continue;
        if (name != "desknx.nro" && name != "desknx_qlaunch.nsp") continue;
        uint64_t size = 0;
        const auto sizeIt = asset.find("size");
        if (sizeIt != asset.end() && sizeIt->is_number_integer()) {
            const long long raw = sizeIt->get<long long>();
            if (raw > 0) size = static_cast<uint64_t>(raw);
        }
        if (!isAllowedAssetUrl(url, name)) {
            error = "unsupported asset URL";
            return false;
        }
        if (size == 0) {
            error = "invalid asset size";
            return false;
        }
        std::string digest;
        if (!parseDigest(asset, digest, error)) return false;
        if (name == "desknx.nro") {
            if (size > MaxNroBytes) {
                error = "asset too large";
                return false;
            }
            out.hasNro = true;
            out.nroUrl = url;
            out.nroSize = size;
            out.nroDigest = digest;
        } else {
            if (size > MaxNspBytes) {
                error = "asset too large";
                return false;
            }
            out.hasNsp = true;
            out.nspUrl = url;
            out.nspSize = size;
            out.nspDigest = digest;
        }
    }
    if (!out.hasNro) {
        error = "release has no desknx.nro asset";
        return false;
    }
    return true;
}

bool validateNroFile(const std::string &path, uint64_t maxBytes, std::string &error) {
    error.clear();
    FILE *f = std::fopen(path.c_str(), "rb");
    if (!f) {
        error = "NRO file missing";
        return false;
    }
    if (std::fseek(f, 0, SEEK_END) != 0) {
        std::fclose(f);
        error = "NRO file unreadable";
        return false;
    }
    const long sz = std::ftell(f);
    if (sz < 0x40 || static_cast<uint64_t>(sz) > maxBytes) {
        std::fclose(f);
        error = "NRO file size invalid";
        return false;
    }
    std::fseek(f, 0, SEEK_SET);
    unsigned char hdr[0x14] {};
    const bool readOk = std::fread(hdr, 1, sizeof(hdr), f) == sizeof(hdr);
    std::fclose(f);
    if (!readOk || std::memcmp(hdr + 8, "HOMEBREW", 8) != 0 || std::memcmp(hdr + 0x10, "NRO0", 4) != 0) {
        error = "NRO header invalid";
        return false;
    }
    return true;
}

bool validateNspFile(const std::string &path, uint64_t maxBytes, std::string &error) {
    error.clear();
    FILE *f = std::fopen(path.c_str(), "rb");
    if (!f) {
        error = "NSP file missing";
        return false;
    }
    if (std::fseek(f, 0, SEEK_END) != 0) {
        std::fclose(f);
        error = "NSP file unreadable";
        return false;
    }
    const long sz = std::ftell(f);
    if (sz < 0x40 || static_cast<uint64_t>(sz) > maxBytes) {
        std::fclose(f);
        error = "NSP file size invalid";
        return false;
    }
    const uint64_t fileSize = static_cast<uint64_t>(sz);
    std::fseek(f, 0, SEEK_SET);
    unsigned char hdr[16] {};
    if (std::fread(hdr, 1, sizeof(hdr), f) != sizeof(hdr) || std::memcmp(hdr, "PFS0", 4) != 0) {
        std::fclose(f);
        error = "NSP header invalid";
        return false;
    }
    auto le32 = [&](const unsigned char *p) {
        return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
               (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
    };
    const uint32_t count = le32(hdr + 4);
    const uint32_t strings = le32(hdr + 8);
    const uint64_t entriesEnd = 0x10ull + static_cast<uint64_t>(count) * 0x18ull;
    if (count == 0 || count > 64 || strings > 65536 || entriesEnd > fileSize || strings > fileSize - entriesEnd) {
        std::fclose(f);
        error = "NSP table invalid";
        return false;
    }
    const uint64_t dataBase = entriesEnd + strings;
    std::string names(strings, '\0');
    if (strings > 0 && (std::fseek(f, static_cast<long>(entriesEnd), SEEK_SET) != 0 ||
                        std::fread(&names[0], 1, strings, f) != strings)) {
        std::fclose(f);
        error = "NSP strings unreadable";
        return false;
    }
    bool hasMain = false, hasNpdm = false;
    for (uint32_t i = 0; i < count; ++i) {
        unsigned char e[0x18] {};
        if (std::fseek(f, static_cast<long>(0x10ull + static_cast<uint64_t>(i) * 0x18ull), SEEK_SET) != 0 ||
            std::fread(e, 1, sizeof(e), f) != sizeof(e)) {
            std::fclose(f);
            error = "NSP entry unreadable";
            return false;
        }
        uint64_t off = 0, size = 0;
        for (int b = 0; b < 8; ++b) {
            off |= static_cast<uint64_t>(e[b]) << (b * 8);
            size |= static_cast<uint64_t>(e[8 + b]) << (b * 8);
        }
        const uint32_t nameOff = le32(e + 16);
        if (nameOff >= strings) {
            std::fclose(f);
            error = "NSP entry name invalid";
            return false;
        }
        if (off > fileSize - dataBase || size > fileSize - dataBase - off) {
            std::fclose(f);
            error = "NSP entry out of bounds";
            return false;
        }
        size_t end = nameOff;
        while (end < strings && names[end] != '\0') ++end;
        if (end >= strings) {
            std::fclose(f);
            error = "NSP entry name unterminated";
            return false;
        }
        const std::string name = names.substr(nameOff, end - nameOff);
        if (name == "main") hasMain = true;
        else if (name == "main.npdm") hasNpdm = true;
    }
    std::fclose(f);
    if (!hasMain || !hasNpdm) {
        error = "NSP is missing main/main.npdm";
        return false;
    }
    return true;
}

void sha256Hex(const void *data, size_t size, char outHex[65]) {
    Sha256 ctx;
    if (data && size > 0) ctx.update(static_cast<const uint8_t *>(data), size);
    uint8_t digest[32];
    ctx.finish(digest);
    static const char *digits = "0123456789abcdef";
    for (int i = 0; i < 32; ++i) {
        outHex[i * 2] = digits[digest[i] >> 4];
        outHex[i * 2 + 1] = digits[digest[i] & 15];
    }
    outHex[64] = '\0';
}

bool sha256FileHex(const std::string &path, std::string &outHex) {
    outHex.clear();
    FILE *f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    Sha256 ctx;
    uint8_t buf[16384];
    bool ok = true;
    uint64_t total = 0;
    for (;;) {
        const size_t got = std::fread(buf, 1, sizeof(buf), f);
        if (got > 0) {
            total += got;
            if (total > 64ull * 1024ull * 1024ull) {
                ok = false;
                break;
            }
            ctx.update(buf, got);
        }
        if (got < sizeof(buf)) {
            if (std::ferror(f)) ok = false;
            break;
        }
    }
    std::fclose(f);
    if (!ok) return false;
    uint8_t digest[32];
    ctx.finish(digest);
    static const char *digits = "0123456789abcdef";
    outHex.resize(64);
    for (int i = 0; i < 32; ++i) {
        outHex[static_cast<size_t>(i * 2)] = digits[digest[i] >> 4];
        outHex[static_cast<size_t>(i * 2 + 1)] = digits[digest[i] & 15];
    }
    return true;
}

} // namespace desknx::update
