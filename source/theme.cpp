#include "theme.h"

#include <cmath>
#include <cstdint>
#include <map>

namespace {

inline float clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }
inline float smooth(float t) {
    t = clamp01(t);
    return t * t * (3.0f - 2.0f * t);
}
inline float hash2(int x, int y) {
    uint32_t h = static_cast<uint32_t>(x) * 374761393u + static_cast<uint32_t>(y) * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return static_cast<float>(h & 0xFFFF) / 65535.0f;
}

struct Glow {
    float x, y, r, a;
    RGBA col;
};

struct Ribbon {
    float y, amp, freq, phase, amp2, freq2, phase2, thick, a;
    RGBA col;
};

struct Scene {
    RGBA top, bottom;
    RGBA sweepCol;
    float sweepA, sweepPos, sweepWidth, sweepSlope;
    std::vector<Glow> glows;
    std::vector<Ribbon> ribbons;
    float vignette;
};

Image renderWallpaper(const std::string &id) {
    const int W = 640, H = 360;
    Scene s;
    s.vignette = 0.45f;
    s.sweepA = 0.10f;
    s.sweepPos = 0.5f;
    s.sweepWidth = 0.22f;
    s.sweepSlope = 0.55f;

    if (id == "dusk") {
        s.top = rgb(22, 9, 30);
        s.bottom = rgb(56, 20, 46);
        s.sweepCol = rgb(255, 150, 120);
        s.sweepA = 0.10f;
        s.sweepPos = 0.42f;
        s.glows = {
            {0.18f, 0.22f, 0.58f, 0.55f, rgb(255, 116, 92)},
            {0.82f, 0.28f, 0.52f, 0.42f, rgb(255, 178, 92)},
            {0.56f, 0.88f, 0.56f, 0.36f, rgb(198, 72, 184)},
            {0.04f, 0.86f, 0.36f, 0.34f, rgb(120, 62, 204)},
        };
        s.ribbons = {
            {0.55f, 0.065f, 2.7f, 0.3f, 0.03f, 5.2f, 1.1f, 0.038f, 0.20f, rgb(255, 168, 124)},
            {0.66f, -0.045f, 3.4f, 1.6f, 0.02f, 6.1f, 0.2f, 0.028f, 0.15f, rgb(255, 206, 150)},
        };
    } else if (id == "ocean") {
        s.top = rgb(2, 16, 34);
        s.bottom = rgb(7, 46, 72);
        s.sweepCol = rgb(120, 225, 255);
        s.sweepA = 0.10f;
        s.sweepPos = 0.48f;
        s.glows = {
            {0.24f, 0.20f, 0.52f, 0.50f, rgb(46, 196, 222)},
            {0.80f, 0.28f, 0.52f, 0.48f, rgb(54, 118, 236)},
            {0.60f, 0.92f, 0.48f, 0.36f, rgb(36, 224, 180)},
            {0.05f, 0.75f, 0.35f, 0.26f, rgb(30, 96, 190)},
        };
        s.ribbons = {
            {0.62f, 0.050f, 4.6f, 0.2f, 0.022f, 9.0f, 1.4f, 0.030f, 0.24f, rgb(120, 230, 255)},
            {0.73f, 0.040f, 5.2f, 2.1f, 0.018f, 10.0f, 0.4f, 0.024f, 0.18f, rgb(90, 200, 250)},
            {0.36f, 0.032f, 3.7f, 1.0f, 0.014f, 8.0f, 2.0f, 0.022f, 0.12f, rgb(150, 240, 255)},
        };
    } else if (id == "ember") {
        s.top = rgb(24, 11, 10);
        s.bottom = rgb(52, 22, 14);
        s.sweepCol = rgb(255, 170, 100);
        s.sweepA = 0.09f;
        s.sweepPos = 0.62f;
        s.glows = {
            {0.24f, 0.82f, 0.62f, 0.50f, rgb(255, 118, 46)},
            {0.76f, 0.24f, 0.50f, 0.44f, rgb(255, 84, 80)},
            {0.55f, 0.62f, 0.36f, 0.30f, rgb(255, 196, 96)},
            {0.02f, 0.20f, 0.32f, 0.24f, rgb(200, 60, 90)},
        };
        s.ribbons = {
            {0.74f, 0.075f, 2.9f, 0.6f, 0.03f, 5.8f, 1.2f, 0.038f, 0.18f, rgb(255, 176, 110)},
            {0.82f, 0.050f, 3.6f, 2.0f, 0.02f, 6.6f, 0.3f, 0.026f, 0.14f, rgb(255, 130, 80)},
        };
        s.vignette = 0.50f;
    } else if (id == "forest") {
        s.top = rgb(4, 20, 16);
        s.bottom = rgb(12, 44, 30);
        s.sweepCol = rgb(160, 255, 190);
        s.sweepA = 0.08f;
        s.sweepPos = 0.38f;
        s.glows = {
            {0.20f, 0.30f, 0.55f, 0.44f, rgb(64, 220, 150)},
            {0.80f, 0.28f, 0.50f, 0.36f, rgb(122, 212, 92)},
            {0.56f, 0.88f, 0.52f, 0.40f, rgb(32, 142, 132)},
            {0.06f, 0.86f, 0.34f, 0.22f, rgb(30, 110, 96)},
        };
        s.ribbons = {
            {0.38f, 0.085f, 3.4f, 0.8f, 0.03f, 6.2f, 1.9f, 0.036f, 0.18f, rgb(150, 255, 180)},
            {0.48f, -0.060f, 2.7f, 2.2f, 0.025f, 5.4f, 0.5f, 0.026f, 0.13f, rgb(90, 230, 170)},
        };
        s.vignette = 0.48f;
    } else if (id == "mono") {
        s.top = rgb(9, 10, 14);
        s.bottom = rgb(25, 27, 35);
        s.sweepCol = rgb(210, 218, 235);
        s.sweepA = 0.07f;
        s.sweepPos = 0.52f;
        s.glows = {
            {0.30f, 0.24f, 0.60f, 0.28f, rgb(150, 166, 200)},
            {0.80f, 0.70f, 0.55f, 0.18f, rgb(210, 216, 230)},
            {0.50f, 0.50f, 0.40f, 0.14f, rgb(120, 130, 150)},
        };
        s.vignette = 0.52f;
    } else if (id == "socoma") {
        s.top = rgb(2, 8, 16);
        s.bottom = rgb(5, 20, 34);
        s.sweepCol = rgb(70, 210, 255);
        s.sweepA = 0.12f;
        s.sweepPos = 0.46f;
        s.sweepWidth = 0.20f;
        s.glows = {
            {0.82f, 0.18f, 0.50f, 0.42f, rgb(36, 190, 230)},
            {0.16f, 0.24f, 0.54f, 0.34f, rgb(44, 92, 200)},
            {0.55f, 0.92f, 0.46f, 0.26f, rgb(24, 140, 180)},
        };
        s.ribbons = {
            {0.62f, 0.030f, 5.0f, 0.3f, 0.012f, 9.0f, 1.1f, 0.020f, 0.20f, rgb(72, 210, 255)},
            {0.74f, 0.024f, 6.2f, 1.8f, 0.010f, 11.0f, 0.4f, 0.016f, 0.12f, rgb(80, 140, 255)},
        };
        s.vignette = 0.42f;
    } else if (id == "win98") {
        s.top = rgb(0, 128, 128);
        s.bottom = rgb(0, 112, 122);
        s.sweepCol = rgb(160, 230, 230);
        s.sweepA = 0.05f;
        s.sweepPos = 0.40f;
        s.sweepWidth = 0.30f;
        s.glows = {
            {0.50f, 0.50f, 0.95f, 0.10f, rgb(80, 190, 190)},
        };
        s.ribbons = {};
        s.vignette = 0.12f;
    } else if (id == "macos") {
        s.top = rgb(72, 112, 232);
        s.bottom = rgb(240, 158, 196);
        s.sweepCol = rgb(255, 235, 210);
        s.sweepA = 0.10f;
        s.sweepPos = 0.55f;
        s.sweepWidth = 0.34f;
        s.sweepSlope = 0.72f;
        s.glows = {
            {0.18f, 0.26f, 0.55f, 0.55f, rgb(96, 196, 255)},
            {0.82f, 0.20f, 0.50f, 0.44f, rgb(190, 126, 255)},
            {0.74f, 0.80f, 0.60f, 0.46f, rgb(255, 152, 178)},
            {0.20f, 0.84f, 0.50f, 0.38f, rgb(255, 190, 120)},
        };
        s.ribbons = {
            {0.62f, 0.060f, 2.5f, 0.6f, 0.03f, 4.6f, 1.4f, 0.055f, 0.24f, rgb(255, 238, 245)},
            {0.74f, -0.050f, 3.3f, 2.0f, 0.025f, 5.8f, 0.3f, 0.042f, 0.20f, rgb(190, 214, 255)},
        };
        s.vignette = 0.24f;
    } else if (id == "psp") {
        s.top = rgb(3, 6, 16);
        s.bottom = rgb(7, 20, 48);
        s.sweepCol = rgb(90, 190, 255);
        s.sweepA = 0.14f;
        s.sweepPos = 0.52f;
        s.sweepWidth = 0.22f;
        s.sweepSlope = 0.42f;
        s.glows = {
            {0.28f, 0.54f, 0.52f, 0.46f, rgb(38, 126, 255)},
            {0.74f, 0.34f, 0.48f, 0.40f, rgb(94, 196, 255)},
            {0.56f, 0.90f, 0.44f, 0.30f, rgb(110, 90, 255)},
        };
        s.ribbons = {
            {0.48f, 0.075f, 3.6f, 0.2f, 0.030f, 6.0f, 1.7f, 0.042f, 0.26f, rgb(80, 190, 255)},
            {0.58f, -0.060f, 4.4f, 1.4f, 0.022f, 7.3f, 0.6f, 0.030f, 0.20f, rgb(140, 120, 255)},
            {0.38f, 0.045f, 2.8f, 2.6f, 0.016f, 8.2f, 1.0f, 0.018f, 0.12f, rgb(130, 225, 255)},
        };
        s.vignette = 0.50f;
    } else { // aurora
        s.top = rgb(5, 8, 24);
        s.bottom = rgb(10, 22, 48);
        s.sweepCol = rgb(140, 235, 255);
        s.sweepA = 0.09f;
        s.sweepPos = 0.50f;
        s.glows = {
            {0.78f, 0.16f, 0.56f, 0.60f, rgb(52, 227, 190)},
            {0.18f, 0.28f, 0.62f, 0.48f, rgb(96, 92, 224)},
            {0.58f, 0.88f, 0.58f, 0.38f, rgb(38, 125, 220)},
            {0.95f, 0.76f, 0.34f, 0.18f, rgb(255, 126, 182)},
            {0.04f, 0.92f, 0.30f, 0.22f, rgb(120, 70, 200)},
        };
        s.ribbons = {
            {0.30f, 0.10f, 3.3f, 0.4f, 0.035f, 6.4f, 1.5f, 0.042f, 0.27f, rgb(90, 255, 214)},
            {0.43f, -0.08f, 2.6f, 1.7f, 0.03f, 5.1f, 0.2f, 0.032f, 0.23f, rgb(160, 130, 255)},
            {0.18f, 0.05f, 4.2f, 2.4f, 0.02f, 7.5f, 0.9f, 0.020f, 0.12f, rgb(140, 220, 255)},
        };
        s.vignette = 0.46f;
    }

    Image img;
    img.reset(W, H);
    const float aspect = 16.0f / 9.0f;
    const float phase = hash2(static_cast<int>(id.size()), static_cast<int>(id[0])) * 6.28f;

    for (int y = 0; y < H; ++y) {
        float v = (static_cast<float>(y) + 0.5f) / H;
        for (int x = 0; x < W; ++x) {
            float u = (static_cast<float>(x) + 0.5f) / W;
            float bt = v + 0.035f * std::sin(u * 3.1f + phase * 0.2f);
            RGBA col = mixc(s.top, s.bottom, smooth(bt));

            // Diagonal light sweep.
            float sd = (u * 0.55f + v * s.sweepSlope - s.sweepPos) / s.sweepWidth;
            float sw = std::exp(-sd * sd);
            col = mixc(col, s.sweepCol, clamp01(sw * s.sweepA));

            if (gWallpaperEffects) {
                for (const Glow &g : s.glows) {
                    float dx = (u - g.x) * aspect;
                    float dy = (v - g.y);
                    float d = std::sqrt(dx * dx + dy * dy) / g.r;
                    if (d < 1.0f) {
                        float f = 1.0f - d;
                        f = f * f * (3.0f - 2.0f * f);
                        col = mixc(col, g.col, f * f * g.a);
                    }
                }
                for (const Ribbon &r : s.ribbons) {
                    float curve = r.y + r.amp * std::sin(u * r.freq + r.phase) +
                                  r.amp2 * std::sin(u * r.freq2 + r.phase2);
                    float d = v - curve;
                    float band = std::exp(-(d * d) / (2.0f * r.thick * r.thick));
                    col = mixc(col, r.col, clamp01(band * r.a));
                }
            }
            // Soft vignette for center focus.
            float vx = (u - 0.5f) * 1.12f;
            float vy = (v - 0.5f);
            float vd = std::sqrt(vx * vx + vy * vy);
            float vig = 1.0f - s.vignette * smooth((vd - 0.34f) / 0.56f);
            if (id == "socoma") {
                if ((x % 40) == 0 || (y % 40) == 0) {
                    col.r = static_cast<uint8_t>(std::min(255, col.r + 8));
                    col.g = static_cast<uint8_t>(std::min(255, col.g + 20));
                    col.b = static_cast<uint8_t>(std::min(255, col.b + 26));
                }
            } else if (id == "win98") {
                if (x % 4 == 0 && y % 4 == 0) {
                    col.r = static_cast<uint8_t>(std::min(255, col.r + 6));
                    col.g = static_cast<uint8_t>(std::min(255, col.g + 6));
                    col.b = static_cast<uint8_t>(std::min(255, col.b + 6));
                }
            } else if (id == "psp") {
                if ((y % 6) == 0 && u > 0.10f && u < 0.90f) {
                    col.r = static_cast<uint8_t>(std::min(255, col.r + 3));
                    col.g = static_cast<uint8_t>(std::min(255, col.g + 7));
                    col.b = static_cast<uint8_t>(std::min(255, col.b + 12));
                }
            }
            // Subtle deterministic grain hides banding on 8-bit gradients.
            float grain = (hash2(x, y) - 0.5f) * 3.2f;
            col.r = static_cast<uint8_t>(std::clamp(col.r * vig + grain, 0.0f, 255.0f));
            col.g = static_cast<uint8_t>(std::clamp(col.g * vig + grain, 0.0f, 255.0f));
            col.b = static_cast<uint8_t>(std::clamp(col.b * vig + grain, 0.0f, 255.0f));
            col.a = 255;
            img.px[static_cast<size_t>(y) * W + x] = col;
        }
    }
    return img;
}

} // namespace

