// GitHub release updater networking for DeskNX (libcurl, HTTPS-only).
// Original implementation; parsing/validation lives in update_util.cpp.

#include "github_updater.h"
#include "log.h"
#include "update_retry.h"
#include "version.h"

#include <curl/curl.h>
#include <switch.h>

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include <unistd.h>

static_assert(static_cast<int>(CURLE_OK) == 0, "CURLE_OK changed");
static_assert(static_cast<int>(CURLE_COULDNT_RESOLVE_HOST) == desknx::update::kCurlCouldntResolveHost,
              "CURLE_COULDNT_RESOLVE_HOST changed");
static_assert(static_cast<int>(CURLE_COULDNT_CONNECT) == desknx::update::kCurlCouldntConnect,
              "CURLE_COULDNT_CONNECT changed");
static_assert(static_cast<int>(CURLE_PARTIAL_FILE) == desknx::update::kCurlPartialFile,
              "CURLE_PARTIAL_FILE changed");
static_assert(static_cast<int>(CURLE_OPERATION_TIMEDOUT) == desknx::update::kCurlTimeout,
              "CURLE_OPERATION_TIMEDOUT changed");
static_assert(static_cast<int>(CURLE_GOT_NOTHING) == desknx::update::kCurlGotNothing,
              "CURLE_GOT_NOTHING changed");
static_assert(static_cast<int>(CURLE_SEND_ERROR) == desknx::update::kCurlSendError, "CURLE_SEND_ERROR changed");
static_assert(static_cast<int>(CURLE_RECV_ERROR) == desknx::update::kCurlRecvError, "CURLE_RECV_ERROR changed");

