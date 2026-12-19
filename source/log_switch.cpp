#include "log.h"
#include "log_ring.h"

#include <switch.h>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <csignal>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <new>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace {

constexpr const char *kLogDir = "sdmc:/switch/DeskNX";
constexpr const char *kLogPath = "sdmc:/switch/DeskNX/desknx.log";
constexpr const char *kPrevLogPath = "sdmc:/switch/DeskNX/desknx-prev.log";
constexpr const char *kLiveLogPath = "sdmc:/switch/DeskNX/desknx-live.log";
constexpr const char *kLastLogPath = "sdmc:/switch/DeskNX/desknx-last.log";
constexpr const char *kLastTempPath = "sdmc:/switch/DeskNX/desknx-last.log.tmp";
constexpr const char *kLastBackupPath = "sdmc:/switch/DeskNX/desknx-last.log.bak";
constexpr size_t kMaxLogBytes = 512u * 1024u;
constexpr size_t kLiveTailBytes = desknx::logring::TailBuffer::kCapacity;
constexpr size_t kAppTextMax = 64;
constexpr u64 kLiveSnapshotIntervalSec = 15;

int gFd = -1;
bool gReady = false;
bool gVerbose = false;
u64 gStartTick = 0;
u64 gTickFreq = 19200000ull;
volatile std::sig_atomic_t gInFatal = 0;
// Set at the very start of every crash path (fatal signal, std::terminate,
// operator new failure, assert) so logging never takes the ring Mutex or
// writes the live snapshot (SD I/O) before the process aborts.
volatile std::sig_atomic_t gNoSnapshot = 0;

desknx::logring::TailBuffer gRing;
Mutex gRingMutex = 0;
// One extra byte lets startup check whether the tail begins at a line boundary.
char gSnapshot[kLiveTailBytes + 1];
std::atomic_flag gSnapshotBusy = ATOMIC_FLAG_INIT;
bool gSnapshotArmed = false;
bool gSnapshotDirty = false;
u64 gLastSnapshotTick = 0;
char gAppName[kAppTextMax] = "app";
char gAppVersion[kAppTextMax] = "?";

const char *levelName(LogLevel level) {
    switch (level) {
    case LogLevel::Debug: return "D";
    case LogLevel::Info: return "I";
    case LogLevel::Warn: return "W";
    case LogLevel::Error: return "E";
    }
    return "?";
}

