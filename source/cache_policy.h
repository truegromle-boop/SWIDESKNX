#pragma once

// Pure cache eviction policy shared by the Switch backend and host tests.
// Files are removed oldest-first (mtime, then name) until the directory fits
// within its byte quota. User-applied covers live in a separate directory and
// are never passed through this policy.

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace desknx {

struct CacheFileInfo {
    std::string name;
    uint64_t size = 0;
    int64_t mtime = 0;
};

inline std::vector<std::string> cacheFilesToEvict(std::vector<CacheFileInfo> files, uint64_t maxBytes) {
    std::sort(files.begin(), files.end(), [](const CacheFileInfo &a, const CacheFileInfo &b) {
        if (a.mtime != b.mtime) return a.mtime < b.mtime;
        return a.name < b.name;
    });
    uint64_t total = 0;
    for (const CacheFileInfo &f : files) {
        if (total > UINT64_MAX - f.size) {
            total = UINT64_MAX;
            break;
        }
        total += f.size;
    }
    std::vector<std::string> evict;
    for (const CacheFileInfo &f : files) {
        if (total <= maxBytes) break;
        evict.push_back(f.name);
        total = total >= f.size ? total - f.size : 0;
    }
    return evict;
}

} // namespace desknx
