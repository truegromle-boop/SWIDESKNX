#include "gfx.h"

#include <cstdio>
#include <fstream>
#include <unordered_map>

UiStyle gUiStyle;

RGBA lerpColor(RGBA a, RGBA b, float t) { return mixc(a, b, t); }

void Canvas::clear(RGBA c) {
    if (!px.empty()) std::fill(px.begin(), px.end(), c);
}

void Canvas::blendPixel(int x, int y, RGBA c) {
    if (x < 0 || y < 0 || x >= w || y >= h) return;
    RGBA &d = px[static_cast<size_t>(y) * w + x];
    if (c.a == 0) return;
    if (c.a == 255) {
        d = c;
        d.a = 255;
        return;
    }
    // Straight-alpha source-over compositing.
    int sa = c.a;
    int da = d.a;
    if (da == 255) {
        int ia = 255 - sa;
        d.r = static_cast<uint8_t>((c.r * sa + d.r * ia + 127) / 255);
        d.g = static_cast<uint8_t>((c.g * sa + d.g * ia + 127) / 255);
        d.b = static_cast<uint8_t>((c.b * sa + d.b * ia + 127) / 255);
        return;
    }
    if (da == 0) {
        d = c;
        return;
    }
    int outA = sa + (da * (255 - sa) + 127) / 255;
    int wS = sa * 255;
    int wD = da * (255 - sa);
    d.r = static_cast<uint8_t>((c.r * wS + d.r * wD + outA * 127) / (outA * 255));
    d.g = static_cast<uint8_t>((c.g * wS + d.g * wD + outA * 127) / (outA * 255));
    d.b = static_cast<uint8_t>((c.b * wS + d.b * wD + outA * 127) / (outA * 255));
    d.a = static_cast<uint8_t>(outA);
}

void Canvas::blendPixelCoverage(int x, int y, RGBA c, float cov) {
    if (cov <= 0.0f || c.a == 0) return;
    int a = static_cast<int>(std::clamp(cov, 0.0f, 1.0f) * static_cast<float>(c.a) + 0.5f);
    if (a <= 0) return;
    RGBA cc = c;
    cc.a = static_cast<uint8_t>(std::min(255, a));
    blendPixel(x, y, cc);
}

void Canvas::blendSpan(int x0, int x1, int y, RGBA c) {
    if (y < 0 || y >= h) return;
    x0 = std::max(0, x0);
    x1 = std::min(w, x1);
    if (x0 >= x1 || c.a == 0) return;
    RGBA *row = px.data() + static_cast<size_t>(y) * w;
    if (c.a == 255) {
        for (int x = x0; x < x1; ++x) row[x] = c;
        return;
    }
    int a = c.a;
    int ia = 255 - a;
    for (int x = x0; x < x1; ++x) {
        RGBA &d = row[x];
        if (d.a == 255) {
            d.r = static_cast<uint8_t>((c.r * a + d.r * ia + 127) / 255);
            d.g = static_cast<uint8_t>((c.g * a + d.g * ia + 127) / 255);
            d.b = static_cast<uint8_t>((c.b * a + d.b * ia + 127) / 255);
        } else if (d.a == 0) {
            d.r = c.r;
            d.g = c.g;
            d.b = c.b;
            d.a = c.a;
        } else {
            // Straight-alpha source-over on a partially transparent canvas
            // (needed for the transparent desktop-cards layer and shadows).
            const int da = d.a;
            const int outA = a + (da * ia + 127) / 255;
            const int wS = a * 255;
            const int wD = da * ia;
            d.r = static_cast<uint8_t>((c.r * wS + d.r * wD + outA * 127) / (outA * 255));
            d.g = static_cast<uint8_t>((c.g * wS + d.g * wD + outA * 127) / (outA * 255));
            d.b = static_cast<uint8_t>((c.b * wS + d.b * wD + outA * 127) / (outA * 255));
            d.a = static_cast<uint8_t>(outA);
        }
    }
}

