#pragma once

// Shared low-level drawing helpers used by the render_*.cpp translation units.

#include "gfx.h"

#include <algorithm>
#include <cmath>

namespace ui {

inline float clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }
inline float smooth01(float v) {
    v = clamp01(v);
    return v * v * (3.0f - 2.0f * v);
}
inline float easeOutCubic(float t) {
    t = clamp01(t);
    float u = 1.0f - t;
    return 1.0f - u * u * u;
}

inline RGBA inkDark() { return rgba255(17, 22, 38); }
inline RGBA inkDarkDim() { return rgba255(17, 22, 38, 168); }
inline RGBA whiteDim() { return rgba255(255, 255, 255, 186); }

// Vertical gradient inside a rounded rectangle. Colors are interpolated between
// y + t0*h (top) and y + t1*h (bottom); clamped outside that band.
// roundVGradRaw always renders the actual gradient (used for artwork scrims and
// cover overlays even in flat themes like Win98); roundVGrad applies the
// theme's flat-fill policy for UI surfaces.
inline void roundVGradRaw(Canvas &c, float x, float y, float w, float h, float r, RGBA top, RGBA bottom,
                          float t0 = 0.0f, float t1 = 1.0f) {
    if (w <= 0.0f || h <= 0.0f) return;
    if (top.a == 0 && bottom.a == 0) return;
    r = std::clamp(r, 0.0f, std::min(w, h) * 0.5f);
    const float y0 = y + t0 * h, y1 = y + t1 * h;
    const float span = std::max(1.0f, y1 - y0);
    int yA = std::max(0, static_cast<int>(std::floor(y)));
    int yB = std::min(c.h, static_cast<int>(std::ceil(y + h)));
    for (int yy = yA; yy < yB; ++yy) {
        const float fy = static_cast<float>(yy) + 0.5f;
        float xl = 0.0f, xr = 0.0f;
        if (!roundedRowExtent(x, y, w, h, r, fy, xl, xr)) continue;
        float t = clamp01((fy - y0) / span);
        RGBA col = mixc(top, bottom, t);
        if (col.a == 0) continue;
        c.fillSpanAA(xl, xr, yy, col);
    }
}

inline void roundVGrad(Canvas &c, float x, float y, float w, float h, float r, RGBA top, RGBA bottom,
                       float t0 = 0.0f, float t1 = 1.0f) {
    if (w <= 0.0f || h <= 0.0f) return;
    if (top.a == 0 && bottom.a == 0) return;
    if (gUiStyle.flatFills) {
        c.fillRoundRect(x, y, w, h, r, top.a > 0 ? top : bottom);
        return;
    }
    roundVGradRaw(c, x, y, w, h, r, top, bottom, t0, t1);
}

