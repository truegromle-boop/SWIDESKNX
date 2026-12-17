#pragma once

// Pure codecs for the Switch backend's persistent TSV caches (game metadata,
// NRO metadata, NRO file list). Kept free of libnx so host tests can exercise
// round-trips, corrupt lines and path safety as a contract.

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace desknx::switchcache {

struct GameCacheRow {
    std::string title, author, version;
    uint64_t size = 0;
    bool sizeKnown = false;
};

struct NroCacheRow {
    uint64_t size = 0, mtime = 0;
    std::string title, author, version;
    bool hasIcon = false;
};

struct NroFileRow {
    std::string path;
    uint64_t size = 0, mtime = 0;
};

inline std::string cleanField(const std::string &s) {
    std::string r = s;
    for (char &c : r) {
        if (c == '\t' || c == '\n' || c == '\r') c = ' ';
    }
    return r;
}

inline std::vector<std::string> splitTabs(const std::string &line) {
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

inline bool parseU64(const std::string &s, uint64_t &out) {
    if (s.empty() || s.size() > 20) return false;
    uint64_t v = 0;
    for (char c : s) {
        if (c < '0' || c > '9') return false;
        const uint64_t d = static_cast<uint64_t>(c - '0');
        if (v > (UINT64_MAX - d) / 10ull) return false;
        v = v * 10ull + d;
    }
    out = v;
    return true;
}

inline bool isHex16(const std::string &s) {
    if (s.size() != 16) return false;
    for (char c : s) {
        const bool ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
        if (!ok) return false;
    }
    return true;
}

// Homebrew paths accepted by the cache/launcher: strictly below sdmc:/switch,
// .nro extension, no traversal, no control/tab characters, bounded length.
inline bool isSafeHomebrewPath(const std::string &path) {
    static constexpr const char *kRoot = "sdmc:/switch/";
    constexpr size_t kRootLen = 13;
    if (path.size() <= kRootLen || path.size() > 512) return false;
    if (path.compare(0, kRootLen, kRoot) != 0) return false;
    for (char c : path) {
        if (c == '\t' || c == '\n' || c == '\r' || static_cast<unsigned char>(c) < 0x20) return false;
    }
    if (path.find("..") != std::string::npos) return false;
    if (path.find("//") != std::string::npos) return false;
    if (path.back() == '/') return false;
    if (path.size() < 4) return false;
    const std::string tail = path.substr(path.size() - 4);
    return tail[0] == '.' && (tail[1] == 'n' || tail[1] == 'N') && (tail[2] == 'r' || tail[2] == 'R') &&
           (tail[3] == 'o' || tail[3] == 'O');
}

inline bool parseGameCacheLine(const std::string &rawLine, std::string &key, GameCacheRow &out) {
    std::string line = rawLine;
    while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) line.pop_back();
    auto f = splitTabs(line);
    if (f.size() < 6 || !isHex16(f[0])) return false;
    uint64_t size = 0;
    if (!parseU64(f[4], size)) return false;
    out = GameCacheRow{};
    out.title = f[1];
    out.author = f[2];
    out.version = f[3];
    out.size = size;
    out.sizeKnown = f[5] == "1";
    key = f[0];
    return true;
}

inline std::string formatGameCacheLine(const std::string &key, const GameCacheRow &row) {
    std::string line = cleanField(key);
    line += '\t';
    line += cleanField(row.title);
    line += '\t';
    line += cleanField(row.author);
    line += '\t';
    line += cleanField(row.version);
    line += '\t';
    line += std::to_string(row.size);
    line += '\t';
    line += row.sizeKnown ? "1" : "0";
    line += '\n';
    return line;
}

inline bool parseNroCacheLine(const std::string &rawLine, std::string &path, NroCacheRow &out) {
    std::string line = rawLine;
    while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) line.pop_back();
    auto f = splitTabs(line);
    if (f.size() < 7 || !isSafeHomebrewPath(f[0])) return false;
    uint64_t size = 0, mtime = 0;
    if (!parseU64(f[1], size) || !parseU64(f[2], mtime)) return false;
    out = NroCacheRow{};
    out.size = size;
    out.mtime = mtime;
    out.title = f[3];
    out.author = f[4];
    out.version = f[5];
    out.hasIcon = f[6] == "1";
    path = f[0];
    return true;
}

inline std::string formatNroCacheLine(const std::string &path, const NroCacheRow &row) {
    std::string line = cleanField(path);
    line += '\t';
    line += std::to_string(row.size);
    line += '\t';
    line += std::to_string(row.mtime);
    line += '\t';
    line += cleanField(row.title);
    line += '\t';
    line += cleanField(row.author);
    line += '\t';
    line += cleanField(row.version);
    line += '\t';
    line += row.hasIcon ? "1" : "0";
    line += '\n';
    return line;
}

inline bool parseNroFileLine(const std::string &rawLine, NroFileRow &out) {
    std::string line = rawLine;
    while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) line.pop_back();
    auto f = splitTabs(line);
    if (f.size() < 3 || !isSafeHomebrewPath(f[0])) return false;
    uint64_t size = 0, mtime = 0;
    if (!parseU64(f[1], size) || !parseU64(f[2], mtime)) return false;
    out.path = f[0];
    out.size = size;
    out.mtime = mtime;
    return true;
}

inline std::string formatNroFileLine(const NroFileRow &row) {
    std::string line = cleanField(row.path);
    line += '\t';
    line += std::to_string(row.size);
    line += '\t';
    line += std::to_string(row.mtime);
    line += '\n';
    return line;
}

inline bool parseNroFileListText(const std::string &data, std::vector<NroFileRow> &out, size_t maxFiles) {
    out.clear();
    size_t pos = 0;
    bool headerOk = false;
    while (pos < data.size() && out.size() < maxFiles) {
        size_t nl = data.find('\n', pos);
        if (nl == std::string::npos) nl = data.size();
        std::string line = data.substr(pos, nl - pos);
        pos = nl + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (!headerOk) {
            headerOk = (line == "v1");
            if (!headerOk) return false;
            continue;
        }
        if (line.empty()) continue;
        NroFileRow row;
        if (parseNroFileLine(line, row)) out.push_back(std::move(row));
    }
    return headerOk;
}

inline std::string formatNroFileListText(const std::vector<NroFileRow> &rows) {
    std::string out = "v1\n";
    for (const NroFileRow &row : rows) out += formatNroFileLine(row);
    return out;
}

} // namespace desknx::switchcache