void Canvas::fillSpanAA(float xl, float xr, int y, RGBA c) {
    if (c.a == 0 || y < 0 || y >= h || xr <= xl) return;
    // Clip horizontally in float space so edge coverage stays exact.
    if (xr <= 0.0f || xl >= static_cast<float>(w)) return;
    if (xl < 0.0f) xl = 0.0f;
    if (xr > static_cast<float>(w)) xr = static_cast<float>(w);
    if (xr <= xl) return;
    int fullStart = static_cast<int>(std::ceil(xl));
    int fullEnd = static_cast<int>(std::floor(xr));
    if (fullEnd > fullStart) blendSpan(fullStart, fullEnd, y, c);
    // Left partial pixel.
    int xL = static_cast<int>(std::floor(xl));
    if (static_cast<float>(xL) < xl && xL >= 0 && xL < w) {
        float cov = std::min(1.0f, (static_cast<float>(xL) + 1.0f) - xl);
        blendPixelCoverage(xL, y, c, cov);
    }
    // Right partial pixel.
    int xR = static_cast<int>(std::floor(xr));
    if (xR < w && static_cast<float>(xR) < xr && xR >= 0 && xR != xL) {
        float cov = std::min(1.0f, xr - static_cast<float>(xR));
        blendPixelCoverage(xR, y, c, cov);
    }
}

void Canvas::fillRect(float x, float y, float w, float h, RGBA c) {
    if (c.a == 0 || w <= 0.0f || h <= 0.0f) return;
    int x0 = static_cast<int>(std::lround(x));
    int y0 = static_cast<int>(std::lround(y));
    int x1 = static_cast<int>(std::lround(x + w));
    int y1 = static_cast<int>(std::lround(y + h));
    y0 = std::max(0, y0);
    y1 = std::min(this->h, y1);
    for (int yy = y0; yy < y1; ++yy) blendSpan(x0, x1, yy, c);
}

void Canvas::fillRoundRect(float x, float y, float w, float h, float r, RGBA c) {
    if (c.a == 0 || w <= 0.0f || h <= 0.0f) return;
    r = std::clamp(r, 0.0f, std::min(w, h) * 0.5f);
    const int y0 = std::max(0, static_cast<int>(std::floor(y)));
    const int y1 = std::min(this->h, static_cast<int>(std::ceil(y + h)));
    for (int yy = y0; yy < y1; ++yy) {
        float xl = 0.0f, xr = 0.0f;
        if (!roundedRowExtent(x, y, w, h, r, static_cast<float>(yy) + 0.5f, xl, xr)) continue;
        fillSpanAA(xl, xr, yy, c);
    }
}

void Canvas::fillRoundRectGradV(float x, float y, float w, float h, float r, RGBA top, RGBA bottom) {
    if (w <= 0.0f || h <= 0.0f) return;
    r = std::clamp(r, 0.0f, std::min(w, h) * 0.5f);
    const int y0 = std::max(0, static_cast<int>(std::floor(y)));
    const int y1 = std::min(this->h, static_cast<int>(std::ceil(y + h)));
    for (int yy = y0; yy < y1; ++yy) {
        float xl = 0.0f, xr = 0.0f;
        const float fy = static_cast<float>(yy) + 0.5f;
        if (!roundedRowExtent(x, y, w, h, r, fy, xl, xr)) continue;
        const float t = std::clamp((fy - y) / h, 0.0f, 1.0f);
        fillSpanAA(xl, xr, yy, mixc(top, bottom, t));
    }
}

