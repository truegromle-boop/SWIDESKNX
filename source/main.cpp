// DeskNX entry point (Nintendo Switch / libnx).
//
// The whole UI is rendered into a software Canvas by App::frame(); this file
// only owns the window framebuffer, the main loop, input sampling and timing.
// The same UI loop also runs inside the optional HOME-menu (qlaunch) package,
// where platform->menuHostPoll()/menuHostWaitBackground() drive applet messages
// and foreground handoffs instead of appletMainLoop().

#include "app.h"
#include "app_entry.h"
#include "gfx.h"
#include "log.h"
#include "platform.h"
#include "version.h"

#include <switch.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <memory>

std::unique_ptr<Platform> createPlatform();

namespace {

constexpr int kWidth = 1280;
constexpr int kHeight = 720;

bool presentCanvas(Framebuffer &fb, const Canvas &canvas) {
    u32 stride = 0;
    void *base = framebufferBegin(&fb, &stride);
    if (!base) {
        static bool warned = false;
        if (!warned) {
            warned = true;
            LOG_ERROR("main: framebufferBegin returned null");
        }
        return false;
    }
    if (stride == 0) stride = static_cast<u32>(canvas.w) * 4u;
    uint8_t *dst = static_cast<uint8_t *>(base);
    const uint8_t *src = reinterpret_cast<const uint8_t *>(canvas.px.data());
    const size_t canvasRowBytes = static_cast<size_t>(canvas.w) * sizeof(RGBA);
    const size_t fbRowBytes = static_cast<size_t>(stride); // stride is bytes per row
    const size_t copyBytes = std::min(canvasRowBytes, fbRowBytes);
    if (copyBytes > 0) {
        if (fbRowBytes == canvasRowBytes && copyBytes == canvasRowBytes) {
            // Fast path: contiguous linear framebuffer — one copy for the whole screen.
            std::memcpy(dst, src, canvasRowBytes * static_cast<size_t>(canvas.h));
        } else {
            for (int y = 0; y < canvas.h; ++y) {
                std::memcpy(dst + static_cast<size_t>(y) * fbRowBytes, src + static_cast<size_t>(y) * canvasRowBytes,
                            copyBytes);
            }
        }
    }
    framebufferEnd(&fb);
    return true;
}

} // namespace

