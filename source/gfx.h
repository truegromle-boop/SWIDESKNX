#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

struct RGBA {
    uint8_t r = 0, g = 0, b = 0, a = 0;
};

inline RGBA rgb(uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) { return RGBA{r, g, b, a}; }
inline RGBA rgba255(uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) { return RGBA{r, g, b, a}; }

// 0xRRGGBB
inline RGBA hex(uint32_t v, uint8_t a = 255) {
    return RGBA{static_cast<uint8_t>((v >> 16) & 0xFF), static_cast<uint8_t>((v >> 8) & 0xFF),
                static_cast<uint8_t>(v & 0xFF), a};
}

inline RGBA mixc(RGBA a, RGBA b, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return RGBA{static_cast<uint8_t>(a.r + (b.r - a.r) * t), static_cast<uint8_t>(a.g + (b.g - a.g) * t),
                static_cast<uint8_t>(a.b + (b.b - a.b) * t), static_cast<uint8_t>(a.a + (b.a - a.a) * t)};
}

// Multiplies alpha by m (0..1), keeps rgb.
inline RGBA fade(RGBA c, float m) {
    return RGBA{c.r, c.g, c.b, static_cast<uint8_t>(std::clamp(c.a * m, 0.0f, 255.0f))};
}

inline RGBA withAlpha(RGBA c, uint8_t a) { return RGBA{c.r, c.g, c.b, a}; }

struct Image {
    int w = 0, h = 0;
    std::vector<RGBA> px;

    bool valid() const { return w > 0 && h > 0 && px.size() == static_cast<size_t>(w) * h; }
    void reset(int nw, int nh) {
        w = nw;
        h = nh;
        px.assign(static_cast<size_t>(nw) * nh, RGBA{0, 0, 0, 0});
    }
    RGBA &at(int x, int y) { return px[static_cast<size_t>(y) * w + x]; }
    const RGBA &at(int x, int y) const { return px[static_cast<size_t>(y) * w + x]; }
};

inline Image makeImage(int w, int h, RGBA c) {
    Image im;
    im.reset(w, h);
    std::fill(im.px.begin(), im.px.end(), c);
    return im;
}

class Canvas {
public:
    int w = 0, h = 0;
    std::vector<RGBA> px;

    Canvas() = default;
    Canvas(int nw, int nh) { resize(nw, nh); }

    void resize(int nw, int nh) {
        w = nw;
        h = nh;
        px.assign(static_cast<size_t>(w) * h, RGBA{0, 0, 0, 255});
    }
    void clear(RGBA c = RGBA{0, 0, 0, 255});
    void fill(RGBA c) { clear(c); }

    void blendPixel(int x, int y, RGBA c);
    void blendPixelCoverage(int x, int y, RGBA c, float cov);
    void blendSpan(int x0, int x1, int y, RGBA c);
    // Anti-aliased horizontal span [xl, xr) on row y (fast full-row fill for the interior).
    void fillSpanAA(float xl, float xr, int y, RGBA c);

    void fillRect(float x, float y, float w, float h, RGBA c);
    void fillRoundRect(float x, float y, float w, float h, float r, RGBA c);
    void fillRoundRectGradV(float x, float y, float w, float h, float r, RGBA top, RGBA bottom);
    void strokeRoundRect(float x, float y, float w, float h, float r, float thickness, RGBA c);
    void fillCircle(float cx, float cy, float r, RGBA c);
    void strokeCircle(float cx, float cy, float r, float thickness, RGBA c);
    void line(float x1, float y1, float x2, float y2, float thickness, RGBA c);
    void fillVGradient(float x, float y, float w, float h, RGBA top, RGBA bottom);
    void fillHGradient(float x, float y, float w, float h, RGBA left, RGBA right);

    // Soft drop shadow under a rounded box (expanded by blur).
    void softShadow(float x, float y, float w, float h, float r, float blur, float spread, RGBA color);