void Canvas::strokeRoundRect(float x, float y, float w, float h, float r, float thickness, RGBA c) {
    if (c.a == 0 || w <= 0.0f || h <= 0.0f || thickness <= 0.0f) return;
    r = std::clamp(r, 0.0f, std::min(w, h) * 0.5f);
    const float ht = thickness * 0.5f;
    const float ox = x - ht, oy = y - ht, ow = w + thickness, oh = h + thickness;
    const float orad = std::max(0.0f, r + ht);
    const float ix = x + ht, iy = y + ht, iw = w - thickness, ih = h - thickness;
    const float irad = std::max(0.0f, r - ht);
    const float pad = ht + 1.0f;
    const int y0 = std::max(0, static_cast<int>(std::floor(oy - pad)));
    const int y1 = std::min(this->h, static_cast<int>(std::ceil(oy + oh + pad)));
    for (int yy = y0; yy < y1; ++yy) {
        const float fy = static_cast<float>(yy) + 0.5f;
        float xl = 0.0f, xr = 0.0f;
        if (!roundedRowExtent(ox, oy, ow, oh, orad, fy, xl, xr)) continue;
        if (iw <= 0.0f || ih <= 0.0f) {
            fillSpanAA(xl, xr, yy, c);
            continue;
        }
        float xli = 0.0f, xri = 0.0f;
        if (!roundedRowExtent(ix, iy, iw, ih, irad, fy, xli, xri)) {
            fillSpanAA(xl, xr, yy, c);
            continue;
        }
        if (xli > xl) fillSpanAA(xl, xli, yy, c);
        if (xr > xri) fillSpanAA(xri, xr, yy, c);
    }
}

void Canvas::fillCircle(float cx, float cy, float r, RGBA c) {
    if (c.a == 0 || r <= 0.0f) return;
    fillSDF(
        cx - r - 1.0f, cy - r - 1.0f, 2.0f * r + 2.0f, 2.0f * r + 2.0f,
        [=](float px, float py) {
            float dx = px - cx, dy = py - cy;
            return std::sqrt(dx * dx + dy * dy) - r;
        },
        c);
}

void Canvas::strokeCircle(float cx, float cy, float r, float thickness, RGBA c) {
    if (c.a == 0 || r <= 0.0f || thickness <= 0.0f) return;
    float rr = r + thickness * 0.5f + 1.0f;
    fillSDF(
        cx - rr, cy - rr, 2.0f * rr, 2.0f * rr,
        [=](float px, float py) {
            float dx = px - cx, dy = py - cy;
            return std::fabs(std::sqrt(dx * dx + dy * dy) - r) - thickness * 0.5f;
        },
        c);
}

void Canvas::line(float x1, float y1, float x2, float y2, float thickness, RGBA c) {
    if (c.a == 0 || thickness <= 0.0f) return;
    float pad = thickness * 0.5f + 1.5f;
    float bx = std::min(x1, x2) - pad, by = std::min(y1, y2) - pad;
    float bw = std::fabs(x2 - x1) + pad * 2.0f, bh = std::fabs(y2 - y1) + pad * 2.0f;
    const float ht = thickness * 0.5f;
    fillSDF(
        bx, by, bw, bh,
        [=](float px, float py) { return sdSegment(px, py, x1, y1, x2, y2) - ht; }, c);
}

void Canvas::fillVGradient(float x, float y, float w, float h, RGBA top, RGBA bottom) {
    int x0 = static_cast<int>(std::lround(x));
    int y0 = std::max(0, static_cast<int>(std::lround(y)));
    int x1 = static_cast<int>(std::lround(x + w));
    int y1 = std::min(this->h, static_cast<int>(std::lround(y + h)));
    float fh = std::max(1.0f, h);
    for (int yy = y0; yy < y1; ++yy) {
        float t = (static_cast<float>(yy) + 0.5f - y) / fh;
        blendSpan(x0, x1, yy, mixc(top, bottom, t));
    }
}

void Canvas::fillHGradient(float x, float y, float w, float h, RGBA left, RGBA right) {
    int x0 = std::max(0, static_cast<int>(std::lround(x)));
    int y0 = std::max(0, static_cast<int>(std::lround(y)));
    int x1 = std::min(this->w, static_cast<int>(std::lround(x + w)));
    int y1 = std::min(this->h, static_cast<int>(std::lround(y + h)));
    float fw = std::max(1.0f, w);
    for (int yy = y0; yy < y1; ++yy) {
        for (int xx = x0; xx < x1; ++xx) {
            float t = (static_cast<float>(xx) + 0.5f - x) / fw;
            blendPixel(xx, yy, mixc(left, right, t));
        }
    }
}