const std::vector<ThemeDef> &themeDefs() {
    static const std::vector<ThemeDef> defs = {
        {"aurora", "Aurora"},
        {"sunset", "Sunset"},
        {"mint", "Mint"},
        {"mono", "Mono"},
        {"socoma", "SOCOMA"},
        {"win98", "Windows 98"},
        {"macos", "macOS"},
        {"psp", "PSP XMB"},
    };
    return defs;
}

const std::vector<WallpaperDef> &wallpaperDefs() {
    static const std::vector<WallpaperDef> defs = {
        {"aurora", "Аврора", "Aurora", rgb(42, 190, 180), rgb(88, 84, 210)},
        {"dusk", "Сумерки", "Dusk", rgb(235, 110, 96), rgb(160, 72, 170)},
        {"ocean", "Океан", "Ocean", rgb(40, 160, 208), rgb(40, 84, 200)},
        {"ember", "Угли", "Ember", rgb(240, 120, 60), rgb(200, 70, 80)},
        {"forest", "Лес", "Forest", rgb(70, 190, 130), rgb(60, 120, 90)},
        {"mono", "Моно", "Mono", rgb(170, 178, 196), rgb(100, 106, 124)},
        {"socoma", "SOCOMA", "SOCOMA", rgb(56, 190, 230), rgb(24, 70, 140)},
        {"win98", "Windows 98", "Windows 98", rgb(0, 128, 128), rgb(0, 96, 108)},
        {"macos", "macOS", "macOS", rgb(96, 150, 255), rgb(244, 170, 200)},
        {"psp", "PSP XMB", "PSP XMB", rgb(56, 156, 255), rgb(70, 60, 190)},
    };
    return defs;
}

