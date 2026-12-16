// DeskNX entry point (Nintendo Switch / libnx).
//
// The whole UI is rendered into a software Canvas by App::frame(); this file
// only owns the window framebuffer, the main loop, input sampling and timing.

#include "app.h"
#include "gfx.h"
#include "platform.h"

#include <switch.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <memory>

std::unique_ptr<Platform> createPlatform();

namespace {

constexpr int kWidth = 1280;
constexpr int kHeight = 720;

void presentCanvas(Framebuffer &fb, const Canvas &canvas) {
    u32 stride = 0;
    void *base = framebufferBegin(&fb, &stride);
    if (!base) return;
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
}

} // namespace

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;

    Framebuffer fb {};
    NWindow *win = nwindowGetDefault();
    if (!win) return 1;
    if (R_FAILED(framebufferCreate(&fb, win, kWidth, kHeight, PIXEL_FORMAT_RGBA_8888, 2))) return 1;
    if (R_FAILED(framebufferMakeLinear(&fb))) {
        framebufferClose(&fb);
        return 1;
    }

    std::unique_ptr<Platform> platform = createPlatform();
    App app(*platform);
    if (!app.init()) {
        framebufferClose(&fb);
        return 1;
    }

    Canvas canvas(kWidth, kHeight);
    canvas.clear(RGBA{8, 10, 22, 255});

    u64 tickFreq = armGetSystemTickFreq();
    if (tickFreq == 0) tickFreq = 19200000ull;
    u64 lastTick = armGetSystemTick();
    bool haveLast = false;

    // Paint the first frame immediately so the screen never shows stale memory.
    presentCanvas(fb, canvas);

    while (appletMainLoop() && !app.quitRequested()) {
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

    app.shutdown();
    framebufferClose(&fb);
    return 0;
}
