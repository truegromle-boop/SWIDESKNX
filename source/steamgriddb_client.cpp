// Adapted from Transwitch (MIT License, Copyright (c) 2026 moroskinbiba-crypto).
// https://github.com/moroskinbiba-crypto/Transwitch - include/desknx/SteamGridDbClient.hpp
#include <desknx/SteamGridDbClient.hpp>
#include <desknx/SteamGridDbParse.hpp>
#include <curl/curl.h>
#include "log.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace desknx::steamgriddb {
namespace {

constexpr std::size_t MaxApiBytes = 2u * 1024u * 1024u;
constexpr std::size_t MaxImageBytes = 16u * 1024u * 1024u;
constexpr const char *Api = "https://www.steamgriddb.com/api/v2";

struct Body {
    std::string value;
    bool overflow{false};
};
std::size_t receive(char *p, std::size_t s, std::size_t n, void *u) {
    auto *b = static_cast<Body *>(u);
    if (!b || (n && s > static_cast<std::size_t>(-1) / n)) return 0;
    const std::size_t z = s * n;
    if (z > MaxApiBytes || b->value.size() > MaxApiBytes - z) {
        b->overflow = true;
        return 0;
    }
    b->value.append(p, z);
    return z;
}

struct FileSink {
    FILE *f{nullptr};
    std::size_t bytes{0};
    bool overflow{false};
};
std::size_t receiveFile(char *p, std::size_t s, std::size_t n, void *u) {
    auto *b = static_cast<FileSink *>(u);
    if (!b || !b->f || (n && s > static_cast<std::size_t>(-1) / n)) return 0;
    const std::size_t z = s * n;
    if (z > MaxImageBytes || b->bytes > MaxImageBytes - z) {
        b->overflow = true;
        return 0;
    }
    const std::size_t w = std::fwrite(p, 1, z, b->f);
    b->bytes += w;
    return w;
}

std::string encode(const std::string &in) {
    static const char h[] = "0123456789ABCDEF";
    std::string out;
    out.reserve(in.size() * 2 + 8);
    for (unsigned char c : in) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' ||
            c == '.' || c == '~')
            out.push_back(static_cast<char>(c));
        else {
            out.push_back('%');
            out.push_back(h[c >> 4]);
            out.push_back(h[c & 15]);
        }
    }
    return out;
}

struct CancelInfo {
    CancelCheck check{nullptr};
    void *context{nullptr};
};
int transferProgress(void *opaque, curl_off_t, curl_off_t, curl_off_t, curl_off_t) {
    auto *info = static_cast<CancelInfo *>(opaque);
    return info && info->check && info->check(info->context) ? 1 : 0;
}

bool isCancelled(CancelCheck shouldCancel, void *cancelContext) {
    return shouldCancel && shouldCancel(cancelContext);
}

bool transientCurl(CURLcode rc) {
    return rc == CURLE_OPERATION_TIMEDOUT || rc == CURLE_COULDNT_CONNECT || rc == CURLE_COULDNT_RESOLVE_HOST ||
           rc == CURLE_GOT_NOTHING || rc == CURLE_SEND_ERROR || rc == CURLE_RECV_ERROR;
}

bool transientStatus(long status) {
    return status == 429 || (status >= 500 && status <= 599);
}

void setCommonOptions(CURL *c, CancelInfo &cancellation, CancelCheck shouldCancel, void *cancelContext) {
    curl_easy_setopt(c, CURLOPT_USERAGENT, "DeskNX");
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(c, CURLOPT_MAXREDIRS, 3L);
    curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, 1L);
    curl_easy_setopt(c, CURLOPT_SSL_VERIFYHOST, 2L);
    curl_easy_setopt(c, CURLOPT_PROTOCOLS, CURLPROTO_HTTPS);
    curl_easy_setopt(c, CURLOPT_REDIR_PROTOCOLS, CURLPROTO_HTTPS);
    // devkitPro ships libcurl 7.69.x; HTTP/1.1 is more reliable than HTTP/2 on
    // large JSON responses there, and plain identity encoding avoids extra
    // decompression dependencies in the network worker.
    curl_easy_setopt(c, CURLOPT_HTTP_VERSION, CURL_HTTP_VERSION_1_1);
    cancellation.check = shouldCancel;
    cancellation.context = cancelContext;
    if (shouldCancel) {
        curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
        curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, transferProgress);
        curl_easy_setopt(c, CURLOPT_XFERINFODATA, &cancellation);
    }
}