namespace desknx::update {
namespace {

// Larger than libcurl's 16 KiB default: fewer socket recv/callback cycles on
// the Switch CPU, and the stdio buffer batches SD writes into 128 KiB blocks.
constexpr long kCurlBufferBytes = 64L * 1024L;
constexpr size_t kFileIoBufferBytes = 128u * 1024u;

u64 tickFreqHz() {
    static const u64 freq = armGetSystemTickFreq() ? armGetSystemTickFreq() : 19200000ull;
    return freq;
}

u64 ticksToMs(u64 ticks) { return (ticks * 1000ull) / tickFreqHz(); }

struct TransferMetrics {
    u64 elapsedMs = 0;
    u64 totalMs = 0;
    u64 dnsMs = 0;
    u64 connectMs = 0;
    u64 appconnectMs = 0;
    u64 ttfbMs = 0;
    u64 redirectMs = 0;
    long redirectCount = 0;
    u64 avgKibS = 0;
};

TransferMetrics collectTransferMetrics(CURL *c, u64 startTick, u64 bytes) {
    TransferMetrics m;
    const u64 now = armGetSystemTick();
    m.elapsedMs = now >= startTick ? ticksToMs(now - startTick) : 0;
    curl_off_t dnsUs = 0, connectUs = 0, appconnectUs = 0, startTransferUs = 0, totalUs = 0, redirectUs = 0;
    curl_easy_getinfo(c, CURLINFO_NAMELOOKUP_TIME_T, &dnsUs);
    curl_easy_getinfo(c, CURLINFO_CONNECT_TIME_T, &connectUs);
    curl_easy_getinfo(c, CURLINFO_APPCONNECT_TIME_T, &appconnectUs);
    curl_easy_getinfo(c, CURLINFO_STARTTRANSFER_TIME_T, &startTransferUs);
    curl_easy_getinfo(c, CURLINFO_TOTAL_TIME_T, &totalUs);
    curl_easy_getinfo(c, CURLINFO_REDIRECT_TIME_T, &redirectUs);
    curl_easy_getinfo(c, CURLINFO_REDIRECT_COUNT, &m.redirectCount);
    m.dnsMs = static_cast<u64>(std::max<curl_off_t>(0, dnsUs) / 1000);
    m.connectMs = static_cast<u64>(std::max<curl_off_t>(0, connectUs) / 1000);
    m.appconnectMs = static_cast<u64>(std::max<curl_off_t>(0, appconnectUs) / 1000);
    m.ttfbMs = static_cast<u64>(std::max<curl_off_t>(0, startTransferUs) / 1000);
    m.totalMs = static_cast<u64>(std::max<curl_off_t>(0, totalUs) / 1000);
    m.redirectMs = static_cast<u64>(std::max<curl_off_t>(0, redirectUs) / 1000);
    if (m.elapsedMs > 0) m.avgKibS = (bytes * 1000ull) / (m.elapsedMs * 1024ull);
    return m;
}

void logTransfer(const char *kind, const char *name, int attempt, CURLcode rc, long status, u64 bytes,
                 const TransferMetrics &m) {
    LOG_INFO("update: xfer kind=%s name=%s attempt=%d rc=%d status=%ld bytes=%llu elapsed_ms=%llu total_ms=%llu "
             "avg_kib_s=%llu dns_ms=%llu connect_ms=%llu appconnect_ms=%llu ttfb_ms=%llu redir_n=%ld redir_ms=%llu",
             kind, name ? name : "?", attempt, static_cast<int>(rc), status,
             static_cast<unsigned long long>(bytes), static_cast<unsigned long long>(m.elapsedMs),
             static_cast<unsigned long long>(m.totalMs), static_cast<unsigned long long>(m.avgKibS),
             static_cast<unsigned long long>(m.dnsMs), static_cast<unsigned long long>(m.connectMs),
             static_cast<unsigned long long>(m.appconnectMs), static_cast<unsigned long long>(m.ttfbMs),
             m.redirectCount, static_cast<unsigned long long>(m.redirectMs));
}

struct CancelInfo {
    CancelCheck check = nullptr;
    void *context = nullptr;
};

bool isCancelled(CancelCheck shouldCancel, void *cancelContext) {
    return shouldCancel && shouldCancel(cancelContext);
}

int transferProgress(void *opaque, curl_off_t, curl_off_t, curl_off_t, curl_off_t) {
    auto *info = static_cast<CancelInfo *>(opaque);
    return info && info->check && info->check(info->context) ? 1 : 0;
}

void setCommonOptions(CURL *c, CancelInfo &cancellation, CancelCheck shouldCancel, void *cancelContext) {
    curl_easy_setopt(c, CURLOPT_USERAGENT, "DeskNX/" DESKNX_VERSION " (GitHub updater)");
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(c, CURLOPT_MAXREDIRS, 5L);
    curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, 1L);
    curl_easy_setopt(c, CURLOPT_SSL_VERIFYHOST, 2L);
    curl_easy_setopt(c, CURLOPT_PROTOCOLS, CURLPROTO_HTTPS);
    curl_easy_setopt(c, CURLOPT_REDIR_PROTOCOLS, CURLPROTO_HTTPS);
    curl_easy_setopt(c, CURLOPT_HTTP_VERSION, CURL_HTTP_VERSION_1_1);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT_MS, 20000L);
    curl_easy_setopt(c, CURLOPT_BUFFERSIZE, kCurlBufferBytes);
    curl_easy_setopt(c, CURLOPT_TCP_NODELAY, 1L);
    curl_easy_setopt(c, CURLOPT_DNS_CACHE_TIMEOUT, 300L);
    cancellation.check = shouldCancel;
    cancellation.context = cancelContext;
    curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, transferProgress);
    curl_easy_setopt(c, CURLOPT_XFERINFODATA, &cancellation);
}

struct BodyBuffer {
    std::string data;
    bool overflow = false;
};

size_t onBody(char *p, size_t s, size_t n, void *u) {
    auto *b = static_cast<BodyBuffer *>(u);
    if (!b || (n && s > static_cast<size_t>(-1) / n)) return 0;
    const size_t z = s * n;
    if (z > MaxReleaseJsonBytes || b->data.size() > MaxReleaseJsonBytes - z) {
        b->overflow = true;
        return 0;
    }
    b->data.append(p, z);
    return z;
}

struct FileSink {
    FILE *f = nullptr;
    uint64_t bytes = 0;
    uint64_t maxBytes = 0;
    uint64_t expected = 0;
    bool overflow = false;
    ProgressFn progress = nullptr;
    void *progressContext = nullptr;
};

size_t onFile(char *p, size_t s, size_t n, void *u) {
    auto *b = static_cast<FileSink *>(u);
    if (!b || !b->f || (n && s > static_cast<size_t>(-1) / n)) return 0;
    const size_t z = s * n;
    if (z > b->maxBytes || b->bytes > b->maxBytes - z) {
        b->overflow = true;
        return 0;
    }
    const size_t w = std::fwrite(p, 1, z, b->f);
    b->bytes += w;
    if (b->progress) b->progress(b->progressContext, b->bytes, b->expected);
    return w;
}

