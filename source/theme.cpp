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
inline float srgbToLinear(uint8_t c) {
    const float v = static_cast<float>(c) / 255.0f;
    return v <= 0.03928f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f);
}
inline float relativeLuminance(RGBA c) {
    return 0.2126f * srgbToLinear(c.r) + 0.7152f * srgbToLinear(c.g) + 0.0722f * srgbToLinear(c.b);
}
inline float contrastRatio(RGBA a, RGBA b) {
    const float la = relativeLuminance(a), lb = relativeLuminance(b);
    const float hi = std::max(la, lb), lo = std::min(la, lb);
    return (hi + 0.05f) / (lo + 0.05f);
}
inline uint8_t chooseOnAccent(RGBA accent) {
    return contrastRatio(rgb(255, 255, 255), accent) >= contrastRatio(rgb(4, 10, 18), accent) ? 255 : 18;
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

struct CloudPuff {
    float x, y, rx, ry, a;
};

void addCloudCluster(std::vector<CloudPuff> &puffs, float cx, float cy, float sx, float sy, float seed) {
    const float wob = std::sin(seed * 1.7f) * 0.35f;
    puffs.push_back({cx + wob * sx * 0.25f, cy, sx * 0.62f, sy * 0.55f, 0.95f});
    puffs.push_back({cx - sx * 0.48f, cy + sy * 0.10f, sx * 0.44f, sy * 0.42f, 0.88f});
    puffs.push_back({cx + sx * 0.46f, cy + sy * 0.08f, sx * 0.48f, sy * 0.44f, 0.90f});
    puffs.push_back({cx - sx * 0.22f + wob * sx * 0.2f, cy - sy * 0.32f, sx * 0.42f, sy * 0.46f, 0.92f});
    puffs.push_back({cx + sx * 0.20f, cy - sy * 0.28f, sx * 0.44f, sy * 0.42f, 0.90f});
    puffs.push_back({cx + sx * 0.04f, cy + sy * 0.22f, sx * 0.74f, sy * 0.34f, 0.86f});
}

// Authentic-style Windows scenery wallpapers: rolling green fields (Bliss-like),
// classic cloudy sky and the solid teal desktop.
Image renderWindowsScenery(const std::string &id) {
    const int W = 640, H = 360;
    Image img;
    img.reset(W, H);
    if (id == "winteal") {
        for (int y = 0; y < H; ++y) {
            const float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(H);
            for (int x = 0; x < W; ++x) {
                const float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(W);
                RGBA col = rgb(0, 128, 128);
                if (gWallpaperEffects) {
                    col = mixc(rgb(0, 146, 146), rgb(0, 108, 122), smooth(v));
                    const float d = (u - 0.24f) * 0.8f + (v - 0.18f);
                    col = mixc(col, rgb(180, 240, 238), std::exp(-(d * d) / 0.045f) * 0.16f);
                }
                img.px[static_cast<size_t>(y) * W + static_cast<size_t>(x)] = col;
            }
        }
        return img;
    }
    const bool skyOnly = (id == "winclouds");
    std::vector<CloudPuff> puffs;
    if (skyOnly) {
        static const float seeds[][5] = {
            {0.16f, 0.30f, 0.28f, 0.15f, 0.2f}, {0.50f, 0.22f, 0.34f, 0.16f, 1.1f},
            {0.82f, 0.33f, 0.28f, 0.15f, 2.0f}, {0.25f, 0.60f, 0.34f, 0.17f, 2.7f},
            {0.62f, 0.57f, 0.36f, 0.18f, 3.3f}, {0.92f, 0.66f, 0.24f, 0.13f, 4.1f},
            {0.05f, 0.72f, 0.22f, 0.12f, 4.8f}, {0.42f, 0.88f, 0.42f, 0.18f, 5.5f},
            {0.80f, 0.94f, 0.34f, 0.15f, 6.2f}, {0.30f, 0.08f, 0.20f, 0.07f, 6.9f},
            {0.68f, 0.10f, 0.22f, 0.07f, 7.4f},
        };
        for (const auto &s : seeds) addCloudCluster(puffs, s[0], s[1], s[2], s[3], s[4]);
    } else {
        addCloudCluster(puffs, 0.15f, 0.35f, 0.30f, 0.15f, 0.4f);
        addCloudCluster(puffs, 0.66f, 0.27f, 0.34f, 0.16f, 1.9f);
        addCloudCluster(puffs, 0.90f, 0.44f, 0.20f, 0.10f, 2.8f);
        addCloudCluster(puffs, 0.40f, 0.15f, 0.18f, 0.07f, 3.6f);
        addCloudCluster(puffs, 0.38f, 0.50f, 0.30f, 0.07f, 4.4f);
    }
    for (int y = 0; y < H; ++y) {
        const float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(H);
        for (int x = 0; x < W; ++x) {
            const float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(W);
            RGBA col;
            if (skyOnly) {
                col = mixc(rgb(20, 88, 190), rgb(118, 178, 240), smooth(v * 0.85f));
                col = mixc(col, rgb(196, 226, 250), smooth((v - 0.55f) / 0.45f) * 0.75f);
            } else {
                const float t = clamp01(v / 0.60f);
                col = mixc(rgb(30, 104, 212), rgb(104, 170, 238), smooth(t));
                col = mixc(col, rgb(198, 226, 248), smooth((t - 0.55f) / 0.45f) * 0.80f);
            }
            if (gWallpaperEffects) {
                const float sdx = (u - 0.22f) * 1.7778f, sdy = v - 0.14f;
                const float sd = std::sqrt(sdx * sdx + sdy * sdy) / 0.34f;
                if (sd < 1.0f)
                    col = mixc(col, rgb(255, 247, 224), (1.0f - sd) * (1.0f - sd) * (skyOnly ? 0.42f : 0.32f));
                const float ray = (u * 0.36f + v * 0.93f - 0.30f) / 0.20f;
                col = mixc(col, rgb(255, 250, 235), std::exp(-(ray * ray)) * 0.12f);
            }
            // Soft layered cumulus clouds.
            float cloudA = 0.0f, cloudShade = 0.0f;
            const float skyLimit = skyOnly ? 1.10f : 0.62f;
            if (v < skyLimit) {
                for (const CloudPuff &p : puffs) {
                    const float dx = (u - p.x) * 1.7778f / p.rx;
                    const float dy = (v - p.y) / p.ry;
                    const float d = std::sqrt(dx * dx + dy * dy);
                    if (d >= 1.0f) continue;
                    float f = 1.0f - d;
                    f = f * f * (3.0f - 2.0f * f);
                    const float term = f * p.a;
                    const float light = clamp01(0.60f + (p.y - v) / (p.ry * 1.55f));
                    cloudA += term;
                    cloudShade += light * term;
                }
            }
            if (cloudA > 0.001f) {
                const float cov = clamp01(1.0f - 1.0f / (1.0f + cloudA * 1.25f));
                const float shade = cloudShade / cloudA;
                const RGBA cloudCol = mixc(rgb(188, 204, 228), rgb(255, 255, 255), shade);
                col = mixc(col, cloudCol, cov * (skyOnly ? 0.97f : 0.94f));
            }
            if (!skyOnly && v >= 0.50f) {
                // Distant hazy ridge.
                const float far = 0.560f + 0.018f * std::sin(u * 5.2f + 0.7f) + 0.010f * std::sin(u * 10.7f + 1.9f);
                if (v >= far) {
                    const float ft = clamp01((v - far) / 0.10f);
                    col = mixc(rgb(122, 168, 168), rgb(78, 134, 114), smooth(ft));
                }
                // Mid ridge.
                const float mid = 0.592f + 0.015f * std::sin(u * 4.3f + 2.4f) + 0.007f * std::sin(u * 8.9f + 0.4f);
                if (v >= mid) {
                    const float mt = clamp01((v - mid) / 0.09f);
                    col = mixc(rgb(58, 126, 76), rgb(40, 104, 58), smooth(mt));
                }
                // Main sweeping green hill (Bliss-like composition).
                const float rise = smooth((u - 0.04f) / 0.66f);
                const float mainRidge =
                    0.648f - 0.178f * rise + 0.016f * std::sin(u * 4.6f + 0.3f) * (0.35f + 0.65f * (1.0f - rise));
                if (v >= mainRidge) {
                    const float depth = clamp01((v - mainRidge) / std::max(0.05f, 1.0f - mainRidge));
                    RGBA grass = mixc(rgb(158, 212, 66), rgb(92, 170, 44), smooth(clamp01(depth * 1.6f)));
                    grass = mixc(grass, rgb(38, 112, 32), smooth(clamp01((depth - 0.42f) / 0.58f)));
                    const float cband = (depth - 0.085f) / 0.085f;
                    grass = mixc(grass, rgb(206, 232, 92), std::exp(-cband * cband) * 0.34f);
                    const float foldLine = 0.24f + 0.08f * std::sin(u * 3.4f + 1.2f) + 0.05f * (1.0f - u);
                    const float fold = smooth((depth - foldLine) / 0.16f);
                    grass = mixc(grass, rgb(26, 94, 34), fold * 0.30f);
                    const float leftShade = smooth((0.36f - u) / 0.36f) * 0.22f;
                    grass = mixc(grass, rgb(28, 92, 48), leftShade);
                    const float wave = std::sin(u * 44.0f + v * 26.0f + 2.4f * std::sin(u * 7.5f + 1.0f));
                    const float k = 1.0f + wave * 0.030f;
                    grass.r = static_cast<uint8_t>(std::clamp(grass.r * k, 0.0f, 255.0f));
                    grass.g = static_cast<uint8_t>(std::clamp(grass.g * k, 0.0f, 255.0f));
                    grass.b = static_cast<uint8_t>(std::clamp(grass.b * k, 0.0f, 255.0f));
                    col = grass;
                }
            }
            const float grain = (hash2(x, y) - 0.5f) * 3.0f;
            col.r = static_cast<uint8_t>(std::clamp(col.r + grain, 0.0f, 255.0f));
            col.g = static_cast<uint8_t>(std::clamp(col.g + grain, 0.0f, 255.0f));
            col.b = static_cast<uint8_t>(std::clamp(col.b + grain, 0.0f, 255.0f));
            col.a = 255;
            img.px[static_cast<size_t>(y) * W + x] = col;
        }
    }
    return img;
}

// PS Vita LiveArea-inspired wallpaper: bright blue sky with soft white clouds
// and a luminous curved cloud bank sweeping across the lower half (like the
// blue LiveArea background). The round pebble bubbles live on the UI layer.
Image renderVitaWallpaper() {
    const int W = 640, H = 360;
    Image img;
    img.reset(W, H);
    std::vector<CloudPuff> puffs;
    addCloudCluster(puffs, 0.14f, 0.48f, 0.30f, 0.13f, 0.3f);
    addCloudCluster(puffs, 0.44f, 0.41f, 0.34f, 0.14f, 1.2f);
    addCloudCluster(puffs, 0.72f, 0.48f, 0.36f, 0.15f, 2.3f);
    addCloudCluster(puffs, 0.94f, 0.57f, 0.28f, 0.14f, 3.1f);
    addCloudCluster(puffs, 0.27f, 0.68f, 0.46f, 0.17f, 4.0f);
    addCloudCluster(puffs, 0.62f, 0.74f, 0.50f, 0.18f, 5.1f);
    addCloudCluster(puffs, 0.87f, 0.86f, 0.44f, 0.18f, 6.2f);
    addCloudCluster(puffs, 0.30f, 0.93f, 0.58f, 0.20f, 7.0f);
    addCloudCluster(puffs, 0.02f, 0.85f, 0.30f, 0.16f, 7.8f);
    for (int y = 0; y < H; ++y) {
        const float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(H);
        for (int x = 0; x < W; ++x) {
            const float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(W);
            RGBA col = mixc(rgb(10, 62, 186), rgb(44, 134, 236), smooth(clamp01(v / 0.62f)));
            col = mixc(col, rgb(132, 206, 252), smooth((v - 0.44f) / 0.36f) * 0.55f);
            if (gWallpaperEffects) {
                // Prominent sun bloom + broad diagonal sky ribbons so toggling
                // "Wallpaper effects" is clearly visible on the Vita wallpaper.
                const float dx = (u - 0.74f) * 1.7778f, dy = v - 0.24f;
                const float d = std::sqrt(dx * dx + dy * dy) / 0.52f;
                if (d < 1.0f) {
                    float f = 1.0f - d;
                    f = f * f * (3.0f - 2.0f * f);
                    col = mixc(col, rgb(214, 242, 255), f * 0.58f);
                }
                const float r1 = (u * 0.55f + v * 0.84f - 0.58f) / 0.11f;
                col = mixc(col, rgb(255, 255, 255), std::exp(-(r1 * r1)) * 0.16f);
                const float r2 = (u * 0.42f + v * 0.91f - 0.82f) / 0.075f;
                col = mixc(col, rgb(214, 242, 255), std::exp(-(r2 * r2)) * 0.13f);
                const float r3 = (u * 0.62f + v * 0.78f - 0.36f) / 0.055f;
                col = mixc(col, rgb(255, 255, 255), std::exp(-(r3 * r3)) * 0.10f);
            }
            // Luminous curved horizon / cloud bank.
            const float hy = 0.615f + 0.175f * smooth(u) - 0.020f * std::sin(u * 4.6f + 0.7f);
            const float hd = (v - (hy - 0.048f)) / 0.072f;
            col = mixc(col, rgb(240, 249, 255), std::exp(-hd * hd) * 0.55f);
            if (v > hy) {
                const float depth = clamp01((v - hy) / 0.26f);
                RGBA bank = mixc(rgb(230, 243, 255), rgb(174, 212, 248), smooth(depth));
                const float wave = 0.5f + 0.5f * std::sin(u * 9.0f + depth * 7.0f + 1.2f);
                bank = mixc(bank, rgb(255, 255, 255), wave * 0.22f);
                col = mixc(col, bank, smooth(clamp01((v - hy) / 0.035f)) * 0.90f);
            }
            // Soft cumulus puffs floating above the bank.
            float cloudA = 0.0f, cloudShade = 0.0f;
            for (const CloudPuff &p : puffs) {
                const float dx = (u - p.x) * 1.7778f / p.rx;
                const float dy = (v - p.y) / p.ry;
                const float d = std::sqrt(dx * dx + dy * dy);
                if (d >= 1.0f) continue;
                float f = 1.0f - d;
                f = f * f * (3.0f - 2.0f * f);
                const float term = f * p.a;
                const float light = clamp01(0.62f + (p.y - v) / (p.ry * 1.55f));
                cloudA += term;
                cloudShade += light * term;
            }
            if (cloudA > 0.001f) {
                const float cov = clamp01(1.0f - 1.0f / (1.0f + cloudA * 1.15f));
                const float shade = cloudShade / cloudA;
                const RGBA cloudCol = mixc(rgb(190, 214, 244), rgb(255, 255, 255), shade);
                col = mixc(col, cloudCol, cov * 0.90f);
            }
            // Faint diagonal light ribbon.
            const float sd = (u * 0.55f + v * 0.80f - 0.78f) / 0.22f;
            col = mixc(col, rgb(255, 255, 255), std::exp(-sd * sd) * 0.07f);
            const float grain = (hash2(x, y) - 0.5f) * 2.2f;
            col.r = static_cast<uint8_t>(std::clamp(col.r + grain, 0.0f, 255.0f));
            col.g = static_cast<uint8_t>(std::clamp(col.g + grain, 0.0f, 255.0f));
            col.b = static_cast<uint8_t>(std::clamp(col.b + grain, 0.0f, 255.0f));
            col.a = 255;
            img.px[static_cast<size_t>(y) * W + static_cast<size_t>(x)] = col;
        }
    }
    return img;
}

Image renderWallpaper(const std::string &id) {
    if (id == "win98" || id == "winclouds" || id == "winteal") return renderWindowsScenery(id);
    if (id == "vita") return renderVitaWallpaper();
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
        // SOCOMA: Apple-inspired abstract dark wallpaper - deep indigo field with soft colour orbs.
        s.top = rgb(6, 8, 24);
        s.bottom = rgb(16, 13, 46);
        s.sweepCol = rgb(130, 170, 255);
        s.sweepA = 0.055f;
        s.sweepPos = 0.52f;
        s.sweepWidth = 0.30f;
        s.sweepSlope = 0.75f;
        s.glows = {
            {0.20f, 0.22f, 0.62f, 0.70f, rgb(10, 132, 255)},
            {0.82f, 0.24f, 0.56f, 0.62f, rgb(120, 80, 255)},
            {0.72f, 0.86f, 0.66f, 0.58f, rgb(255, 55, 122)},
            {0.14f, 0.88f, 0.50f, 0.44f, rgb(60, 80, 230)},
            {0.48f, 0.48f, 0.40f, 0.22f, rgb(255, 159, 10)},
        };
        s.ribbons = {
            {0.58f, 0.060f, 2.4f, 0.8f, 0.03f, 4.4f, 1.2f, 0.060f, 0.20f, rgb(170, 205, 255)},
            {0.71f, -0.050f, 3.1f, 2.2f, 0.02f, 5.4f, 0.4f, 0.045f, 0.15f, rgb(255, 165, 212)},
        };
        s.vignette = 0.32f;
    } else if (id == "win98") {
        // Classic Windows 98 teal desktop: flat, no gradients or glow.
        s.top = rgb(0, 128, 128);
        s.bottom = rgb(0, 128, 128);
        s.sweepCol = rgb(0, 128, 128);
        s.sweepA = 0.0f;
        s.sweepPos = 0.50f;
        s.sweepWidth = 0.50f;
        s.glows = {};
        s.ribbons = {};
        s.vignette = 0.0f;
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
    } else if (id == "switch") {
        // Nintendo Switch HOME Basic Black: calm flat dark charcoal field.
        s.top = rgb(46, 46, 48);
        s.bottom = rgb(36, 36, 38);
        s.sweepCol = rgb(70, 70, 74);
        s.sweepA = 0.02f;
        s.sweepPos = 0.50f;
        s.sweepWidth = 0.62f;
        s.glows = {};
        s.ribbons = {};
        s.vignette = 0.10f;
    } else if (id == "psp") {
        // PSP XMB: deep blue field with the classic bright blue/cyan flowing wave.
        s.top = rgb(4, 10, 28);
        s.bottom = rgb(8, 24, 64);
        s.sweepCol = rgb(90, 170, 255);
        s.sweepA = 0.05f;
        s.sweepPos = 0.52f;
        s.sweepWidth = 0.36f;
        s.sweepSlope = 0.55f;
        s.glows = {
            {0.32f, 0.66f, 0.62f, 0.58f, rgb(0, 120, 255)},
            {0.68f, 0.50f, 0.50f, 0.36f, rgb(60, 160, 255)},
            {0.52f, 0.86f, 0.55f, 0.28f, rgb(150, 220, 255)},
        };
        s.ribbons = {
            {0.52f, 0.085f, 2.6f, 0.4f, 0.040f, 5.2f, 1.4f, 0.085f, 0.55f, rgb(30, 130, 255)},
            {0.62f, 0.060f, 3.4f, 1.8f, 0.030f, 6.4f, 0.6f, 0.060f, 0.40f, rgb(90, 190, 255)},
            {0.42f, 0.045f, 2.2f, 2.6f, 0.022f, 7.4f, 1.0f, 0.040f, 0.32f, rgb(170, 230, 255)},
            {0.74f, 0.030f, 4.2f, 0.7f, 0.018f, 8.4f, 1.8f, 0.045f, 0.24f, rgb(20, 80, 220)},
        };
        s.vignette = 0.56f;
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

            if (gWallpaperEffects) {
                // Diagonal light sweep + saturated glows and ribbons. With effects
                // off the wallpaper falls back to the plain base gradient so the
                // toggle has an obvious visual meaning.
                float sd = (u * 0.55f + v * s.sweepSlope - s.sweepPos) / s.sweepWidth;
                float sw = std::exp(-sd * sd);
                col = mixc(col, s.sweepCol, clamp01(sw * s.sweepA * 1.45f));
                for (const Glow &g : s.glows) {
                    float dx = (u - g.x) * aspect;
                    float dy = (v - g.y);
                    float d = std::sqrt(dx * dx + dy * dy) / g.r;
                    if (d < 1.0f) {
                        float f = 1.0f - d;
                        f = f * f * (3.0f - 2.0f * f);
                        col = mixc(col, g.col, std::min(1.0f, f * f * g.a * 1.35f));
                    }
                }
                for (const Ribbon &r : s.ribbons) {
                    float curve = r.y + r.amp * std::sin(u * r.freq + r.phase) +
                                  r.amp2 * std::sin(u * r.freq2 + r.phase2);
                    float d = v - curve;
                    float band = std::exp(-(d * d) / (2.0f * r.thick * r.thick));
                    col = mixc(col, r.col, clamp01(band * r.a * 1.65f));
                }
            }
            // Soft vignette for center focus.
            float vx = (u - 0.5f) * 1.12f;
            float vy = (v - 0.5f);
            float vd = std::sqrt(vx * vx + vy * vy);
            float vig = 1.0f - s.vignette * smooth((vd - 0.34f) / 0.56f);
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

const Palette *gActivePalette = nullptr;

const std::vector<ThemeDef> &themeDefs() {
    static const std::vector<ThemeDef> defs = {
        {"aurora", "Aurora"},
        {"sunset", "Sunset"},
        {"mint", "Mint"},
        {"mono", "Mono"},
        {"socoma", "SOCOMA"},
        {"win98", "Windows 98"},
        {"macos", "macOS"},
        {"psp", "PSP Wave"},
        {"switch", "Switch"},
        {"vita", "PS Vita"},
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
        {"socoma", "SOCOMA", "SOCOMA", rgb(64, 140, 255), rgb(255, 100, 160)},
        {"win98", "Поля", "Fields", rgb(80, 170, 230), rgb(86, 170, 60)},
        {"macos", "macOS", "macOS", rgb(96, 150, 255), rgb(244, 170, 200)},
        {"psp", "PSP Wave", "PSP Wave", rgb(20, 70, 190), rgb(90, 180, 255)},
        {"winclouds", "Облака", "Clouds", rgb(60, 140, 230), rgb(220, 236, 250)},
        {"winteal", "Классика", "Classic", rgb(0, 128, 128), rgb(0, 96, 108)},
        {"switch", "Switch", "Switch", rgb(44, 44, 46), rgb(28, 28, 30)},
        {"vita", "PS Vita", "PS Vita", rgb(28, 120, 226), rgb(186, 228, 252)},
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

const std::vector<AccentDef> &accentDefsForTheme(const std::string &themeId) {
    if (themeId == "win98") {
        // Classic solid colour schemes - no gradients in the Windows 98 interface.
        static const std::vector<AccentDef> defs = {
            {"auto", "Классика", "Classic", rgb(0, 0, 128), rgb(0, 0, 128)},
            {"teal", "Бирюзовый", "Teal", rgb(0, 128, 128), rgb(0, 128, 128)},
            {"olive", "Оливковый", "Olive", rgb(128, 128, 0), rgb(128, 128, 0)},
            {"purple", "Пурпурный", "Purple", rgb(128, 0, 128), rgb(128, 0, 128)},
            {"maroon", "Бордовый", "Maroon", rgb(128, 0, 0), rgb(128, 0, 0)},
            {"gray", "Серый", "Gray", rgb(128, 128, 128), rgb(128, 128, 128)},
        };
        return defs;
    }
    if (themeId == "switch") {
        // Nintendo Switch HOME palette: neon cyan selection plus Joy-Con red/blue accents.
        static const std::vector<AccentDef> defs = {
            {"auto", "Неон", "Neon", rgb(0, 195, 227), rgb(0, 195, 227)},
            {"red", "Красный", "Red", rgb(255, 69, 58), rgb(255, 69, 58)},
            {"blue", "Синий", "Blue", rgb(10, 132, 255), rgb(10, 132, 255)},
            {"green", "Зелёный", "Green", rgb(48, 209, 88), rgb(48, 209, 88)},
            {"yellow", "Жёлтый", "Yellow", rgb(255, 214, 10), rgb(255, 214, 10)},
            {"purple", "Фиолетовый", "Purple", rgb(175, 82, 222), rgb(175, 82, 222)},
        };
        return defs;
    }
    if (themeId == "psp") {
        // Classic XMB solid palette (no gradients on selection chrome).
        static const std::vector<AccentDef> defs = {
            {"auto", "Синий", "Blue", rgb(64, 152, 255), rgb(64, 152, 255)},
            {"green", "Зелёный", "Green", rgb(64, 200, 120), rgb(64, 200, 120)},
            {"red", "Красный", "Red", rgb(255, 92, 92), rgb(255, 92, 92)},
            {"yellow", "Жёлтый", "Yellow", rgb(255, 206, 84), rgb(255, 206, 84)},
            {"purple", "Фиолетовый", "Purple", rgb(160, 120, 255), rgb(160, 120, 255)},
        };
        return defs;
    }
    if (themeId == "socoma" || themeId == "macos" || themeId == "vita") {
        // Apple-style system colours (solid, no gradients).
        static const std::vector<AccentDef> defs = {
            {"auto", "Синий", "Blue", rgb(10, 132, 255), rgb(10, 132, 255)},
            {"violet", "Фиолетовый", "Purple", rgb(175, 82, 222), rgb(175, 82, 222)},
            {"pink", "Розовый", "Pink", rgb(255, 55, 95), rgb(255, 55, 95)},
            {"red", "Красный", "Red", rgb(255, 69, 58), rgb(255, 69, 58)},
            {"orange", "Оранжевый", "Orange", rgb(255, 159, 10), rgb(255, 159, 10)},
            {"yellow", "Жёлтый", "Yellow", rgb(255, 214, 10), rgb(255, 214, 10)},
            {"green", "Зелёный", "Green", rgb(48, 209, 88), rgb(48, 209, 88)},
        };
        return defs;
    }
    return accentDefs();
}

bool accentAvailableForTheme(const std::string &themeId, const std::string &accentId) {
    for (const AccentDef &a : accentDefsForTheme(themeId))
        if (a.id == accentId) return true;
    return false;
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
        // SOCOMA: Apple-inspired dark interface (iOS/macOS Dark Mode): frosted
        // translucent surfaces, large continuous corners, systemBlue accent,
        // neutral labels and solid Apple system colours.
        p.chrome = ThemeChrome::Socoma;
        p.accent = rgb(10, 132, 255);
        p.accent2 = rgb(10, 132, 255);
        p.glass = rgba255(28, 28, 30, 220);
        p.glassStrong = rgba255(36, 36, 38, 246);
        p.text = rgb(242, 242, 247);
        p.textDim = rgba255(235, 235, 245, 160);
        p.textFaint = rgba255(235, 235, 245, 86);
        p.stroke = rgba255(255, 255, 255, 26);
        p.strokeStrong = rgba255(255, 255, 255, 62);
        p.chip = rgba255(58, 58, 60, 225);
        p.shadow = rgba255(0, 0, 0, 150);
        p.onAccent = rgb(255, 255, 255);
        p.scrim = rgba255(0, 0, 0, 152);
        p.danger = rgb(255, 69, 58);
        p.warning = rgb(255, 159, 10);
        p.success = rgb(48, 209, 88);
        p.widgetTop = rgb(28, 28, 30);
        p.widgetBot = rgb(28, 28, 30);
        p.cornerScale = 1.28f;
        customWidget = true;
    } else if (themeId == "win98") {
        // Classic Windows 98: beveled gray chrome, navy selection, zero gradients.
        p.chrome = ThemeChrome::Win98;
        p.accent = rgb(0, 0, 128);
        p.accent2 = rgb(0, 0, 128);
        p.glass = rgba255(192, 192, 192, 255);
        p.glassStrong = rgba255(212, 208, 200, 255);
        p.text = rgb(0, 0, 0);
        p.textDim = rgb(64, 64, 64);
        p.textFaint = rgb(110, 110, 110);
        p.stroke = rgba255(128, 128, 128, 255);
        p.strokeStrong = rgba255(64, 64, 64, 255);
        p.chip = rgb(223, 223, 223);
        p.shadow = rgba255(0, 0, 0, 0);
        p.onAccent = rgb(255, 255, 255);
        p.scrim = rgba255(0, 0, 0, 120);
        p.danger = rgb(196, 0, 0);
        p.warning = rgb(176, 104, 0);
        p.success = rgb(0, 128, 0);
        p.widgetTop = rgb(192, 192, 192);
        p.widgetBot = rgb(192, 192, 192);
        p.cornerScale = 0.0f;
        p.dark = false;
        p.retroBevel = true;
        customWidget = true;
    } else if (themeId == "macos") {
        p.chrome = ThemeChrome::MacOS;
        p.accent = rgb(10, 132, 255);
        p.accent2 = rgb(10, 132, 255);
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
        // PSP XMB: flat dark translucent navy panels, thin blue rules, solid selection.
        // The glowing wave and gradients live only in the XMB wallpaper, not in UI chrome.
        p.chrome = ThemeChrome::PSP;
        p.accent = rgb(64, 152, 255);
        p.accent2 = rgb(64, 152, 255);
        p.glass = rgba255(10, 24, 56, 222);
        p.glassStrong = rgba255(12, 28, 64, 244);
        p.text = rgb(242, 247, 255);
        p.textDim = rgba255(206, 226, 255, 190);
        p.textFaint = rgba255(170, 195, 230, 120);
        p.stroke = rgba255(110, 180, 255, 90);
        p.strokeStrong = rgba255(140, 200, 255, 150);
        p.chip = rgba255(32, 64, 128, 180);
        p.shadow = rgba255(0, 0, 20, 170);
        p.onAccent = rgb(4, 10, 22);
        p.widgetTop = rgb(12, 28, 64);
        p.widgetBot = rgb(12, 28, 64);
        p.cornerScale = 0.60f;
        customWidget = true;
    } else if (themeId == "switch") {
        // Nintendo Switch HOME-inspired: flat charcoal surfaces, thin light frames,
        // nearly square tiles, neon cyan selection and Joy-Con red/blue palette.
        p.chrome = ThemeChrome::SwitchHome;
        p.accent = rgb(0, 195, 227);
        p.accent2 = rgb(0, 195, 227);
        p.glass = rgba255(52, 52, 54, 235);
        p.glassStrong = rgba255(64, 64, 66, 250);
        p.text = rgb(240, 240, 240);
        p.textDim = rgba255(224, 224, 224, 178);
        p.textFaint = rgba255(204, 204, 204, 108);
        p.stroke = rgba255(255, 255, 255, 40);
        p.strokeStrong = rgba255(255, 255, 255, 92);
        p.chip = rgba255(80, 80, 82, 235);
        p.shadow = rgba255(0, 0, 0, 105);
        p.scrim = rgba255(0, 0, 0, 150);
        p.danger = rgb(255, 79, 92);
        p.warning = rgb(255, 200, 87);
        p.success = rgb(76, 217, 100);
        p.widgetTop = rgb(52, 52, 54);
        p.widgetBot = rgb(52, 52, 54);
        p.cornerScale = 0.16f;
        customWidget = true;
    } else if (themeId == "vita") {
        // PS Vita LiveArea-inspired: bright white translucent glass, very round cards,
        // vivid blue selection and dark readable text.
        p.chrome = ThemeChrome::Vita;
        p.accent = rgb(10, 132, 255);
        p.accent2 = rgb(10, 132, 255);
        p.glass = rgba255(255, 255, 255, 190);
        p.glassStrong = rgba255(255, 255, 255, 230);
        p.text = rgb(20, 24, 44);
        p.textDim = rgba255(20, 24, 44, 172);
        p.textFaint = rgba255(20, 24, 44, 100);
        p.stroke = rgba255(255, 255, 255, 180);
        p.strokeStrong = rgba255(255, 255, 255, 235);
        p.chip = rgba255(255, 255, 255, 176);
        p.shadow = rgba255(0, 20, 50, 78);
        p.scrim = rgba255(10, 20, 40, 120);
        p.danger = rgb(230, 50, 60);
        p.warning = rgb(190, 120, 0);
        p.success = rgb(0, 148, 96);
        p.widgetTop = rgb(255, 255, 255);
        p.widgetBot = rgb(238, 244, 255);
        p.cornerScale = 1.5f;
        p.dark = false;
        customWidget = true;
    } else {
        p.accent = rgb(79, 227, 193);
        p.accent2 = rgb(139, 124, 255);
        p.glass = rgba255(12, 16, 34, 196);
        p.glassStrong = rgba255(13, 18, 38, 240);
    }

    if (accentId != "auto" && !accentId.empty()) {
        for (const AccentDef &a : accentDefsForTheme(themeId)) {
            if (accentId == a.id) {
                p.accent = a.color;
                p.accent2 = a.color2;
                break;
            }
        }
    }
    const bool flat = p.chrome == ThemeChrome::Win98;
    if (flat) p.accent2 = p.accent;
    if (p.chrome == ThemeChrome::PSP) p.accent2 = p.accent; // solid XMB selection, no gradients
    if (!customWidget) {
        p.widgetTop = mixc(rgb(20, 27, 56), p.accent, 0.16f);
        p.widgetBot = mixc(rgb(8, 11, 24), p.accent2, 0.13f);
    }
    // Pick the foreground with the higher WCAG contrast against the accent.
    // This guarantees readable glyphs for every theme/accent combination,
    // including neon cyan, yellow and pastel accents.
    const uint8_t onAccentV = chooseOnAccent(p.accent);
    p.onAccent = rgba255(onAccentV, onAccentV == 255 ? 255 : static_cast<uint8_t>(onAccentV + 8),
                         onAccentV == 255 ? 255 : static_cast<uint8_t>(onAccentV + 24));
    p.accentSoft = alphaOf(p.accent, 46);
    return p;
}

bool gWallpaperEffects = true;

namespace {
std::map<std::string, Image> &customWallpapers() {
    static std::map<std::string, Image> m;
    return m;
}
} // namespace

bool isAlbumWallpaperId(const std::string &id) { return id.rfind("album:", 0) == 0; }

void setCustomWallpaper(const std::string &id, Image image) {
    if (image.valid()) customWallpapers()[id] = std::move(image);
    else customWallpapers().erase(id);
}

bool hasCustomWallpaper(const std::string &id) {
    auto it = customWallpapers().find(id);
    return it != customWallpapers().end() && it->second.valid();
}

const Image &wallpaperImage(const std::string &id) {
    if (isAlbumWallpaperId(id)) {
        auto &custom = customWallpapers();
        auto it = custom.find(id);
        if (it != custom.end() && it->second.valid()) return it->second;
        // Placeholder until the screenshot is decoded (or when the file is gone).
        auto ph = custom.find("__placeholder__");
        if (ph == custom.end()) {
            Image img;
            img.reset(64, 36);
            for (int y = 0; y < 36; ++y) {
                for (int x = 0; x < 64; ++x) {
                    img.px[static_cast<size_t>(y) * 64 + static_cast<size_t>(x)] =
                        mixc(rgb(22, 22, 28), rgb(44, 44, 54), static_cast<float>(y) / 35.0f);
                }
            }
            ph = custom.emplace("__placeholder__", std::move(img)).first;
        }
        return ph->second;
    }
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
    if (alpha < 0.999f) return;
    if (id == "switch") {
        // Flat Basic Black needs a recognisable preview cue in the picker.
        c.fillRoundRect(x, y, w, h, radius, rgb(42, 42, 45));
        c.strokeRoundRect(x + 0.5f, y + 0.5f, w - 1.0f, h - 1.0f, radius, 1.0f, rgba255(255, 255, 255, 28));
        c.fillRoundRect(x + w * 0.12f, y + h * 0.42f, w * 0.52f, h * 0.16f, h * 0.08f, rgba255(255, 255, 255, 42));
        c.fillRoundRect(x + w * 0.70f, y + h * 0.42f, w * 0.18f, h * 0.16f, h * 0.08f, rgba255(0, 195, 227, 220));
        c.fillRoundRect(x + w * 0.12f, y + h * 0.66f, w * 0.36f, h * 0.10f, h * 0.05f, rgba255(255, 255, 255, 26));
    } else if (id == "winteal") {
        c.fillRect(x, y, w, h * 0.12f, rgba255(0, 0, 82, 60));
        c.fillRoundRect(x + w * 0.08f, y + h * 0.26f, w * 0.42f, h * 0.46f, 3.0f, rgba255(255, 255, 255, 22));
        c.strokeRoundRect(x + w * 0.08f + 0.5f, y + h * 0.26f + 0.5f, w * 0.42f - 1.0f, h * 0.46f - 1.0f, 3.0f, 1.0f,
                          rgba255(255, 255, 255, 70));
    }
}
