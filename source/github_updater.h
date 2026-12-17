#pragma once

// HTTPS client for GitHub release checks and asset downloads (Switch build).
// Kept separate from the pure update_util helpers so host tests do not need curl.

#include "update_util.h"

#include <cstdint>
#include <string>

namespace desknx::update {

using CancelCheck = bool (*)(void *);
using ProgressFn = void (*)(void *context, uint64_t downloaded, uint64_t total);

constexpr const char *kLatestReleaseUrl =
    "https://api.github.com/repos/truegromle-boop/SWIDESKNX/releases/latest";

// Fetches and parses the latest non-prerelease GitHub release.
bool fetchLatestRelease(ReleaseInfo &out, std::string &error, std::string &errorCode,
                        CancelCheck shouldCancel = nullptr, void *cancelContext = nullptr);

// Downloads one validated release asset to destPath. Validates the URL policy,
// size limit and expected size; verifies the SHA-256 digest afterwards when
// expectedDigestHex is non-empty.
bool downloadAsset(const std::string &url, const std::string &assetName, const std::string &destPath,
                   uint64_t maxBytes, uint64_t expectedSize, const std::string &expectedDigestHex,
                   uint64_t &downloadedOut, std::string &error, std::string &errorCode,
                   ProgressFn progress = nullptr, void *progressContext = nullptr,
                   CancelCheck shouldCancel = nullptr, void *cancelContext = nullptr);

} // namespace desknx::update