void Canvas::softShadow(float x, float y, float w, float h, float r, float blur, float spread, RGBA color) {
    if (gUiStyle.noShadows) return;
    if (color.a == 0 || blur <= 0.0f) return;
    r = std::clamp(r * gUiStyle.cornerScale, 0.0f, std::min(w, h) * 0.5f);
    const float pad = blur + spread + 2.0f;
    const int bx0 = std::max(0, static_cast<int>(std::floor(x - pad)));
    const int by0 = std::max(0, static_cast<int>(std::floor(y - pad)));
    const int bx1 = std::min(this->w, static_cast<int>(std::ceil(x + w + pad)));
    const int by1 = std::min(this->h, static_cast<int>(std::ceil(y + h + pad)));
    if (bx0 >= bx1 || by0 >= by1) return;

    // Cache the coverage mask (translation invariant) so repeated shadows
    // (cards, glass pills, panels) skip the SDF evaluation entirely.
    auto q = [](float v, int scale, int maxV) {
        int n = static_cast<int>(std::lround(v * static_cast<float>(scale)));
        return static_cast<uint64_t>(std::clamp(n, 0, maxV));
    };
    const uint64_t key = q(w, 2, 4095) | (q(h, 2, 4095) << 12) | (q(r, 2, 1023) << 24) |
                         (q(blur, 2, 1023) << 34) | (q(spread, 2, 1023) << 44);
    struct Mask {
        int ox = 0, oy = 0, mw = 0, mh = 0;
        std::vector<uint8_t> cov;
    };
    static std::unordered_map<uint64_t, Mask> cache;
    auto it = cache.find(key);
    if (it == cache.end()) {
        if (cache.size() >= 96) cache.clear();
        Mask m;
        m.ox = static_cast<int>(std::floor(-pad));
        m.oy = static_cast<int>(std::floor(-pad));
        const int mx1 = static_cast<int>(std::ceil(w + pad));
        const int my1 = static_cast<int>(std::ceil(h + pad));
        m.mw = std::max(0, mx1 - m.ox);
        m.mh = std::max(0, my1 - m.oy);
        m.cov.assign(static_cast<size_t>(m.mw) * static_cast<size_t>(m.mh), 0);
        const float cx = w * 0.5f;
        const float cy = h * 0.5f;
        const float hw = w * 0.5f;
        const float hh = h * 0.5f;
        for (int yy = 0; yy < m.mh; ++yy) {
            const float fy = static_cast<float>(m.oy + yy) + 0.5f;
            for (int xx = 0; xx < m.mw; ++xx) {
                const float fx = static_cast<float>(m.ox + xx) + 0.5f;
                const float d = sdRoundBox(fx, fy, cx, cy, hw, hh, r) - spread;
                if (d >= blur) continue;
                float t = 1.0f - std::max(d, 0.0f) / blur;
                float fall = t * t * (3.0f - 2.0f * t);
                if (fall <= 0.0f) continue;
                m.cov[static_cast<size_t>(yy) * static_cast<size_t>(m.mw) + static_cast<size_t>(xx)] =
                    static_cast<uint8_t>(std::clamp(fall * 255.0f + 0.5f, 0.0f, 255.0f));
            }
        }
        it = cache.emplace(key, std::move(m)).first;
    }
    const Mask &m = it->second;
    uint8_t alphaLut[256];
    for (int i = 0; i < 256; ++i) {
        alphaLut[i] = static_cast<uint8_t>((static_cast<int>(color.a) * i + 127) / 255);
    }
    const int abx0 = static_cast<int>(std::floor(x - pad));
    const int aby0 = static_cast<int>(std::floor(y - pad));
    for (int yy = by0; yy < by1; ++yy) {
        const int my = yy - aby0;
        if (my < 0 || my >= m.mh) continue;
        const uint8_t *mrow = m.cov.data() + static_cast<size_t>(my) * static_cast<size_t>(m.mw);
        for (int xx = bx0; xx < bx1; ++xx) {
            const int mx = xx - abx0;
            if (mx < 0 || mx >= m.mw) continue;
            const uint8_t cov = mrow[mx];
            if (!cov) continue;
            RGBA cc = color;
            cc.a = alphaLut[cov];
            blendPixel(xx, yy, cc);
        }
    }
}