const std::vector<AccentDef> &accentDefs() {
    static const std::vector<AccentDef> defs = {
        {"auto", "Авто", "Auto", rgb(0, 0, 0), rgb(0, 0, 0)},
        {"mint", "Мята", "Mint", rgb(79, 227, 193), rgb(53, 184, 232)},
        {"sky", "Небо", "Sky", rgb(98, 184, 255), rgb(124, 140, 255)},
        {"lavender", "Лаванда", "Lavender", rgb(181, 156, 255), rgb(126, 140, 255)},
        {"coral", "Коралл", "Coral", rgb(255, 138, 107), rgb(255, 179, 92)},
        {"amber", "Янтарь", "Amber", rgb(255, 200, 87), rgb(255, 158, 94)},
        {"rose", "Роза", "Rose", rgb(255, 126, 182), rgb(199, 140, 255)},
    };
    return defs;
}

int indexOfTheme(const std::string &id) {
    const auto &d = themeDefs();
    for (int i = 0; i < static_cast<int>(d.size()); ++i)
        if (id == d[static_cast<size_t>(i)].id) return i;
    return 0;
}
int indexOfWallpaper(const std::string &id) {
    const auto &d = wallpaperDefs();
    for (int i = 0; i < static_cast<int>(d.size()); ++i)
        if (id == d[static_cast<size_t>(i)].id) return i;
    return 0;
}
int indexOfAccent(const std::string &id) {
    const auto &d = accentDefs();
    for (int i = 0; i < static_cast<int>(d.size()); ++i)
        if (id == d[static_cast<size_t>(i)].id) return i;
    return 0;
}

