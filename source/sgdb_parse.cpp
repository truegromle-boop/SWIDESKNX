// SteamGridDB response parsing built on the vendored nlohmann::json library.
// Exceptions are disabled on device, so every accessor is type-checked first.

#include "../include/desknx/SteamGridDbParse.hpp"

#define JSON_NOEXCEPTION
#include "../vendor/json.hpp"

#include <algorithm>
#include <cstdint>

namespace desknx::steamgriddb {
namespace {

using json = nlohmann::json;

constexpr size_t kMaxApiBytes = 2u * 1024u * 1024u;
constexpr size_t kMaxMatches = 24;
constexpr size_t kMaxAssets = 96;

bool parseRoot(const std::string &body, json &root, std::string &error) {
    if (body.empty()) {
        error = "SteamGridDB response invalid";
        return false;
    }
    if (body.size() > kMaxApiBytes) {
        error = "SteamGridDB: response too large";
        return false;
    }
    root = json::parse(body, nullptr, false);
    if (root.is_discarded() || !root.is_object()) {
        error = "SteamGridDB response invalid";
        return false;
    }
    auto it = root.find("success");
    if (it == root.end() || !it->is_boolean() || !it->get<bool>()) {
        error = "SteamGridDB response invalid";
        return false;
    }
    return true;
}

bool stringField(const json &obj, const char *key, std::string &out) {
    if (!obj.is_object()) return false;
    auto it = obj.find(key);
    if (it == obj.end() || !it->is_string()) return false;
    out = it->get<std::string>();
    return true;
}

uint64_t u64Field(const json &obj, const char *key) {
    if (!obj.is_object()) return 0;
    auto it = obj.find(key);
    if (it == obj.end()) return 0;
    if (it->is_number_unsigned()) return it->get<uint64_t>();
    if (it->is_number_integer()) {
        const int64_t v = it->get<int64_t>();
        return v > 0 ? static_cast<uint64_t>(v) : 0;
    }
    return 0;
}

int intField(const json &obj, const char *key) {
    if (!obj.is_object()) return 0;
    auto it = obj.find(key);
    if (it == obj.end()) return 0;
    int64_t v = 0;
    if (it->is_number_unsigned()) {
        const uint64_t u = it->get<uint64_t>();
        if (u > 1000000u) return 0;
        v = static_cast<int64_t>(u);
    } else if (it->is_number_integer()) {
        v = it->get<int64_t>();
    } else {
        return 0;
    }
    if (v < -1000000 || v > 1000000) return 0;
    return static_cast<int>(v);
}

} // namespace

bool parseSearchResponse(const std::string &body, std::vector<GameResult> &out, std::string &error) {
    out.clear();
    error.clear();
    json root;
    if (!parseRoot(body, root, error)) return false;
    auto dataIt = root.find("data");
    if (dataIt == root.end() || !dataIt->is_array()) {
        error = "Cannot parse SteamGridDB game list";
        return false;
    }
    for (const json &o : *dataIt) {
        if (out.size() >= kMaxMatches) break;
        if (!o.is_object()) continue;
        GameResult g;
        g.id = u64Field(o, "id");
        if (!g.id) continue;
        if (!stringField(o, "name", g.name) || g.name.empty()) continue;
        out.push_back(std::move(g));
    }
    return true;
}

bool parseAssetsResponse(const std::string &body, std::vector<ArtworkAsset> &out, std::string &error) {
    out.clear();
    error.clear();
    json root;
    if (!parseRoot(body, root, error)) return false;
    auto dataIt = root.find("data");
    if (dataIt == root.end() || !dataIt->is_array()) {
        error = "Cannot parse SteamGridDB artwork list";
        return false;
    }
    for (const json &o : *dataIt) {
        if (out.size() >= kMaxAssets) break;
        if (!o.is_object()) continue;
        ArtworkAsset a;
        a.id = u64Field(o, "id");
        if (!a.id) continue;
        if (!stringField(o, "url", a.url)) continue;
        if (!stringField(o, "thumb", a.thumb)) a.thumb.clear();
        if (!stringField(o, "mime", a.mime)) a.mime.clear();
        a.width = intField(o, "width");
        a.height = intField(o, "height");
        a.score = intField(o, "score");
        out.push_back(std::move(a));
    }
    return true;
}

} // namespace desknx::steamgriddb
