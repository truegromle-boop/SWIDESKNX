// Dev tool: renders a contact sheet of wallpapers to verify the procedural backgrounds.
#include "../source/gfx.h"
#include "../source/theme.h"

#include <cstdio>
#include <string>

int main(int argc, char **argv) {
    const char *out = argc > 1 ? argv[1] : "wallpapers.bmp";
    Canvas c(1280, 720);
    c.clear(rgb(0, 0, 0));
    const auto &ws = wallpaperDefs();
    for (int i = 0; i < 6; ++i) {
        int x = (i % 2) * 640;
        int y = (i / 2) * 240;
        drawWallpaper(c, ws[i].id, static_cast<float>(x), static_cast<float>(y), 640.0f, 240.0f, 1.0f);
    }
    // Bottom strip: full-resolution wallpaper crop + swatches.
    Canvas full(1280, 720);
    drawWallpaper(full, "aurora", 0, 0, 1280, 720, 1.0f);
    writeBMP(full, std::string(out) + ".aurora.bmp");
    bool ok = writeBMP(c, out);
    std::printf("wrote %s (%s)\n", out, ok ? "ok" : "failed");
    return ok ? 0 : 1;
}
