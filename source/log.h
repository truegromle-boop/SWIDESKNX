#pragma once

#include <cstdint>

// Minimal, dependency-free logging for DeskNX.
//
// The Switch implementation writes to sdmc:/switch/DeskNX/desknx.log, mirrors
// every line to stdout (useful with `nxlink -s`) and flushes each line so a
// fatal error does not lose the last stage. The host implementation writes to
// stderr; it never touches Switch services.
enum class LogLevel : int {
    Debug = 0,
    Info = 1,
    Warn = 2,
    Error = 3,
};

void logInit(const char *appName, const char *appVersion);
void logShutdown();
void logSetVerbose(bool verbose);
bool logReady();
void logWrite(LogLevel level, const char *fmt, ...)
#if defined(__GNUC__) || defined(__clang__)
    __attribute__((format(printf, 2, 3)))
#endif
    ;
void logWriteResult(LogLevel level, const char *what, uint32_t rc);
// Periodic log maintenance, e.g. refreshing the live snapshot. Safe to call
// from the main thread.
void logTick();
void logInstallCrashHandlers();

#define LOG_DEBUG(...) logWrite(LogLevel::Debug, __VA_ARGS__)
#define LOG_INFO(...) logWrite(LogLevel::Info, __VA_ARGS__)
#define LOG_WARN(...) logWrite(LogLevel::Warn, __VA_ARGS__)
#define LOG_ERROR(...) logWrite(LogLevel::Error, __VA_ARGS__)