// Raw rounded-rectangle helpers that ignore gUiStyle.cornerScale. Used for
// specific Windows-style title plates in Win98 where the rest of the chrome is square.
inline bool roundedRowExtentNoScale(float x, float y, float w, float h, float r, float fy, float &xl, float &xr) {
    if (w <= 0.0f || h <= 0.0f || fy <= y || fy >= y + h) return false;
    r = std::clamp(r, 0.0f, std::min(w, h) * 0.5f);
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

inline void roundRectRaw(Canvas &c, float x, float y, float w, float h, float r, RGBA col) {
    if (col.a == 0 || w <= 0.0f || h <= 0.0f) return;
    const int y0 = std::max(0, static_cast<int>(std::floor(y)));
    const int y1 = std::min(c.h, static_cast<int>(std::ceil(y + h)));
    for (int yy = y0; yy < y1; ++yy) {
        float xl = 0.0f, xr = 0.0f;
        if (!roundedRowExtentNoScale(x, y, w, h, r, static_cast<float>(yy) + 0.5f, xl, xr)) continue;
        c.fillSpanAA(xl, xr, yy, col);
    }
}

inline void roundGradRaw(Canvas &c, float x, float y, float w, float h, float r, RGBA top, RGBA bottom,
                         float t0 = 0.0f, float t1 = 1.0f) {
    if ((top.a == 0 && bottom.a == 0) || w <= 0.0f || h <= 0.0f) return;
    const float y0 = y + t0 * h, y1 = y + t1 * h;
    const float span = std::max(1.0f, y1 - y0);
    const int ya = std::max(0, static_cast<int>(std::floor(y)));
    const int yb = std::min(c.h, static_cast<int>(std::ceil(y + h)));
    for (int yy = ya; yy < yb; ++yy) {
        float xl = 0.0f, xr = 0.0f;
        if (!roundedRowExtentNoScale(x, y, w, h, r, static_cast<float>(yy) + 0.5f, xl, xr)) continue;
        const float t = clamp01((static_cast<float>(yy) + 0.5f - y0) / span);
        const RGBA col = mixc(top, bottom, t);
        if (col.a == 0) continue;
        c.fillSpanAA(xl, xr, yy, col);
    }
}

inline void roundStrokeRaw(Canvas &c, float x, float y, float w, float h, float r, float thickness, RGBA col) {
    if (col.a == 0 || w <= 0.0f || h <= 0.0f || thickness <= 0.0f) return;
    r = std::clamp(r, 0.0f, std::min(w, h) * 0.5f);
    const float ht = thickness * 0.5f;
    const float ox = x - ht, oy = y - ht, ow = w + thickness, oh = h + thickness;
    const float orad = std::max(0.0f, r + ht);
    const float ix = x + ht, iy = y + ht, iw = w - thickness, ih = h - thickness;
    const float irad = std::max(0.0f, r - ht);
    const int y0 = std::max(0, static_cast<int>(std::floor(oy - ht - 1.0f)));
    const int y1 = std::min(c.h, static_cast<int>(std::ceil(oy + oh + ht + 1.0f)));
    for (int yy = y0; yy < y1; ++yy) {
        const float fy = static_cast<float>(yy) + 0.5f;
        float xl = 0.0f, xr = 0.0f;
        if (!roundedRowExtentNoScale(ox, oy, ow, oh, orad, fy, xl, xr)) continue;
        float xli = 0.0f, xri = 0.0f;
        if (iw <= 0.0f || ih <= 0.0f || !roundedRowExtentNoScale(ix, iy, iw, ih, irad, fy, xli, xri)) {
            c.fillSpanAA(xl, xr, yy, col);
            continue;
        }
        if (xli > xl) c.fillSpanAA(xl, xli, yy, col);
        if (xr > xri) c.fillSpanAA(xri, xr, yy, col);
    }
}

// Soft radial glow clipped to a rounded rectangle.
inline void roundGlow(Canvas &c, float x, float y, float w, float h, float r, float gx, float gy, float gr, RGBA color) {
    if (gUiStyle.flatGlow) return;
    if (w <= 0.0f || h <= 0.0f || color.a == 0 || gr <= 0.0f) return;
    r = std::clamp(r, 0.0f, std::min(w, h) * 0.5f);
    const float cx = x + w * 0.5f, cy = y + h * 0.5f, hw = w * 0.5f, hh = h * 0.5f;
    int x0 = std::max(0, static_cast<int>(std::floor(std::max(x, gx - gr) - 1.0f)));
    int y0 = std::max(0, static_cast<int>(std::floor(std::max(y, gy - gr) - 1.0f)));
    int x1 = std::min(c.w, static_cast<int>(std::ceil(std::min(x + w, gx + gr) + 1.0f)));
    int y1 = std::min(c.h, static_cast<int>(std::ceil(std::min(y + h, gy + gr) + 1.0f)));
    for (int yy = y0; yy < y1; ++yy) {
        float fy = static_cast<float>(yy) + 0.5f;
        for (int xx = x0; xx < x1; ++xx) {
            float fx = static_cast<float>(xx) + 0.5f;
            float shape = 0.5f - sdRoundBox(fx, fy, cx, cy, hw, hh, r);
            if (shape <= 0.0f) continue;
            float dx = fx - gx, dy = fy - gy;
            float d = std::sqrt(dx * dx + dy * dy) / gr;
            if (d >= 1.0f) continue;
            float f = 1.0f - d;
            f = f * f * (3.0f - 2.0f * f);
            float cov = std::min(shape, 1.0f) * std::min(f * 1.1f, 1.0f);
            c.blendPixelCoverage(xx, yy, color, cov);
        }
    }
}

// Arc stroke with round-ish caps from angle a0 to a1 (radians, clockwise in screen space).
inline void arc(Canvas &c, float cx, float cy, float radius, float thickness, float a0, float a1, RGBA color) {
    if (color.a == 0 || radius <= 0.0f || thickness <= 0.0f || a1 <= a0) return;
    float ht = thickness * 0.5f;
    float rr = radius + ht + 2.0f;
    float pad = ht + 2.0f;
    int x0 = std::max(0, static_cast<int>(std::floor(cx - rr - pad)));
    int y0 = std::max(0, static_cast<int>(std::floor(cy - rr - pad)));
    int x1 = std::min(c.w, static_cast<int>(std::ceil(cx + rr + pad)));
    int y1 = std::min(c.h, static_cast<int>(std::ceil(cy + rr + pad)));
    float e0x = cx + std::cos(a0) * radius, e0y = cy + std::sin(a0) * radius;
    float e1x = cx + std::cos(a1) * radius, e1y = cy + std::sin(a1) * radius;
    c.fillSDF(static_cast<float>(x0), static_cast<float>(y0), static_cast<float>(x1 - x0), static_cast<float>(y1 - y0),
              [=](float px, float py) {
                  float dx = px - cx, dy = py - cy;
                  float dist = std::sqrt(dx * dx + dy * dy);
                  if (a1 - a0 >= 6.2831f) return std::fabs(dist - radius) - ht;
                  float ang = std::atan2(dy, dx);
                  auto norm = [](float a) {
                      while (a < -3.14159265f) a += 6.2831853f;
                      while (a > 3.14159265f) a -= 6.2831853f;
                      return a;
                  };
                  float mid = (a0 + a1) * 0.5f, half = (a1 - a0) * 0.5f;
                  float diff = std::fabs(norm(ang - mid));
                  if (diff <= half) return std::fabs(dist - radius) - ht;
                  float pdx0 = px - e0x, pdy0 = py - e0y;
                  float pdx1 = px - e1x, pdy1 = py - e1y;
                  float d = std::min(std::sqrt(pdx0 * pdx0 + pdy0 * pdy0), std::sqrt(pdx1 * pdx1 + pdy1 * pdy1));
                  return d - ht;
              },
              color);
}

} // namespace ui