// HTTP JSON request with one retry for transient network / 5xx errors.
bool request(const std::string &key, const std::string &url, std::string &body, std::string &error,
             CancelCheck shouldCancel, void *cancelContext) {
    if (isCancelled(shouldCancel, cancelContext)) {
        error = "Request cancelled";
        return false;
    }
    CURL *c = curl_easy_init();
    if (!c) {
        error = "SteamGridDB: HTTP client unavailable";
        return false;
    }
    curl_slist *headers = nullptr;
    const std::string auth = "Authorization: Bearer " + key;
    headers = curl_slist_append(headers, auth.c_str());
    headers = curl_slist_append(headers, "Accept: application/json");
    CancelInfo cancellation{};
    Body b;
    curl_easy_setopt(c, CURLOPT_URL, url.c_str());
    curl_easy_setopt(c, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT_MS, 7000L);
    curl_easy_setopt(c, CURLOPT_TIMEOUT_MS, 15000L);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, receive);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &b);
    setCommonOptions(c, cancellation, shouldCancel, cancelContext);

    std::string path = url;
    const std::string apiPrefix(Api);
    if (path.compare(0, apiPrefix.size(), apiPrefix) == 0) path = path.substr(apiPrefix.size());
    if (path.size() > 200) path.resize(200);

    CURLcode rc = CURLE_OK;
    long status = 0;
    for (int attempt = 0; attempt < 2; ++attempt) {
        if (isCancelled(shouldCancel, cancelContext)) {
            error = "Request cancelled";
            curl_slist_free_all(headers);
            curl_easy_cleanup(c);
            return false;
        }
        b.value.clear();
        b.overflow = false;
        status = 0;
        if (attempt > 0) curl_easy_setopt(c, CURLOPT_FRESH_CONNECT, 1L);
        LOG_INFO("sgdb: http begin attempt=%d path=%s", attempt + 1, path.c_str());
        rc = curl_easy_perform(c);
        if (rc == CURLE_OK) curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &status);
        if (rc == CURLE_OK && status == 200 && !b.overflow) {
            LOG_INFO("sgdb: http ok attempt=%d status=%ld bytes=%zu path=%s", attempt + 1, status, b.value.size(),
                     path.c_str());
            body.swap(b.value);
            curl_slist_free_all(headers);
            curl_easy_cleanup(c);
            return true;
        }
        const bool cancelled = isCancelled(shouldCancel, cancelContext);
        const bool transient = !b.overflow && ((rc != CURLE_OK && transientCurl(rc)) ||
                                               (rc == CURLE_OK && transientStatus(status)));
        LOG_WARN("sgdb: http fail attempt=%d rc=%d(%s) status=%ld bytes=%zu overflow=%d cancelled=%d retry=%d path=%s",
                 attempt + 1, static_cast<int>(rc), curl_easy_strerror(rc), status, b.value.size(),
                 b.overflow ? 1 : 0, cancelled ? 1 : 0, (attempt == 0 && transient && !cancelled) ? 1 : 0,
                 path.c_str());
        if (cancelled) break;
        if (attempt == 0 && transient) continue;
        break;
    }
    curl_slist_free_all(headers);
    curl_easy_cleanup(c);
    if (isCancelled(shouldCancel, cancelContext)) {
        error = "Request cancelled";
    } else if (status == 401 || status == 403) {
        error = "SteamGridDB: API key rejected";
    } else if (b.overflow) {
        error = "SteamGridDB: response too large";
    } else if (rc != CURLE_OK) {
        error = std::string("SteamGridDB: ") + curl_easy_strerror(rc);
    } else {
        error = "SteamGridDB: HTTP " + std::to_string(status);
    }
    return false;
}