    // Generic signed-distance shape: sd(px, py) < 0 inside. Returns nothing.
    template <class F>
    void fillSDF(float bx, float by, float bw, float bh, F sd, RGBA c) {
        if (c.a == 0) return;
        int x0 = static_cast<int>(std::floor(bx));
        int y0 = static_cast<int>(std::floor(by));
        int x1 = static_cast<int>(std::ceil(bx + bw));
        int y1 = static_cast<int>(std::ceil(by + bh));
        x0 = std::max(0, x0);
        y0 = std::max(0, y0);
        x1 = std::min(w, x1);
        y1 = std::min(h, y1);
        for (int y = y0; y < y1; ++y) {
            float fy = static_cast<float>(y) + 0.5f;
            for (int x = x0; x < x1; ++x) {
                float fx = static_cast<float>(x) + 0.5f;
                float d = sd(fx, fy);
                float cov = 0.5f - d;
                if (cov <= 0.0f) continue;
                if (cov > 1.0f) cov = 1.0f;
                blendPixelCoverage(x, y, c, cov);
            }
        }
    }

    // Center-crop cover blit with rounded corners and bilinear sampling.
    void drawImageCover(const Image &img, float x, float y, float w, float h, float radius, float opacity = 1.0f);
    void drawImageContain(const Image &img, float x, float y, float w, float h, float opacity = 1.0f);
    // Bilinear stretched blit (used for wallpapers and previews).
    void drawImageScaled(const Image &img, float x, float y, float w, float h, float opacity = 1.0f);
    void blit(const Image &img, float x, float y, float opacity = 1.0f);
    // Blits another canvas with straight-alpha source-over (keeps its alpha).
    void blit(const Canvas &other, float x, float y, float opacity = 1.0f);
};

// Global UI shape style applied by the drawing primitives (corner rounding).
struct UiStyle {
    float cornerScale = 1.0f;
    bool flatFills = false;   // Win98/SOCOMA: solid fills instead of gradients
    bool noShadows = false;   // Win98/SOCOMA: no blurred drop shadows
    bool flatGlow = false;    // Win98/SOCOMA: no radial glows
    int chrome = 0;           // mirrors ThemeChrome
};
extern UiStyle gUiStyle;

// Horizontal extent of a rounded rectangle at vertical sample fy.
// Returns false when the sample is outside the rectangle.
inline bool roundedRowExtent(float x, float y, float w, float h, float r, float fy, float &xl, float &xr) {
    if (w <= 0.0f || h <= 0.0f || fy <= y || fy >= y + h) return false;
    r = std::clamp(r * gUiStyle.cornerScale, 0.0f, std::min(w, h) * 0.5f);
    const float cx = x + w * 0.5f;
    float half = w * 0.5f;
    float dy = 0.0f;
    if (fy < y + r) dy = (y + r) - fy;
    else if (fy > y + h - r) dy = fy - (y + h - r);
    if (dy > 0.0f) {
        if (dy >= r) return false;
        half = (w * 0.5f - r) + std::sqrt(std::max(0.0f, r * r - dy * dy));
    }
    xl = cx - half;
    xr = cx + half;
    return xr > xl;
}

// Exposed SDF helpers (used by icons and custom shapes).
inline float sdRoundBox(float px, float py, float cx, float cy, float halfW, float halfH, float r) {
    float qx = std::fabs(px - cx) - (halfW - r);
    float qy = std::fabs(py - cy) - (halfH - r);
    float ax = std::max(qx, 0.0f);
    float ay = std::max(qy, 0.0f);
    return std::sqrt(ax * ax + ay * ay) + std::min(std::max(qx, qy), 0.0f) - r;
}

inline float sdSegment(float px, float py, float ax, float ay, float bx, float by) {
    float pax = px - ax, pay = py - ay;
    float bax = bx - ax, bay = by - ay;
    float h = std::clamp((pax * bax + pay * bay) / std::max(1e-6f, bax * bax + bay * bay), 0.0f, 1.0f);
    float dx = pax - bax * h, dy = pay - bay * h;
    return std::sqrt(dx * dx + dy * dy);
}

// Linear gradient helper used by wallpaper builder.
RGBA lerpColor(RGBA a, RGBA b, float t);

// Host-only helper (implemented in gfx.cpp, no-op on Switch build): writes 24-bit BMP.
bool writeBMP(const Canvas &c, const std::string &path);