std::string codeForCurl(CURLcode rc) {
    if (rc == CURLE_OPERATION_TIMEDOUT) return "timeout";
    return "network";
}

std::string codeForParseError(const std::string &parseError) {
    if (parseError.find("URL") != std::string::npos) return "unsupported_url";
    if (parseError.find("large") != std::string::npos) return "too_large";
    return "parse";
}

} // namespace

bool fetchLatestRelease(ReleaseInfo &out, std::string &error, std::string &errorCode,
                        CancelCheck shouldCancel, void *cancelContext, TransferBeginFn transferBegin,
                        void *transferBeginContext, TransferDoneFn transferDone, void *transferDoneContext) {
    out = ReleaseInfo{};
    error.clear();
    errorCode.clear();
    if (isCancelled(shouldCancel, cancelContext)) {
        error = "Request cancelled";
        errorCode = "cancelled";
        return false;
    }
    CURL *c = curl_easy_init();
    if (!c) {
        error = "GitHub: HTTP client unavailable";
        errorCode = "network";
        return false;
    }
    curl_slist *headers = nullptr;
    headers = curl_slist_append(headers, "Accept: application/vnd.github+json");
    headers = curl_slist_append(headers, "X-GitHub-Api-Version: 2022-11-28");
    CancelInfo cancellation{};
    BodyBuffer body;
    curl_easy_setopt(c, CURLOPT_URL, kLatestReleaseUrl);
    curl_easy_setopt(c, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, onBody);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &body);
    curl_easy_setopt(c, CURLOPT_TIMEOUT_MS, 30000L);
    setCommonOptions(c, cancellation, shouldCancel, cancelContext);

    CURLcode rc = CURLE_OK;
    long status = 0;
    for (int attempt = 0; attempt < 2; ++attempt) {
        if (isCancelled(shouldCancel, cancelContext)) {
            error = "Request cancelled";
            errorCode = "cancelled";
            break;
        }
        body.data.clear();
        body.overflow = false;
        status = 0;
        if (attempt > 0) curl_easy_setopt(c, CURLOPT_FRESH_CONNECT, 1L);
        LOG_INFO("update: check http begin attempt=%d", attempt + 1);
        if (transferBegin) transferBegin(transferBeginContext);
        const u64 xferStart = armGetSystemTick();
        rc = curl_easy_perform(c);
        if (transferDone) transferDone(transferDoneContext);
        if (rc == CURLE_OK) curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &status);
        const TransferMetrics metrics = collectTransferMetrics(c, xferStart, body.data.size());
        logTransfer("check", "release", attempt + 1, rc, status, body.data.size(), metrics);
        if (rc == CURLE_OK && status == 200 && !body.overflow) {
            LOG_INFO("update: check http ok attempt=%d bytes=%zu", attempt + 1, body.data.size());
            break;
        }
        const bool cancelled = isCancelled(shouldCancel, cancelContext);
        const bool transient = shouldRetryTransport(cancelled, body.overflow, static_cast<int>(rc), status);
        LOG_WARN("update: check http fail attempt=%d rc=%d(%s) status=%ld bytes=%zu overflow=%d cancelled=%d retry=%d",
                 attempt + 1, static_cast<int>(rc), curl_easy_strerror(rc), status, body.data.size(),
                 body.overflow ? 1 : 0, cancelled ? 1 : 0, (attempt == 0 && transient && !cancelled) ? 1 : 0);
        if (cancelled) break;
        if (attempt == 0 && transient) continue;
        break;
    }
    curl_slist_free_all(headers);
    curl_easy_cleanup(c);

    if (isCancelled(shouldCancel, cancelContext)) {
        error = "Request cancelled";
        errorCode = "cancelled";
        return false;
    }
    if (body.overflow) {
        error = "GitHub response too large";
        errorCode = "too_large";
        return false;
    }
    if (rc != CURLE_OK) {
        error = std::string("GitHub: ") + curl_easy_strerror(rc);
        errorCode = codeForCurl(rc);
        return false;
    }
    if (status == 403 || status == 429) {
        error = "GitHub API rate limit or access denied";
        errorCode = "rate_limited";
        return false;
    }
    if (status != 200) {
        error = "GitHub: HTTP " + std::to_string(status);
        errorCode = "http_error";
        return false;
    }
    std::string parseError;
    if (!parseLatestReleaseJson(body.data, out, parseError)) {
        error = "GitHub release: " + parseError;
        errorCode = codeForParseError(parseError);
        LOG_WARN("update: check parse failed: %s", parseError.c_str());
        return false;
    }
    LOG_INFO("update: check ok version=%s nro=%d nsp=%d", out.version.c_str(), out.hasNro ? 1 : 0, out.hasNsp ? 1 : 0);
    return true;
}