std::string normalize(const std::string &s) {
    std::string out;
    bool space = true;
    for (unsigned char c : s) {
        if (std::isalnum(c)) {
            out.push_back(static_cast<char>(std::tolower(c)));
            space = false;
        } else if (!space) {
            out.push_back(' ');
            space = true;
        }
    }
    if (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

bool safeUrl(const std::string &u) {
    if (u.compare(0, 8, "https://") != 0) return false;
    const std::size_t a = 8, b = u.find('/', a);
    const std::string host = u.substr(a, b == std::string::npos ? std::string::npos : b - a);
    const std::string suffix = ".steamgriddb.com";
    return host == "steamgriddb.com" ||
           (host.size() > suffix.size() && host.compare(host.size() - suffix.size(), suffix.size(), suffix) == 0);
}

bool validRasterFile(const std::string &path) {
    FILE *file = std::fopen(path.c_str(), "rb");
    if (!file) return false;
    unsigned char header[8]{};
    const std::size_t got = std::fread(header, 1, sizeof(header), file);
    std::fclose(file);
    const bool png = got >= 8 && header[0] == 0x89 && header[1] == 'P' && header[2] == 'N' && header[3] == 'G' &&
                     header[4] == 0x0D && header[5] == 0x0A && header[6] == 0x1A && header[7] == 0x0A;
    const bool jpeg = got >= 3 && header[0] == 0xFF && header[1] == 0xD8 && header[2] == 0xFF;
    return png || jpeg;
}

bool supported(const std::string &mime, const std::string &url) {
    std::string m = mime;
    for (char &c : m) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (m == "image/png" || m == "image/jpeg" || m == "image/jpg") return true;
    if (!m.empty()) return false;
    std::string u = url;
    const std::size_t q = u.find('?');
    if (q != std::string::npos) u.resize(q);
    for (char &c : u) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return (u.size() >= 4 && u.compare(u.size() - 4, 4, ".png") == 0) ||
           (u.size() >= 4 && u.compare(u.size() - 4, 4, ".jpg") == 0) ||
           (u.size() >= 5 && u.compare(u.size() - 5, 5, ".jpeg") == 0);
}

} // namespace

const char *artworkKindName(ArtworkKind k) {
    switch (k) {
    case ArtworkKind::Hero: return "Hero";
    case ArtworkKind::Grid: return "Grid";
    case ArtworkKind::Logo: return "Logo";
    case ArtworkKind::Icon: return "Icon";
    }
    return "Grid";
}

float titleMatchScore(const std::string &q, const std::string &c) {
    const std::string a = normalize(q), b = normalize(c);
    if (a.empty() || b.empty()) return 0.0f;
    if (a == b) return 1.0f;
    if (a.size() >= b.size() && a.compare(0, b.size(), b) == 0) return 0.94f;
    if (b.size() >= a.size() && b.compare(0, a.size(), a) == 0) return 0.92f;
    const size_t n = std::max(a.size(), b.size());
    if (n > 128) return 0.0f;
    std::vector<unsigned> prev(b.size() + 1), cur(b.size() + 1);
    for (size_t j = 0; j <= b.size(); ++j) prev[j] = static_cast<unsigned>(j);
    for (size_t i = 1; i <= a.size(); ++i) {
        cur[0] = static_cast<unsigned>(i);
        for (size_t j = 1; j <= b.size(); ++j)
            cur[j] = std::min({prev[j] + 1, cur[j - 1] + 1, prev[j - 1] + (a[i - 1] == b[j - 1] ? 0u : 1u)});
        prev.swap(cur);
    }
    return std::max(0.0f, 1.0f - static_cast<float>(prev[b.size()]) / static_cast<float>(n));
}

bool searchGames(const std::string &key, const std::string &title, std::vector<GameResult> &out, std::string &error,
                 CancelCheck shouldCancel, void *cancelContext) {
    out.clear();
    if (key.empty() || title.empty()) {
        error = "Enter an API key and game title";
        return false;
    }
    if (isCancelled(shouldCancel, cancelContext)) {
        error = "Request cancelled";
        return false;
    }
    std::string body;
    if (!request(key, std::string(Api) + "/search/autocomplete/" + encode(title), body, error, shouldCancel,
                 cancelContext))
        return false;
    if (isCancelled(shouldCancel, cancelContext)) {
        error = "Request cancelled";
        return false;
    }
    std::vector<GameResult> parsed;
    if (!parseSearchResponse(body, parsed, error)) return false;
    for (GameResult &g : parsed) {
        g.matchScore = titleMatchScore(title, g.name);
        out.push_back(std::move(g));
    }
    std::stable_sort(out.begin(), out.end(), [](const GameResult &a, const GameResult &b) {
        return a.matchScore > b.matchScore;
    });
    return true;
}

bool fetchAssets(const std::string &key, std::uint64_t gameId, ArtworkKind kind, std::vector<ArtworkAsset> &out,
                 std::string &error, CancelCheck shouldCancel, void *cancelContext) {
    out.clear();
    if (key.empty() || gameId == 0) {
        error = "Missing API key or SteamGridDB game mapping";
        return false;
    }
    if (isCancelled(shouldCancel, cancelContext)) {
        error = "Request cancelled";
        return false;
    }
    const char *ep = kind == ArtworkKind::Hero ? "heroes" : kind == ArtworkKind::Logo ? "logos"
                      : kind == ArtworkKind::Icon ? "icons" : "grids";
    // Explicit pagination + PNG/JPEG filter keep the response bounded and avoid
    // huge multi-megabyte asset lists timing out on the console network stack.
    const bool rasterGridHero = (kind == ArtworkKind::Grid || kind == ArtworkKind::Hero);
    std::string url = std::string(Api) + "/" + ep + "/game/" + std::to_string(gameId) +
                      "?types=static&limit=50&page=0";
    if (rasterGridHero) url += "&mimes=image/png,image/jpeg";
    std::string body;
    if (!request(key, url, body, error, shouldCancel, cancelContext)) return false;
    if (isCancelled(shouldCancel, cancelContext)) {
        error = "Request cancelled";
        return false;
    }
    std::vector<ArtworkAsset> parsed;
    if (!parseAssetsResponse(body, parsed, error)) return false;
    for (ArtworkAsset &a : parsed) {
        if (!safeUrl(a.url) || !supported(a.mime, a.url)) continue;
        if (!safeUrl(a.thumb)) a.thumb = a.url;
        out.push_back(std::move(a));
    }
    return true;
}

bool downloadImage(const std::string &url, const std::string &destination, std::string &error,
                   CancelCheck shouldCancel, void *cancelContext) {
    if (isCancelled(shouldCancel, cancelContext)) {
        error = "Request cancelled";
        return false;
    }
    if (!safeUrl(url) || destination.empty()) {
        error = "Unsupported SteamGridDB image URL";
        return false;
    }
    CURL *c = curl_easy_init();
    if (!c) {
        error = "HTTP client unavailable";
        return false;
    }
    CancelInfo cancellation{};
    curl_easy_setopt(c, CURLOPT_URL, url.c_str());
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT_MS, 6000L);
    curl_easy_setopt(c, CURLOPT_TIMEOUT_MS, 30000L);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, receiveFile);
    setCommonOptions(c, cancellation, shouldCancel, cancelContext);

    CURLcode rc = CURLE_OK;
    long status = 0;
    bool keep = false;
    for (int attempt = 0; attempt < 2 && !keep; ++attempt) {
        if (isCancelled(shouldCancel, cancelContext)) {
            error = "Request cancelled";
            break;
        }
        FILE *f = std::fopen(destination.c_str(), "wb");
        if (!f) {
            error = "Cannot create temporary image";
            break;
        }
        FileSink sink;
        sink.f = f;
        curl_easy_setopt(c, CURLOPT_WRITEDATA, &sink);
        rc = curl_easy_perform(c);
        status = 0;
        if (rc == CURLE_OK) curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &status);
        const bool closed = std::fclose(f) == 0;
        const bool validImage = closed && sink.bytes > 0 && !sink.overflow && validRasterFile(destination);
        if (rc == CURLE_OK && status == 200 && validImage) {
            keep = true;
            break;
        }
        std::remove(destination.c_str());
        if (isCancelled(shouldCancel, cancelContext)) break;
        const bool transient = !sink.overflow && ((rc != CURLE_OK && transientCurl(rc)) ||
                                                  (rc == CURLE_OK && transientStatus(status)));
        LOG_WARN("sgdb: image download fail attempt=%d rc=%d(%s) status=%ld bytes=%zu retry=%d", attempt + 1,
                 static_cast<int>(rc), curl_easy_strerror(rc), status, sink.bytes,
                 (attempt == 0 && transient && !isCancelled(shouldCancel, cancelContext)) ? 1 : 0);
        if (attempt == 0 && transient) continue;
        if (sink.overflow) error = "Image exceeds 16 MiB";
        else if (rc != CURLE_OK) error = std::string("Download failed: ") + curl_easy_strerror(rc);
        else if (status != 200) error = "Image server returned HTTP " + std::to_string(status);
        else error = "Server did not return a valid PNG/JPEG image";
        break;
    }
    curl_easy_cleanup(c);
    if (!keep) {
        if (isCancelled(shouldCancel, cancelContext)) error = "Request cancelled";
        return false;
    }
    return true;
}

} // namespace desknx::steamgriddb