void Canvas::drawImageCover(const Image &img, float x, float y, float w, float h, float radius, float opacity) {
    if (!img.valid() || w <= 0.0f || h <= 0.0f || opacity <= 0.0f) return;
    float scale = std::max(w / static_cast<float>(img.w), h / static_cast<float>(img.h));
    float srcW = w / scale;
    float srcH = h / scale;
    float srcX0 = (static_cast<float>(img.w) - srcW) * 0.5f;
    float srcY0 = (static_cast<float>(img.h) - srcH) * 0.5f;
    radius = std::clamp(radius * gUiStyle.cornerScale, 0.0f, std::min(w, h) * 0.5f);

    int bx0 = std::max(0, static_cast<int>(std::floor(x)));
    int by0 = std::max(0, static_cast<int>(std::floor(y)));
    int bx1 = std::min(this->w, static_cast<int>(std::ceil(x + w)));
    int by1 = std::min(this->h, static_cast<int>(std::ceil(y + h)));
    const float cx = x + w * 0.5f;
    const float cy = y + h * 0.5f;
    const float hw = w * 0.5f;
    const float hh = h * 0.5f;

    for (int yy = by0; yy < by1; ++yy) {
        float fy = static_cast<float>(yy) + 0.5f;
        float v = (fy - y) / h;
        float syf = srcY0 + v * srcH - 0.5f;
        int sy0 = static_cast<int>(std::floor(syf));
        float ty = syf - sy0;
        int sy1 = sy0 + 1;
        sy0 = std::clamp(sy0, 0, img.h - 1);
        sy1 = std::clamp(sy1, 0, img.h - 1);
        for (int xx = bx0; xx < bx1; ++xx) {
            float fx = static_cast<float>(xx) + 0.5f;
            float cov = 1.0f;
            if (radius > 0.01f) {
                float d = sdRoundBox(fx, fy, cx, cy, hw, hh, radius);
                if (d > 0.5f) continue;
                cov = std::clamp(0.5f - d, 0.0f, 1.0f);
            }
            float u = (fx - x) / w;
            float sxf = srcX0 + u * srcW - 0.5f;
            int sx0 = static_cast<int>(std::floor(sxf));
            float tx = sxf - sx0;
            int sx1 = sx0 + 1;
            sx0 = std::clamp(sx0, 0, img.w - 1);
            sx1 = std::clamp(sx1, 0, img.w - 1);
            const RGBA &p00 = img.at(sx0, sy0);
            const RGBA &p10 = img.at(sx1, sy0);
            const RGBA &p01 = img.at(sx0, sy1);
            const RGBA &p11 = img.at(sx1, sy1);
            float w00 = (1 - tx) * (1 - ty), w10 = tx * (1 - ty), w01 = (1 - tx) * ty, w11 = tx * ty;
            RGBA c;
            c.r = static_cast<uint8_t>(p00.r * w00 + p10.r * w10 + p01.r * w01 + p11.r * w11 + 0.5f);
            c.g = static_cast<uint8_t>(p00.g * w00 + p10.g * w10 + p01.g * w01 + p11.g * w11 + 0.5f);
            c.b = static_cast<uint8_t>(p00.b * w00 + p10.b * w10 + p01.b * w01 + p11.b * w11 + 0.5f);
            c.a = static_cast<uint8_t>((p00.a * w00 + p10.a * w10 + p01.a * w01 + p11.a * w11 + 0.5f) * opacity);
            // c.a is already scaled by opacity; cov applies to final alpha.
            if (cov >= 1.0f) blendPixel(xx, yy, c);
            else blendPixelCoverage(xx, yy, c, cov);
        }
    }
}

