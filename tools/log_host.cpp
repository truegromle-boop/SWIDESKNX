#include "../source/log.h"

#include <cstdarg>
#include <cstdio>

// Host harness logger: stderr only. It must never write into the fixture
// directories or require Switch services.
namespace {
bool gReady = false;
bool gVerbose = false;

const char *levelName(LogLevel level) {
    switch (level) {
    case LogLevel::Debug: return "D";
    case LogLevel::Info: return "I";
    case LogLevel::Warn: return "W";
    case LogLevel::Error: return "E";
    }
    return "?";
}
} // namespace

void logInit(const char *appName, const char *appVersion) {
    if (gReady) return;
    gReady = true;
    std::fprintf(stderr, "=== %s %s host log ===\n", appName ? appName : "app", appVersion ? appVersion : "?");
    std::fflush(stderr);
}

void logShutdown() {
    if (!gReady) return;
    std::fprintf(stderr, "=== host log end ===\n");
    std::fflush(stderr);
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
    std::fprintf(stderr, "[host] %s %s\n", levelName(level), msg);
    std::fflush(stderr);
}

void logWriteResult(LogLevel level, const char *what, uint32_t rc) {
    logWrite(level, "%s rc=0x%08X", what ? what : "result", rc);
}

void logTick() {}

void logInstallCrashHandlers() {}