AssetDownloader::AssetDownloader() : handle_(curl_easy_init()) {}

AssetDownloader::~AssetDownloader() {
    if (handle_) curl_easy_cleanup(static_cast<CURL *>(handle_));
}

bool AssetDownloader::download(const std::string &url, const std::string &assetName, const std::string &destPath,
                               uint64_t maxBytes, uint64_t expectedSize, const std::string &expectedDigestHex,
                               uint64_t &downloadedOut, std::string &error, std::string &errorCode,
                               ProgressFn progress, void *progressContext, CancelCheck shouldCancel,
                               void *cancelContext, TransferBeginFn transferBegin, void *transferBeginContext,
                               TransferDoneFn transferDone, void *transferDoneContext) {
    downloadedOut = 0;
    error.clear();
    errorCode.clear();
    if (!isAllowedAssetUrl(url, assetName)) {
        error = "Unsupported update URL";
        errorCode = "unsupported_url";
        return false;
    }
    if (maxBytes == 0 || expectedSize > maxBytes) {
        error = "Update asset too large";
        errorCode = "too_large";
        return false;
    }
    if (isCancelled(shouldCancel, cancelContext)) {
        error = "Request cancelled";
        errorCode = "cancelled";
        return false;
    }
    CURL *c = static_cast<CURL *>(handle_);
    if (!c) {
        error = "GitHub: HTTP client unavailable";
        errorCode = "network";
        return false;
    }
    // Reset per-download options but keep libcurl's DNS cache and live
    // connections so the second asset can reuse the redirect host's TLS
    // session instead of repeating DNS + TCP + TLS.
    curl_easy_reset(c);
    std::vector<char> ioBuf(kFileIoBufferBytes);
    remove(destPath.c_str());
    FileSink sink;
    sink.maxBytes = maxBytes;
    sink.expected = expectedSize;
    sink.progress = progress;
    sink.progressContext = progressContext;
    CancelInfo cancellation{};
    curl_easy_setopt(c, CURLOPT_URL, url.c_str());
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, onFile);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &sink);
    curl_easy_setopt(c, CURLOPT_LOW_SPEED_LIMIT, 1024L);
    curl_easy_setopt(c, CURLOPT_LOW_SPEED_TIME, 45L);
    curl_easy_setopt(c, CURLOPT_TIMEOUT_MS, 600000L);
    setCommonOptions(c, cancellation, shouldCancel, cancelContext);

    CURLcode rc = CURLE_OK;
    long status = 0;
    bool ok = true;
    for (int attempt = 0; attempt < 2; ++attempt) {
        if (isCancelled(shouldCancel, cancelContext)) break;
        remove(destPath.c_str());
        FILE *outFile = std::fopen(destPath.c_str(), "wb");
        if (!outFile) {
            remove(destPath.c_str());
            downloadedOut = 0;
            error = "Cannot create update file";
            errorCode = "write_failed";
            return false;
        }
        // Batch SD writes: libcurl delivers up to 64 KiB per callback, stdio
        // flushes to the SD card in 128 KiB blocks instead of tiny chunks.
        std::setvbuf(outFile, ioBuf.data(), _IOFBF, ioBuf.size());
        sink.f = outFile;
        sink.bytes = 0;
        sink.overflow = false;
        if (attempt > 0) {
            // Reset the UI progress from the failed attempt and force a new
            // connection for the retry.
            if (sink.progress) sink.progress(sink.progressContext, 0, sink.expected);
            curl_easy_setopt(c, CURLOPT_FRESH_CONNECT, 1L);
        }
        LOG_INFO("update: download begin name=%s expected=%llu attempt=%d", assetName.c_str(),
                 static_cast<unsigned long long>(expectedSize), attempt + 1);
        // Boost a fallback worker priority for the network syscall only; the
        // matching transferDone callback restores it immediately after
        // curl_easy_perform, before metrics/fflush/fsync/fclose/SHA-256/validation.
        if (transferBegin) transferBegin(transferBeginContext);
        const u64 xferStart = armGetSystemTick();
        rc = curl_easy_perform(c);
        if (transferDone) transferDone(transferDoneContext);
        status = 0;
        if (rc == CURLE_OK) curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &status);
        const TransferMetrics metrics = collectTransferMetrics(c, xferStart, sink.bytes);
        logTransfer("download", assetName.c_str(), attempt + 1, rc, status, sink.bytes, metrics);
        ok = true;
        const u64 flushStart = armGetSystemTick();
        if (rc == CURLE_OK) ok = std::fflush(outFile) == 0;
        const u64 flushMs = ticksToMs(armGetSystemTick() - flushStart);
        u64 fsyncMs = 0;
        if (ok) {
            const int fd = fileno(outFile);
            const u64 fsyncStart = armGetSystemTick();
            if (fd >= 0) fsync(fd);
            fsyncMs = ticksToMs(armGetSystemTick() - fsyncStart);
        }
        const u64 closeStart = armGetSystemTick();
        if (std::fclose(outFile) != 0) ok = false;
        const u64 closeMs = ticksToMs(armGetSystemTick() - closeStart);
        LOG_INFO("update: download post name=%s attempt=%d flush_ms=%llu fsync_ms=%llu close_ms=%llu",
                 assetName.c_str(), attempt + 1, static_cast<unsigned long long>(flushMs),
                 static_cast<unsigned long long>(fsyncMs), static_cast<unsigned long long>(closeMs));
        sink.f = nullptr;
        downloadedOut = sink.bytes;

        const bool cancelled = isCancelled(shouldCancel, cancelContext);
        const bool attemptOk = rc == CURLE_OK && status == 200 && !sink.overflow && ok;
        if (attemptOk && !cancelled) break;
        LOG_WARN("update: download fail name=%s attempt=%d rc=%d(%s) bytes=%llu", assetName.c_str(), attempt + 1,
                 static_cast<int>(rc), curl_easy_strerror(rc), static_cast<unsigned long long>(sink.bytes));
        remove(destPath.c_str());
        if (cancelled) break;
        const bool transient = shouldRetryTransport(cancelled, sink.overflow, static_cast<int>(rc), status);
        if (attempt == 0 && transient) {
            LOG_INFO("update: download retry name=%s attempt=%d", assetName.c_str(), attempt + 2);
            continue;
        }
        break;
    }

    if (isCancelled(shouldCancel, cancelContext)) {
        remove(destPath.c_str());
        error = "Request cancelled";
        errorCode = "cancelled";
        return false;
    }
    if (sink.overflow) {
        remove(destPath.c_str());
        error = "Update asset too large";
        errorCode = "too_large";
        return false;
    }
    if (rc != CURLE_OK) {
        remove(destPath.c_str());
        error = std::string("GitHub download: ") + curl_easy_strerror(rc);
        errorCode = codeForCurl(rc);
        return false;
    }
    if (status != 200) {
        remove(destPath.c_str());
        error = "GitHub download: HTTP " + std::to_string(status);
        errorCode = "http_error";
        return false;
    }
    if (!ok) {
        remove(destPath.c_str());
        error = "Cannot write update file";
        errorCode = "write_failed";
        return false;
    }
    if (sink.bytes == 0) {
        remove(destPath.c_str());
        error = "GitHub returned an empty file";
        errorCode = "download_failed";
        return false;
    }
    if (expectedSize > 0 && sink.bytes != expectedSize) {
        remove(destPath.c_str());
        error = "Update size mismatch";
        errorCode = "size_mismatch";
        return false;
    }
    if (!expectedDigestHex.empty()) {
        std::string actual;
        const u64 hashStart = armGetSystemTick();
        const bool hashed = sha256FileHex(destPath, actual);
        const u64 hashMs = ticksToMs(armGetSystemTick() - hashStart);
        if (!hashed || actual != expectedDigestHex) {
            remove(destPath.c_str());
            error = "Update digest mismatch";
            errorCode = "digest_mismatch";
            LOG_WARN("update: digest mismatch name=%s hash_ms=%llu", assetName.c_str(),
                     static_cast<unsigned long long>(hashMs));
            return false;
        }
        LOG_INFO("update: digest ok name=%s hash_ms=%llu", assetName.c_str(),
                 static_cast<unsigned long long>(hashMs));
    }
    LOG_INFO("update: download ok name=%s bytes=%llu", assetName.c_str(),
             static_cast<unsigned long long>(sink.bytes));
    return true;
}

} // namespace desknx::update
