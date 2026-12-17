#pragma once

// Pure JSON parsing helpers for SteamGridDB responses. Kept separate from the
// HTTP client so the host test harness can verify parsing on fixtures without
// libcurl or network access.

#include "SteamGridDbClient.hpp"

#include <string>
#include <vector>

namespace desknx::steamgriddb {

// Both parsers enforce the 2 MiB API response limit and cap the number of
// returned entries. On failure they return false and fill error.
bool parseSearchResponse(const std::string &body, std::vector<GameResult> &out, std::string &error);
bool parseAssetsResponse(const std::string &body, std::vector<ArtworkAsset> &out, std::string &error);

} // namespace desknx::steamgriddb