void Canvas::drawImageContain(const Image &img, float x, float y, float w, float h, float opacity) {
    if (!img.valid() || opacity <= 0.0f) return;
    float scale = std::min(w / static_cast<float>(img.w), h / static_cast<float>(img.h));
    float dw = img.w * scale, dh = img.h * scale;
    float dx = x + (w - dw) * 0.5f, dy = y + (h - dh) * 0.5f;
    // nearest/box scaling for previews
    int bx0 = std::max(0, static_cast<int>(std::floor(dx)));
    int by0 = std::max(0, static_cast<int>(std::floor(dy)));
    int bx1 = std::min(this->w, static_cast<int>(std::ceil(dx + dw)));
    int by1 = std::min(this->h, static_cast<int>(std::ceil(dy + dh)));
    for (int yy = by0; yy < by1; ++yy) {
        float v = (static_cast<float>(yy) + 0.5f - dy) / dh;
        if (v < 0.0f || v >= 1.0f) continue;
        int sy = std::clamp(static_cast<int>(v * img.h), 0, img.h - 1);
        for (int xx = bx0; xx < bx1; ++xx) {
            float u = (static_cast<float>(xx) + 0.5f - dx) / dw;
            if (u < 0.0f || u >= 1.0f) continue;
            int sx = std::clamp(static_cast<int>(u * img.w), 0, img.w - 1);
            RGBA c = img.at(sx, sy);
            c.a = static_cast<uint8_t>(c.a * opacity);
            blendPixel(xx, yy, c);
        }
    }
}

void Canvas::drawImageScaled(const Image &img, float x, float y, float w, float h, float opacity) {
    if (!img.valid() || opacity <= 0.0f || w <= 0.0f || h <= 0.0f) return;
    int bx0 = std::max(0, static_cast<int>(std::floor(x)));
    int by0 = std::max(0, static_cast<int>(std::floor(y)));
    int bx1 = std::min(this->w, static_cast<int>(std::ceil(x + w)));
    int by1 = std::min(this->h, static_cast<int>(std::ceil(y + h)));
    for (int yy = by0; yy < by1; ++yy) {
        float v = (static_cast<float>(yy) + 0.5f - y) / h * static_cast<float>(img.h) - 0.5f;
        if (v < 0.0f) v = 0.0f;
        if (v > static_cast<float>(img.h - 1)) v = static_cast<float>(img.h - 1);
        int sy0 = static_cast<int>(v);
        int sy1 = std::min(sy0 + 1, img.h - 1);
        float ty = v - static_cast<float>(sy0);
        const RGBA *row0 = img.px.data() + static_cast<size_t>(sy0) * img.w;
        const RGBA *row1 = img.px.data() + static_cast<size_t>(sy1) * img.w;
        for (int xx = bx0; xx < bx1; ++xx) {
            float u = (static_cast<float>(xx) + 0.5f - x) / w * static_cast<float>(img.w) - 0.5f;
            if (u < 0.0f) u = 0.0f;
            if (u > static_cast<float>(img.w - 1)) u = static_cast<float>(img.w - 1);
            int sx0 = static_cast<int>(u);
            int sx1 = std::min(sx0 + 1, img.w - 1);
            float tx = u - static_cast<float>(sx0);
            const RGBA &p00 = row0[sx0];
            const RGBA &p10 = row0[sx1];
            const RGBA &p01 = row1[sx0];
            const RGBA &p11 = row1[sx1];
            float w00 = (1.0f - tx) * (1.0f - ty), w10 = tx * (1.0f - ty);
            float w01 = (1.0f - tx) * ty, w11 = tx * ty;
            RGBA c;
            c.r = static_cast<uint8_t>(p00.r * w00 + p10.r * w10 + p01.r * w01 + p11.r * w11 + 0.5f);
            c.g = static_cast<uint8_t>(p00.g * w00 + p10.g * w10 + p01.g * w01 + p11.g * w11 + 0.5f);
            c.b = static_cast<uint8_t>(p00.b * w00 + p10.b * w10 + p01.b * w01 + p11.b * w11 + 0.5f);
            float a = (p00.a * w00 + p10.a * w10 + p01.a * w01 + p11.a * w11) * opacity;
            c.a = static_cast<uint8_t>(std::clamp(a + 0.5f, 0.0f, 255.0f));
            if (c.a == 255 && opacity >= 0.999f) {
                px[static_cast<size_t>(yy) * this->w + xx] = c;
            } else {
                blendPixel(xx, yy, c);
            }
        }
    }
}