bool isDirectory(const char *path) {
    struct stat st {};
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

void ensureLogDir() {
    if (!isDirectory("sdmc:/switch")) mkdir("sdmc:/switch", 0777);
    if (!isDirectory(kLogDir)) mkdir(kLogDir, 0777);
}

void rotateIfNeeded() {
    struct stat st {};
    if (stat(kLogPath, &st) != 0 || st.st_size <= static_cast<off_t>(kMaxLogBytes)) return;
    remove(kPrevLogPath);
    rename(kLogPath, kPrevLogPath);
}

// Raw-descriptor writes keep the crash path free of stdio locks. The log is
// written line by line, so even a sudden fatal error leaves the last stage on
// the SD card.
bool writeAll(int fd, const char *data, size_t len) {
    if (fd < 0) return false;
    size_t off = 0;
    while (off < len) {
        const ssize_t n = ::write(fd, data + off, len - off);
        if (n > 0) {
            off += static_cast<size_t>(n);
        } else if (n < 0 && errno == EINTR) {
            continue;
        } else {
            return false;
        }
    }
    return true;
}

bool publishLastLog() {
    if (rename(kLastTempPath, kLastLogPath) == 0) return true;
    // Some filesystems cannot rename over an existing file. Keep the old
    // snapshot recoverable until the new one has been moved into place.
    if (errno != EEXIST) return false;
    if (remove(kLastBackupPath) != 0 && errno != ENOENT) return false;
    if (rename(kLastLogPath, kLastBackupPath) != 0) return false;
    if (rename(kLastTempPath, kLastLogPath) != 0) {
        rename(kLastBackupPath, kLastLogPath);
        return false;
    }
    remove(kLastBackupPath);
    return true;
}

// Called before rotation and before arming live snapshots. Read only the
// final window, never modifying the source or publishing a partial write.
void saveLastLog() {
    const int src = ::open(kLogPath, O_RDONLY);
    if (src < 0) return;
    const off_t end = ::lseek(src, 0, SEEK_END);
    const off_t window = static_cast<off_t>(sizeof(gSnapshot));
    const off_t start = end > window ? end - window : 0;
    if (end <= 0 || ::lseek(src, start, SEEK_SET) != start) {
        ::close(src);
        return;
    }
    const size_t len = static_cast<size_t>(end - start);
    size_t got = 0;
    while (got < len) {
        const ssize_t n = ::read(src, gSnapshot + got, len - got);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
        got += static_cast<size_t>(n);
    }
    if (::close(src) != 0 || got != len) return;

    size_t first = 0;
    if (len > kLiveTailBytes) {
        while (first < len && gSnapshot[first] != '\n') ++first;
        if (first == len) return;
        ++first;
    }
    size_t last = len;
    while (last > first && gSnapshot[last - 1] != '\n') --last;
    if (first == last) return;

    const int dst = ::open(kLastTempPath, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (dst < 0) return;
    const bool saved = writeAll(dst, gSnapshot + first, last - first) && fsync(dst) == 0;
    if (::close(dst) != 0 || !saved || !publishLastLog()) remove(kLastTempPath);
}

void writeRaw(const char *line, size_t len) {
    writeAll(gFd, line, len);
    // stdout is mirrored by nxlink -s; it is harmless (and invisible) when
    // launched from hbmenu or DBI.
    writeAll(STDOUT_FILENO, line, len);
}

void copyText(char *dst, size_t cap, const char *src, const char *fallback) {
    if (!src) src = fallback;
    if (cap == 0) return;
    size_t i = 0;
    while (i + 1 < cap && src[i] != '\0') {
        dst[i] = src[i];
        ++i;
    }
    dst[i] = '\0';
}

// Best-effort snapshot for FTP readers while the main log is held open.
// The ring mutex is only held while copying the tail, never during SD writes.
void writeLiveSnapshot(bool force) {
    if (gNoSnapshot || gInFatal) return;
    if (gSnapshotBusy.test_and_set(std::memory_order_acquire)) return;

    size_t len = 0;
    bool have = false;
    mutexLock(&gRingMutex);
    if (gSnapshotArmed && (force || gSnapshotDirty)) {
        len = gRing.copyTo(gSnapshot, kLiveTailBytes);
        gSnapshotDirty = false;
        gLastSnapshotTick = armGetSystemTick();
        have = true;
    }
    mutexUnlock(&gRingMutex);

    if (have) {
        const u64 writeStart = armGetSystemTick();
        const int fd = ::open(kLiveLogPath, O_WRONLY | O_CREAT | O_TRUNC, 0666);
        if (fd >= 0) {
            char header[192];
            const int n = std::snprintf(header, sizeof(header), "=== %s %s live log snapshot (tail) ===\n", gAppName,
                                        gAppVersion);
            if (n > 0) {
                const size_t hlen = std::min<size_t>(static_cast<size_t>(n), sizeof(header) - 1);
                writeAll(fd, header, hlen);
            }
            if (len > 0) writeAll(fd, gSnapshot, len);
            fsync(fd);
            ::close(fd);
        }
        const u64 elapsed = armGetSystemTick() - writeStart;
        if (gTickFreq && elapsed > gTickFreq / 50) {
            // Raw only: logging recursively here would schedule another snapshot.
            char note[96];
            const int size = std::snprintf(note, sizeof(note), "W log: live snapshot slow ms=%llu\n",
                                           (unsigned long long)(elapsed * 1000 / gTickFreq));
            if (size > 0 && size < int(sizeof(note))) writeRaw(note, size);
        }
    }
    gSnapshotBusy.clear(std::memory_order_release);
}

} // namespace

void logInit(const char *appName, const char *appVersion) {
    if (gReady) return;
    copyText(gAppName, sizeof(gAppName), appName, "app");
    copyText(gAppVersion, sizeof(gAppVersion), appVersion, "?");
    gStartTick = armGetSystemTick();
    const u64 freq = armGetSystemTickFreq();
    if (freq != 0) gTickFreq = freq;

    ensureLogDir();
    if (!gSnapshotBusy.test_and_set(std::memory_order_acquire)) {
        saveLastLog();
        gSnapshotBusy.clear(std::memory_order_release);
    }
    rotateIfNeeded();
    gFd = ::open(kLogPath, O_WRONLY | O_CREAT | O_APPEND, 0666);
    if (gFd >= 0) {
        // Route libc/library diagnostics (assert failures, pure-virtual calls,
        // allocation errors) into the same log file on the SD card.
        std::freopen(kLogPath, "ab", stderr);
    }
    gReady = true;

    mutexLock(&gRingMutex);
    gRing.clear();
    gSnapshotArmed = true;
    gSnapshotDirty = true;
    gLastSnapshotTick = armGetSystemTick();
    mutexUnlock(&gRingMutex);

    LOG_INFO("=== %s %s log start (tick_freq=%llu) ===", appName ? appName : "app",
             appVersion ? appVersion : "?", static_cast<unsigned long long>(gTickFreq));
    writeLiveSnapshot(true);
}

void logShutdown() {
    if (!gReady) return;
    LOG_INFO("=== log end ===");
    if (!gNoSnapshot && !gInFatal) writeLiveSnapshot(true);
    if (gFd >= 0) {
        fsync(gFd);
        ::close(gFd);
        gFd = -1;
    }
    gReady = false;
}

void logSetVerbose(bool verbose) { gVerbose = verbose; }

bool logReady() { return gReady; }

void logWrite(LogLevel level, const char *fmt, ...) {
    if (!fmt) return;
    if (level == LogLevel::Debug && !gVerbose) return;

    char msg[1024];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(msg, sizeof(msg), fmt, args);
    va_end(args);
    msg[sizeof(msg) - 1] = '\0';

    const u64 now = armGetSystemTick();
    double seconds = 0.0;
    if (now >= gStartTick && gTickFreq > 0) {
        seconds = static_cast<double>(now - gStartTick) / static_cast<double>(gTickFreq);
    }
    char line[1200];
    const int n = std::snprintf(line, sizeof(line), "[%9.3f] %s %s\n", seconds, levelName(level), msg);
    if (n <= 0) return;
    const size_t len = std::min<size_t>(static_cast<size_t>(n), sizeof(line) - 1);
    writeRaw(line, len);

    // Crash paths skip the ring and live snapshot: a fault or abort must not
    // block on the ring Mutex or SD card I/O before terminating.
    if (gNoSnapshot || gInFatal) return;
    bool due = false;
    mutexLock(&gRingMutex);
    gRing.append(line, len);
    gSnapshotDirty = true;
    due = desknx::logring::snapshotDue(gSnapshotArmed, gSnapshotDirty, armGetSystemTick(), gLastSnapshotTick,
                                       gTickFreq * kLiveSnapshotIntervalSec);
    mutexUnlock(&gRingMutex);
    if (due) writeLiveSnapshot(false);
}

void logTick() {
    if (!gReady) return;
    if (gNoSnapshot || gInFatal) return;
    bool due = false;
    mutexLock(&gRingMutex);
    due = desknx::logring::snapshotDue(gSnapshotArmed, gSnapshotDirty, armGetSystemTick(), gLastSnapshotTick,
                                       gTickFreq * kLiveSnapshotIntervalSec);
    mutexUnlock(&gRingMutex);
    if (due) writeLiveSnapshot(false);
}

void logWriteResult(LogLevel level, const char *what, uint32_t rc) {
    logWrite(level, "%s rc=0x%08X", what ? what : "result", rc);
}

// Replace newlib's assert reporter so a failed assertion names the expression,
// file and line in desknx.log before aborting (the crash signal handler logs
// the SIGABRT that follows).
extern "C" void __assert_func(const char *file, int line, const char *func, const char *expr) __attribute__((noreturn));
extern "C" void __assert_func(const char *file, int line, const char *func, const char *expr) {
    gNoSnapshot = 1;
    LOG_ERROR("assertion failed: %s at %s:%d (%s)", expr ? expr : "?", file ? file : "?", line, func ? func : "?");
    if (gFd >= 0) fsync(gFd);
    std::abort();
}

void logInstallCrashHandlers() {
    std::set_terminate([] {
        gNoSnapshot = 1;
        LOG_ERROR("std::terminate called");
        logShutdown();
        std::abort();
    });
    std::set_new_handler([] {
        gNoSnapshot = 1;
        LOG_ERROR("out of memory (operator new)");
        logShutdown();
        std::abort();
    });

    auto fatalSignal = [](int sig) {
        gNoSnapshot = 1;
        if (!gInFatal) {
            gInFatal = 1;
            LOG_ERROR("fatal signal %d", sig);
            if (gFd >= 0) fsync(gFd);
        }
        // Re-raise with the default handler so Atmosphère still produces its
        // crash report with the original fault.
        std::signal(sig, SIG_DFL);
        std::raise(sig);
    };
    std::signal(SIGSEGV, fatalSignal);
    std::signal(SIGABRT, fatalSignal);
    std::signal(SIGILL, fatalSignal);
    std::signal(SIGFPE, fatalSignal);
#ifdef SIGBUS
    std::signal(SIGBUS, fatalSignal);
#endif
}
