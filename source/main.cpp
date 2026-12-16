// DeskNX entry point (Nintendo Switch / libnx).
//
// The whole UI is rendered into a software Canvas by App::frame(); this file
// only owns the window framebuffer, the main loop, input sampling and timing.

#include "app.h"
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
    if (stride == 0) stride = static_cast<u32>(canvas.w);
    const size_t copyW = std::min<size_t>(static_cast<size_t>(canvas.w), static_cast<size_t>(stride));
    if (copyW > 0) {
        uint8_t *dst = static_cast<uint8_t *>(base);
        const uint8_t *src = reinterpret_cast<const uint8_t *>(canvas.px.data());
        const size_t canvasRowBytes = static_cast<size_t>(canvas.w) * sizeof(RGBA);
        const size_t fbRowBytes = static_cast<size_t>(stride) * 4u;
        for (int y = 0; y < canvas.h; ++y) {
            std::memcpy(dst + static_cast<size_t>(y) * fbRowBytes, src + static_cast<size_t>(y) * canvasRowBytes,
                        copyW * 4u);
        }
    }
    framebufferEnd(&fb);
    return true;
}

} // namespace

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;

    logInit("DeskNX", DESKNX_VERSION);
    logInstallCrashHandlers();
    LOG_INFO("main: start");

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
    const bool firstPresented = presentCanvas(fb, canvas);
    LOG_INFO("main: first frame presented=%d", firstPresented ? 1 : 0);

    LOG_INFO("main: entering loop");
    bool appletAlive = true;
    while ((appletAlive = appletMainLoop()) && !app.quitRequested()) {
        const u64 nowTick = armGetSystemTick();
        float dt = 1.0f / 60.0f;
        if (haveLast && nowTick > lastTick) {
            const double seconds = static_cast<double>(nowTick - lastTick) / static_cast<double>(tickFreq);
            dt = static_cast<float>(seconds);
        }
        haveLast = true;
        lastTick = nowTick;

        RawInput input = platform->pollInput();
        const bool redrawn = app.frame(canvas, input, dt);
        if (redrawn) presentCanvas(fb, canvas);
        if (app.quitRequested()) break;
        if (!redrawn) svcSleepThread(2000000ull);
    }

    LOG_INFO("main: loop exited (appletAlive=%d quitRequested=%d)", appletAlive ? 1 : 0,
             app.quitRequested() ? 1 : 0);
    app.shutdown();
    framebufferClose(&fb);
    LOG_INFO("main: shutdown complete");
    logShutdown();
    return 0;
}