void Canvas::blit(const Image &img, float x, float y, float opacity) {
    if (!img.valid() || opacity <= 0.0f) return;
    int dx = static_cast<int>(std::lround(x));
    int dy = static_cast<int>(std::lround(y));
    for (int yy = 0; yy < img.h; ++yy) {
        int ty = dy + yy;
        if (ty < 0 || ty >= h) continue;
        for (int xx = 0; xx < img.w; ++xx) {
            int tx = dx + xx;
            if (tx < 0 || tx >= w) continue;
            RGBA c = img.at(xx, yy);
            c.a = static_cast<uint8_t>(c.a * opacity);
            blendPixel(tx, ty, c);
        }
    }
}

void Canvas::blit(const Canvas &other, float x, float y, float opacity) {
    if (other.w <= 0 || other.h <= 0 || opacity <= 0.0f) return;
    const int dx = static_cast<int>(std::lround(x));
    const int dy = static_cast<int>(std::lround(y));
    const int sx0 = std::max(0, -dx);
    const int sy0 = std::max(0, -dy);
    const int sx1 = std::min(other.w, w - dx);
    const int sy1 = std::min(other.h, h - dy);
    if (sx0 >= sx1 || sy0 >= sy1) return;
    const bool fullOpacity = opacity >= 0.999f;
    for (int yy = sy0; yy < sy1; ++yy) {
        const RGBA *src = other.px.data() + static_cast<size_t>(yy) * other.w;
        RGBA *dst = px.data() + static_cast<size_t>(dy + yy) * w + dx;
        if (fullOpacity) {
            for (int xx = sx0; xx < sx1; ++xx) {
                const RGBA c = src[xx];
                if (c.a == 0) continue;
                if (c.a == 255) {
                    dst[xx] = c;
                } else {
                    blendPixel(dx + xx, dy + yy, c);
                }
            }
        } else {
            for (int xx = sx0; xx < sx1; ++xx) {
                RGBA c = src[xx];
                if (c.a == 0) continue;
                c.a = static_cast<uint8_t>(std::clamp(c.a * opacity + 0.5f, 0.0f, 255.0f));
                blendPixel(dx + xx, dy + yy, c);
            }
        }
    }
}

bool writeBMP(const Canvas &c, const std::string &path) {
    std::ofstream f(path, std::ios::binary);
    if (!f) return false;
    const int w = c.w, h = c.h;
    const int rowSize = (w * 3 + 3) & ~3;
    const uint32_t pixelBytes = static_cast<uint32_t>(rowSize) * h;
    const uint32_t fileSize = 54u + pixelBytes;
    uint8_t header[54] = {0};
    header[0] = 'B';
    header[1] = 'M';
    header[2] = static_cast<uint8_t>(fileSize);
    header[3] = static_cast<uint8_t>(fileSize >> 8);
    header[4] = static_cast<uint8_t>(fileSize >> 16);
    header[5] = static_cast<uint8_t>(fileSize >> 24);
    header[10] = 54;
    header[14] = 40;
    header[18] = static_cast<uint8_t>(w);
    header[19] = static_cast<uint8_t>(w >> 8);
    header[20] = static_cast<uint8_t>(w >> 16);
    header[21] = static_cast<uint8_t>(w >> 24);
    header[22] = static_cast<uint8_t>(h);
    header[23] = static_cast<uint8_t>(h >> 8);
    header[24] = static_cast<uint8_t>(h >> 16);
    header[25] = static_cast<uint8_t>(h >> 24);
    header[26] = 1;
    header[28] = 24;
    header[34] = static_cast<uint8_t>(pixelBytes);
    header[35] = static_cast<uint8_t>(pixelBytes >> 8);
    header[36] = static_cast<uint8_t>(pixelBytes >> 16);
    header[37] = static_cast<uint8_t>(pixelBytes >> 24);
    f.write(reinterpret_cast<const char *>(header), 54);
    std::vector<uint8_t> row(rowSize, 0);
    for (int y = h - 1; y >= 0; --y) {
        for (int x = 0; x < w; ++x) {
            const RGBA &p = c.px[static_cast<size_t>(y) * w + x];
            row[x * 3 + 0] = p.b;
            row[x * 3 + 1] = p.g;
            row[x * 3 + 2] = p.r;
        }
        f.write(reinterpret_cast<const char *>(row.data()), rowSize);
    }
    return static_cast<bool>(f);
}
