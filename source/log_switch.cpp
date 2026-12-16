#include "log.h"

#include <switch.h>

#include <algorithm>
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
constexpr size_t kMaxLogBytes = 512u * 1024u;

int gFd = -1;
bool gReady = false;
bool gVerbose = false;
u64 gStartTick = 0;
u64 gTickFreq = 19200000ull;
volatile std::sig_atomic_t gInFatal = 0;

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
void writeAll(int fd, const char *data, size_t len) {
    if (fd < 0) return;
    size_t off = 0;
    while (off < len) {
        const ssize_t n = ::write(fd, data + off, len - off);
        if (n > 0) {
            off += static_cast<size_t>(n);
        } else if (n < 0 && errno == EINTR) {
            continue;
        } else {
            break;
        }
    }
}

void writeRaw(const char *line, size_t len) {
    writeAll(gFd, line, len);
    // stdout is mirrored by nxlink -s; it is harmless (and invisible) when
    // launched from hbmenu or DBI.
    writeAll(STDOUT_FILENO, line, len);
}

} // namespace

void logInit(const char *appName, const char *appVersion) {
    if (gReady) return;
    gStartTick = armGetSystemTick();
    const u64 freq = armGetSystemTickFreq();
    if (freq != 0) gTickFreq = freq;

    ensureLogDir();
    rotateIfNeeded();
    gFd = ::open(kLogPath, O_WRONLY | O_CREAT | O_APPEND, 0666);
    if (gFd >= 0) {
        // Route libc/library diagnostics (assert failures, pure-virtual calls,
        // allocation errors) into the same log file on the SD card.
        std::freopen(kLogPath, "ab", stderr);
    }
    gReady = true;

    LOG_INFO("=== %s %s log start (tick_freq=%llu) ===", appName ? appName : "app",
             appVersion ? appVersion : "?", static_cast<unsigned long long>(gTickFreq));
}

void logShutdown() {
    if (!gReady) return;
    LOG_INFO("=== log end ===");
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
}

void logWriteResult(LogLevel level, const char *what, uint32_t rc) {
    logWrite(level, "%s rc=0x%08X", what ? what : "result", rc);
}

// Replace newlib's assert reporter so a failed assertion names the expression,
// file and line in desknx.log before aborting (the crash signal handler logs
// the SIGABRT that follows).
extern "C" void __assert_func(const char *file, int line, const char *func, const char *expr) __attribute__((noreturn));
extern "C" void __assert_func(const char *file, int line, const char *func, const char *expr) {
    LOG_ERROR("assertion failed: %s at %s:%d (%s)", expr ? expr : "?", file ? file : "?", line, func ? func : "?");
    if (gFd >= 0) fsync(gFd);
    std::abort();
}

void logInstallCrashHandlers() {
    std::set_terminate([] {
        LOG_ERROR("std::terminate called");
        logShutdown();
        std::abort();
    });
    std::set_new_handler([] {
        LOG_ERROR("out of memory (operator new)");
        logShutdown();
        std::abort();
    });

    auto fatalSignal = [](int sig) {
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
