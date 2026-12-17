#pragma once

// Shared helpers for album screenshot thumbnails/wallpapers (host + Switch).

#include "gfx.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace desknx::img {
// Global decode guard shared by host and Switch backends. Images are checked
// with stbi_info_from_memory BEFORE any pixel buffer is allocated.
constexpr int kMaxImageSide = 4096;
constexpr uint64_t kMaxImagePixels = 12ull * 1024ull * 1024ull; // ~48 MiB RGBA
inline bool dimensionsAllowed(int w, int h, int maxSide = kMaxImageSide,
                              uint64_t maxPixels = kMaxImagePixels) {
    if (w <= 0 || h <= 0 || w > maxSide || h > maxSide) return false;
    return static_cast<uint64_t>(w) * static_cast<uint64_t>(h) <= maxPixels;
}
} // namespace desknx::img

// Resize RGBA pixels (sw x sh) down to at most maxWidth keeping aspect ratio.
// Uses a box filter when downscaling (sharp, no aliasing) and bilinear when upscaling.
inline bool resizeRgbaToWidth(const unsigned char *src, int sw, int sh, int maxWidth, Image &out) {
    if (!src || sw <= 0 || sh <= 0) return false;
    maxWidth = std::clamp(maxWidth, 16, 2048);
    int dw = sw, dh = sh;
    if (sw > maxWidth) {
        dw = maxWidth;
        dh = std::max(1, static_cast<int>(std::lround(static_cast<double>(sh) * static_cast<double>(maxWidth) /
                                                      static_cast<double>(sw))));
    }
    out.reset(dw, dh);
    if (!out.valid()) return false;
    if (dw == sw && dh == sh) {
        std::memcpy(out.px.data(), src, static_cast<size_t>(sw) * static_cast<size_t>(sh) * 4u);
        return true;
    }
    if (dw <= sw && dh <= sh) {
        // Box filter.
        for (int y = 0; y < dh; ++y) {
            const int sy0 = y * sh / dh;
            const int sy1 = std::max(sy0 + 1, (y + 1) * sh / dh);
            for (int x = 0; x < dw; ++x) {
                const int sx0 = x * sw / dw;
                const int sx1 = std::max(sx0 + 1, (x + 1) * sw / dw);
                uint32_t sr = 0, sg = 0, sb = 0, sa = 0, n = 0;
                for (int yy = sy0; yy < sy1; ++yy) {
                    const unsigned char *row = src + (static_cast<size_t>(yy) * static_cast<size_t>(sw)) * 4u;
                    for (int xx = sx0; xx < sx1; ++xx) {
                        const unsigned char *p = row + static_cast<size_t>(xx) * 4u;
                        sr += p[0];
                        sg += p[1];
                        sb += p[2];
                        sa += p[3];
                        ++n;
                    }
                }
                RGBA &d = out.px[static_cast<size_t>(y) * static_cast<size_t>(dw) + static_cast<size_t>(x)];
                d.r = static_cast<uint8_t>(sr / std::max(1u, n));
                d.g = static_cast<uint8_t>(sg / std::max(1u, n));
                d.b = static_cast<uint8_t>(sb / std::max(1u, n));
                d.a = static_cast<uint8_t>(sa / std::max(1u, n));
            }
        }
        return true;
    }
    // Bilinear (only used when asked to enlarge, e.g. tiny placeholder sources).
    for (int y = 0; y < dh; ++y) {
        const float fy = (static_cast<float>(y) + 0.5f) * static_cast<float>(sh) / static_cast<float>(dh) - 0.5f;
        const int y0 = std::clamp(static_cast<int>(std::floor(fy)), 0, sh - 1);
        const int y1 = std::clamp(y0 + 1, 0, sh - 1);
        const float ty = std::clamp(fy - static_cast<float>(y0), 0.0f, 1.0f);
        for (int x = 0; x < dw; ++x) {
            const float fx = (static_cast<float>(x) + 0.5f) * static_cast<float>(sw) / static_cast<float>(dw) - 0.5f;
            const int x0 = std::clamp(static_cast<int>(std::floor(fx)), 0, sw - 1);
            const int x1 = std::clamp(x0 + 1, 0, sw - 1);
            const float tx = std::clamp(fx - static_cast<float>(x0), 0.0f, 1.0f);
            const unsigned char *p00 = src + (static_cast<size_t>(y0) * static_cast<size_t>(sw) + static_cast<size_t>(x0)) * 4u;
            const unsigned char *p01 = src + (static_cast<size_t>(y0) * static_cast<size_t>(sw) + static_cast<size_t>(x1)) * 4u;
            const unsigned char *p10 = src + (static_cast<size_t>(y1) * static_cast<size_t>(sw) + static_cast<size_t>(x0)) * 4u;
            const unsigned char *p11 = src + (static_cast<size_t>(y1) * static_cast<size_t>(sw) + static_cast<size_t>(x1)) * 4u;
            RGBA &d = out.px[static_cast<size_t>(y) * static_cast<size_t>(dw) + static_cast<size_t>(x)];
            uint8_t *dp = &d.r;
            for (int c = 0; c < 4; ++c) {
                const float a = p00[c] * (1.0f - tx) + p01[c] * tx;
                const float b = p10[c] * (1.0f - tx) + p11[c] * tx;
                dp[c] = static_cast<uint8_t>(std::clamp(a * (1.0f - ty) + b * ty + 0.5f, 0.0f, 255.0f));
            }
        }
    }
    return true;
}

inline bool hasImageExtNoCase(const std::string &name) {
    auto ends = [&](const char *suffix) {
        const size_t n = std::strlen(suffix);
        if (name.size() < n) return false;
        for (size_t i = 0; i < n; ++i) {
            char c = name[name.size() - n + i];
            if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
            if (c != suffix[i]) return false;
        }
        return true;
    };
    return ends(".jpg") || ends(".jpeg") || ends(".png");
}

inline std::string baseNameNoExt(const std::string &path) {
    const size_t slash = path.find_last_of('/');
    std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
    const size_t dot = name.find_last_of('.');
    if (dot != std::string::npos) name = name.substr(0, dot);
    return name;
}
