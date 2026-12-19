#pragma once

// Pure helpers for GitHub release updates: version comparison, release JSON
// parsing, asset URL policy, on-disk package validation and SHA-256 digests.
// Free of libnx/curl so the host test suite can cover them directly.

#include <cstdint>
#include <string>

namespace desknx::update {

constexpr uint64_t MaxNroBytes = 16ull * 1024ull * 1024ull;
constexpr uint64_t MaxNspBytes = 16ull * 1024ull * 1024ull;
constexpr uint64_t MaxReleaseJsonBytes = 1024ull * 1024ull;

struct ReleaseInfo {
    std::string tag;
    std::string version; // normalized (no leading 'v')
    std::string htmlUrl;
    std::string notes;   // release body, truncated for UI
    std::string nroUrl;
    std::string nspUrl;
    std::string nroDigest; // sha256 hex (without "sha256:"), optional
    std::string nspDigest;
    uint64_t nroSize = 0;
    uint64_t nspSize = 0;
    bool hasNro = false;
    bool hasNsp = false;
};

// Version helpers. Leading 'v'/'V' and spaces are ignored; missing components
// compare as zero. Unparsable versions compare equal.
std::string normalizeVersion(const std::string &tag);
std::string versionLabel(const std::string &version);
bool parseVersion(const std::string &text, int parts[4]);
int compareVersions(const std::string &a, const std::string &b);
bool isNewerVersion(const std::string &latest, const std::string &current);

// Only HTTPS URLs pointing at this repository's GitHub release downloads for
// one of the two expected asset names are accepted.
bool isAllowedAssetUrl(const std::string &url, const std::string &expectedName);

// Release metadata cached from a check and reused by install (1.8.9): bounded
// by a monotonic-tick TTL and re-validated (allowlist, size limits, newer
// version) before any URL/size/digest from it is trusted.
constexpr uint64_t kReleaseCacheTtlSeconds = 180;
bool releaseCacheFresh(uint64_t nowTick, uint64_t savedTick, uint64_t tickFreq, uint64_t ttlSeconds);
bool releaseInfoUsableForInstall(const ReleaseInfo &info, const std::string &currentVersion);

bool parseLatestReleaseJson(const std::string &jsonText, ReleaseInfo &out, std::string &error);

// File validators used after download (and by the qlaunch installer).
bool validateNroFile(const std::string &path, uint64_t maxBytes, std::string &error);
bool validateNspFile(const std::string &path, uint64_t maxBytes, std::string &error);

// SHA-256 helpers (pure implementation for host tests and digest checks).
void sha256Hex(const void *data, size_t size, char outHex[65]);
bool sha256FileHex(const std::string &path, std::string &outHex);

} // namespace desknx::update