int desknxRunUi() {
    Framebuffer fb {};
    NWindow *win = nwindowGetDefault();
    if (!win) {
        LOG_ERROR("main: nwindowGetDefault returned null");
        logShutdown();
        return 1;
    }
    Result rc = framebufferCreate(&fb, win, kWidth, kHeight, PIXEL_FORMAT_RGBA_8888, 2);
    if (R_FAILED(rc)) {
        logWriteResult(LogLevel::Error, "main: framebufferCreate failed", rc);
        logShutdown();
        return 1;
    }
    LOG_INFO("main: framebuffer created (%dx%d, 2 buffers)", kWidth, kHeight);

    rc = framebufferMakeLinear(&fb);
    if (R_FAILED(rc)) {
        logWriteResult(LogLevel::Error, "main: framebufferMakeLinear failed", rc);
        framebufferClose(&fb);
        logShutdown();
        return 1;
    }
    LOG_INFO("main: framebuffer is linear");

    std::unique_ptr<Platform> platform = createPlatform();
    LOG_INFO("main: platform created");
    const bool hostMode = platform->isHomeMenuHost();
    LOG_INFO("main: home menu host mode=%d", hostMode ? 1 : 0);
    App app(*platform);
    LOG_INFO("main: app constructed");
    if (!app.init()) {
        LOG_ERROR("main: app.init failed");
        platform->shutdown();
        framebufferClose(&fb);
        logShutdown();
        return 1;
    }
    LOG_INFO("main: app initialized");

    Canvas canvas(kWidth, kHeight);
    canvas.clear(RGBA{8, 10, 22, 255});

    u64 tickFreq = armGetSystemTickFreq();
    if (tickFreq == 0) tickFreq = 19200000ull;
    u64 lastTick = armGetSystemTick();
    bool haveLast = false;

    // Paint the first frame immediately so the screen never shows stale memory.
    // In host mode the system shows our first real frame once we are foreground.
    const bool firstPresented = hostMode ? false : presentCanvas(fb, canvas);
    LOG_INFO("main: first frame presented=%d", firstPresented ? 1 : 0);

    LOG_INFO("main: entering loop");
    bool appletAlive = true;
    u64 perfWindowStart = armGetSystemTick();
    u64 perfSum = 0, perfMax = 0, renderSum = 0, presentSum = 0;
    u32 perfFrames = 0, perfRedraws = 0;
    u64 logMax = 0, pollMax = 0;
    const u64 ticksPerFrame = std::max<u64>(1ull, tickFreq / 60ull);
    u64 frameDeadline = armGetSystemTick() + ticksPerFrame;
    while (true) {
        const u64 beforeLog = armGetSystemTick();
        logTick();
        const u64 beforePoll = armGetSystemTick();
        logMax = std::max(logMax, beforePoll - beforeLog);
        if (hostMode) {
            platform->menuHostPoll();
            pollMax = std::max(pollMax, armGetSystemTick() - beforePoll);
            if (app.quitRequested()) break;
            if (!platform->menuHostShouldRender()) {
                platform->menuHostWaitBackground();
                haveLast = false;
                continue;
            }
            if (!haveLast) frameDeadline = armGetSystemTick() + ticksPerFrame;
        } else {
            appletAlive = appletMainLoop();
            if (!appletAlive || app.quitRequested()) break;
        }
        const u64 nowTick = armGetSystemTick();
        if (!hostMode) pollMax = std::max(pollMax, nowTick - beforePoll);
        float dt = 1.0f / 60.0f;
        if (haveLast && nowTick > lastTick) {
            const double seconds = static_cast<double>(nowTick - lastTick) / static_cast<double>(tickFreq);
            dt = static_cast<float>(std::min(seconds, 0.1));
        }
        haveLast = true;
        lastTick = nowTick;
        const u64 frameStart = nowTick;

        RawInput input = platform->pollInput();
        const bool redrawn = app.frame(canvas, input, dt);
        // A game/applet launch or HOME handoff can happen inside app.frame():
        // stop drawing immediately instead of presenting one more frame over the
        // newly foregrounded content.
        if (hostMode && !platform->menuHostShouldRender()) {
            static bool handoffSkipLogged = false;
            if (!handoffSkipLogged) {
                handoffSkipLogged = true;
                LOG_INFO("main: present stopped for foreground handoff");
            }
            haveLast = false;
            continue;
        }
        const u64 afterFrame = armGetSystemTick();
        u64 afterPresent = afterFrame;
        if (redrawn) {
            presentCanvas(fb, canvas);
            afterPresent = armGetSystemTick();
        }
        if (app.quitRequested()) break;

        // Fixed 60 Hz pacing: renders and composites stay smooth and the idle loop
        // no longer burns CPU at 500 wakeups per second.
        if (afterPresent < frameDeadline) {
            const u64 remainTicks = frameDeadline - afterPresent;
            const u64 remainNs = (remainTicks * 1000000000ull) / tickFreq;
            if (remainNs > 50000ull) svcSleepThread(static_cast<s64>(remainNs));
        }
        frameDeadline += ticksPerFrame;
        const u64 afterSleep = armGetSystemTick();
        if (frameDeadline < afterSleep) frameDeadline = afterSleep + ticksPerFrame;

        const u64 frameDur = afterPresent - frameStart;
        ++perfFrames;
        if (redrawn) ++perfRedraws;
        perfSum += frameDur;
        renderSum += afterFrame - frameStart;
        presentSum += afterPresent - afterFrame;
        if (frameDur > perfMax) perfMax = frameDur;
        if (nowTick - perfWindowStart >= tickFreq * 2ull && perfFrames > 0) {
            const double toMs = 1000.0 / static_cast<double>(tickFreq);
            LOG_INFO("main: perf frames=%u redraws=%u work_avg_ms=%.1f max_ms=%.1f render_avg_ms=%.1f present_avg_ms=%.1f log_max_ms=%.1f poll_max_ms=%.1f heap_kib=%llu",
                     static_cast<unsigned>(perfFrames), static_cast<unsigned>(perfRedraws),
                     static_cast<double>(perfSum) / static_cast<double>(perfFrames) * toMs,
                     static_cast<double>(perfMax) * toMs,
                     static_cast<double>(renderSum) / static_cast<double>(perfFrames) * toMs,
                     static_cast<double>(presentSum) / static_cast<double>(perfFrames) * toMs,
                     logMax * toMs, pollMax * toMs, static_cast<unsigned long long>(app.sampledHeapBytes() / 1024));
            logMax = pollMax = 0;
            perfWindowStart = nowTick;
            perfSum = 0;
            perfMax = 0;
            renderSum = 0;
            presentSum = 0;
            perfFrames = 0;
            perfRedraws = 0;
        }
    }

    LOG_INFO("main: loop exited (appletAlive=%d quitRequested=%d)", appletAlive ? 1 : 0,
             app.quitRequested() ? 1 : 0);
    app.shutdown();
    framebufferClose(&fb);
    LOG_INFO("main: shutdown complete");
    logShutdown();
    return 0;
}

#ifndef DESKNX_QLAUNCH
int main(int argc, char **argv) {
    (void)argc;
    (void)argv;

    logInit("DeskNX", DESKNX_VERSION);
    logInstallCrashHandlers();
    LOG_INFO("main: start version=%s build=%s", DESKNX_VERSION, DESKNX_BUILD_ID);

    // When DeskNX runs as the HOME menu, hbloader uses this NRO as hbmenu.nro
    // to chain-load the requested Homebrew NRO and returns here afterwards.
    if (desknxQlaunchLoaderHandoff()) {
        LOG_INFO("main: qlaunch loader handoff done");
        logShutdown();
        return 0;
    }

    return desknxRunUi();
}
#endif