Palette makePalette(const std::string &themeId, const std::string &accentId) {
    Palette p;
    p.text = rgba255(248, 250, 255);
    p.textDim = rgba255(226, 232, 250, 178);
    p.textFaint = rgba255(220, 228, 250, 118);
    p.stroke = rgba255(255, 255, 255, 28);
    p.strokeStrong = rgba255(255, 255, 255, 78);
    p.chip = rgba255(255, 255, 255, 24);
    p.glassHi = rgba255(255, 255, 255, 20);
    p.shadow = rgba255(0, 0, 0, 150);
    p.danger = rgba255(255, 107, 107);
    p.warning = rgba255(255, 200, 87);
    p.success = rgba255(95, 227, 161);
    p.scrim = rgba255(4, 7, 16, 220);
    p.onAccent = rgba255(7, 16, 24);
    p.cornerScale = 1.0f;
    p.dark = true;
    bool customWidget = false;

    if (themeId == "sunset") {
        p.accent = rgb(255, 138, 107);
        p.accent2 = rgb(255, 196, 107);
        p.glass = rgba255(30, 14, 30, 196);
        p.glassStrong = rgba255(34, 16, 34, 240);
    } else if (themeId == "mint") {
        p.accent = rgb(95, 227, 161);
        p.accent2 = rgb(90, 184, 255);
        p.glass = rgba255(8, 26, 26, 196);
        p.glassStrong = rgba255(9, 28, 28, 240);
    } else if (themeId == "mono") {
        p.accent = rgb(238, 242, 250);
        p.accent2 = rgb(168, 178, 198);
        p.glass = rgba255(18, 19, 24, 214);
        p.glassStrong = rgba255(20, 21, 27, 244);
    } else if (themeId == "socoma") {
        p.accent = rgb(54, 200, 255);
        p.accent2 = rgb(80, 130, 255);
        p.glass = rgba255(6, 14, 22, 238);
        p.glassStrong = rgba255(8, 18, 28, 250);
        p.text = rgb(230, 244, 255);
        p.textDim = rgba255(190, 218, 238, 190);
        p.textFaint = rgba255(160, 190, 215, 120);
        p.stroke = rgba255(70, 140, 170, 80);
        p.strokeStrong = rgba255(90, 190, 230, 160);
        p.chip = rgba255(70, 180, 220, 34);
        p.shadow = rgba255(0, 0, 0, 160);
        p.onAccent = rgb(3, 10, 16);
        p.widgetTop = rgb(8, 20, 30);
        p.widgetBot = rgb(4, 11, 18);
        p.cornerScale = 0.22f;
        customWidget = true;
    } else if (themeId == "win98") {
        p.accent = rgb(0, 0, 128);
        p.accent2 = rgb(16, 132, 208);
        p.glass = rgba255(192, 192, 192, 248);
        p.glassStrong = rgba255(212, 208, 200, 250);
        p.text = rgb(16, 16, 16);
        p.textDim = rgb(64, 64, 64);
        p.textFaint = rgb(110, 110, 110);
        p.stroke = rgba255(128, 128, 128, 200);
        p.strokeStrong = rgba255(64, 64, 64, 230);
        p.chip = rgba255(255, 255, 255, 100);
        p.shadow = rgba255(0, 0, 0, 90);
        p.onAccent = rgb(255, 255, 255);
        p.scrim = rgba255(0, 128, 128, 220);
        p.widgetTop = rgb(212, 208, 200);
        p.widgetBot = rgb(192, 192, 192);
        p.cornerScale = 0.0f;
        p.dark = false;
        p.retroBevel = true;
        customWidget = true;
    } else if (themeId == "macos") {
        p.accent = rgb(10, 132, 255);
        p.accent2 = rgb(100, 210, 255);
        p.glass = rgba255(244, 246, 251, 205);
        p.glassStrong = rgba255(250, 251, 255, 236);
        p.text = rgb(22, 24, 29);
        p.textDim = rgba255(22, 24, 29, 170);
        p.textFaint = rgba255(22, 24, 29, 100);
        p.stroke = rgba255(0, 0, 0, 30);
        p.strokeStrong = rgba255(0, 0, 0, 72);
        p.chip = rgba255(255, 255, 255, 170);
        p.shadow = rgba255(0, 0, 0, 70);
        p.onAccent = rgb(255, 255, 255);
        p.scrim = rgba255(255, 255, 255, 190);
        p.widgetTop = rgb(247, 249, 253);
        p.widgetBot = rgb(219, 228, 242);
        p.cornerScale = 1.35f;
        p.dark = false;
        customWidget = true;
    } else if (themeId == "psp") {
        p.accent = rgb(56, 160, 255);
        p.accent2 = rgb(100, 215, 255);
        p.glass = rgba255(5, 9, 20, 220);
        p.glassStrong = rgba255(8, 14, 28, 246);
        p.text = rgb(242, 247, 255);
        p.textDim = rgba255(206, 226, 255, 180);
        p.textFaint = rgba255(170, 195, 230, 115);
        p.stroke = rgba255(110, 190, 255, 80);
        p.strokeStrong = rgba255(130, 215, 255, 155);
        p.chip = rgba255(90, 170, 255, 40);
        p.shadow = rgba255(0, 0, 0, 160);
        p.onAccent = rgb(4, 10, 22);
        p.widgetTop = rgb(10, 20, 40);
        p.widgetBot = rgb(4, 8, 16);
        p.cornerScale = 0.55f;
        customWidget = true;
    } else {
        p.accent = rgb(79, 227, 193);
        p.accent2 = rgb(139, 124, 255);
        p.glass = rgba255(12, 16, 34, 196);
        p.glassStrong = rgba255(13, 18, 38, 240);
    }

    if (accentId != "auto" && !accentId.empty()) {
        for (const AccentDef &a : accentDefs()) {
            if (accentId == a.id) {
                p.accent = a.color;
                p.accent2 = a.color2;
                break;
            }
        }
    }
    if (!customWidget) {
        p.widgetTop = mixc(rgb(20, 27, 56), p.accent, 0.16f);
        p.widgetBot = mixc(rgb(8, 11, 24), p.accent2, 0.13f);
    }
    p.onAccent = themeId == "win98" || themeId == "macos" ? rgb(255, 255, 255)
                 : (p.dark && themeId != "psp" ? rgba255(7, 16, 24) : rgb(4, 10, 22));
    if (themeId == "psp") p.onAccent = rgb(4, 10, 22);
    p.accentSoft = alphaOf(p.accent, 46);
    return p;
}

bool gWallpaperEffects = true;

const Image &wallpaperImage(const std::string &id) {
    static std::map<std::string, Image> cache;
    const std::string key = id + (gWallpaperEffects ? "|fx" : "|plain");
    auto it = cache.find(key);
    if (it != cache.end()) return it->second;
    auto res = cache.emplace(key, renderWallpaper(id));
    return res.first->second;
}

void drawWallpaper(Canvas &c, const std::string &id, float x, float y, float w, float h, float alpha) {
    const Image &img = wallpaperImage(id);
    c.drawImageScaled(img, x, y, w, h, alpha);
}

void drawWallpaperPreview(Canvas &c, const std::string &id, float x, float y, float w, float h, float radius,
                          float alpha) {
    const Image &img = wallpaperImage(id);
    c.drawImageCover(img, x, y, w, h, radius, alpha);
}
