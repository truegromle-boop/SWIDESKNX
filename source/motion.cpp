#include "app.h"
#include "ui_draw.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#if defined(__SWITCH__)
#include <arm_neon.h>
#endif

float App::motionDuration(float base) const {
    if (!config_.animations) return 0.0f;
    return config_.reduceMotion ? base * 0.85f : base;
}

float App::focusPhase() const {
    if (!config_.animations) return 1.0f;
    return ui::easeOutCubic(ui::clamp01(focusAnim_));
}

void App::bumpFocus() {
    // Multi-frame focus scaling is only worth it on screens with cheap redraws
    // (desktop uses the cached scene; library uses the cached grid). On Settings
    // and modal overlays each frame repaints the whole panel, so the focus
    // highlight appears immediately instead of dropping animation frames.
    // Reduced Motion also shows focus/highlight changes immediately, without
    // scaling; transitions still use a short gentle crossfade.
    // IMPORTANT: when no animation is started focusAnim_ must be 1.0f, otherwise
    // focusPhase() stays at 0 and all focus highlights (including the selected
    // desktop card after closing an overlay) become invisible.
    const bool cheapRedraw = screen_ == Screen::Desktop || screen_ == Screen::Library;
    const bool animate = config_.animations && !config_.reduceMotion && cheapRedraw && overlay_ == Overlay::None;
    focusAnim_ = animate ? 0.0f : 1.0f;
    focusAnimActive_ = animate;
}

void App::updateParallax(float dt) {
    // "Live wallpaper" combines the decorative wallpaper glows/waves with a
    // subtle tilt parallax driven by the console accelerometer. Reduced Motion,
    // animations off, or the toggle off keep the background static.
    // Reduced Motion keeps a gentler parallax (smaller amplitude, slower
    // smoothing) instead of removing it completely; the live-wallpaper toggle
    // or Animations off disables it.
    const bool enabled = config_.wallpaperEffects && config_.animations;
    float targetX = 0.0f, targetY = 0.0f;
    MotionSample sample;
    const bool got = enabled && platform_.readMotion(sample) && sample.valid;
    if (got) {
        const float len = std::sqrt(sample.ax * sample.ax + sample.ay * sample.ay + sample.az * sample.az);
        if (len > 0.35f && len < 2.8f) {
            const float ax = sample.ax / len, ay = sample.ay / len, az = sample.az / len;
            if (!gyroBaseValid_) {
                gyroBaseX_ = ax;
                gyroBaseY_ = ay;
                gyroBaseZ_ = az;
                gyroBaseValid_ = true;
            } else {
                // Slowly forget the boot posture so long posture changes recenter.
                const float adapt = std::min(1.0f, dt * 0.025f);
                gyroBaseX_ += (ax - gyroBaseX_) * adapt;
                gyroBaseY_ += (ay - gyroBaseY_) * adapt;
                gyroBaseZ_ += (az - gyroBaseZ_) * adapt;
                const float bl = std::sqrt(gyroBaseX_ * gyroBaseX_ + gyroBaseY_ * gyroBaseY_ + gyroBaseZ_ * gyroBaseZ_);
                if (bl > 0.1f) {
                    gyroBaseX_ /= bl;
                    gyroBaseY_ /= bl;
                    gyroBaseZ_ /= bl;
                }
            }
            // For a handheld console X is left/right and Z is toward/away from
            // the player; deltas against the calibrated posture become tilt.
            auto deadzone = [](float v) {
                const float a = std::fabs(v);
                if (a <= 0.03f) return 0.0f;
                const float n = std::min(1.0f, (a - 0.03f) / 0.72f);
                return v < 0.0f ? -n : n;
            };
            targetX = deadzone(-(ax - gyroBaseX_) * 4.0f);
            targetY = deadzone(-(az - gyroBaseZ_) * 3.2f);
            gyroInvalidTime_ = 0.0f;
        } else {
            gyroInvalidTime_ += dt;
        }
    } else if (enabled) {
        gyroInvalidTime_ += dt;
    }
    if (gyroInvalidTime_ > 1.5f) gyroBaseValid_ = false;
    if (!enabled) {
        gyroBaseValid_ = false;
        gyroInvalidTime_ = 0.0f;
        targetX = targetY = 0.0f;
    }
    // Instant snap when motion is disabled/animations are off; otherwise a
    // gentle low-pass so the background never feels twitchy.
    const bool snap = !config_.animations || !config_.wallpaperEffects;
    const float k = snap ? 1.0f : (1.0f - std::exp(-dt * (config_.reduceMotion ? 5.0f : 8.0f)));
    gyroSmoothX_ += (targetX - gyroSmoothX_) * k;
    gyroSmoothY_ += (targetY - gyroSmoothY_) * k;
    const float ampScale = config_.reduceMotion ? 0.85f : 1.0f;
    const float nx = std::clamp(gyroSmoothX_, -1.0f, 1.0f) * ui_layout::kParallaxMaxX * ampScale;
    const float ny = std::clamp(gyroSmoothY_, -1.0f, 1.0f) * ui_layout::kParallaxMaxY * ampScale;
    parallaxAnimating_ = std::fabs(nx - parallaxX_) > 0.20f || std::fabs(ny - parallaxY_) > 0.20f;
    // The cached background is sampled with integer offsets; only request a
    // redraw when a rounded pixel offset actually changes.
    if (std::lround(nx) != std::lround(parallaxX_) || std::lround(ny) != std::lround(parallaxY_)) dirty_ = true;
    parallaxX_ = nx;
    parallaxY_ = ny;
}

void App::copyCanvasBuffer(Canvas &dst, const Canvas &src) {
    if (src.w <= 0 || src.h <= 0 || src.px.empty()) return;
    if (dst.w != src.w || dst.h != src.h || dst.px.size() != src.px.size()) dst.resize(src.w, src.h);
    std::memcpy(dst.px.data(), src.px.data(), src.px.size() * sizeof(RGBA));
}

bool App::detectStateChanges() {
    const int curOverlay = static_cast<int>(overlay_);
    const int curScreen = static_cast<int>(screen_);
    const int curDesktop = config_.activeDesktop;
    std::string curWallpaper;
    if (!config_.desktops.empty()) {
        const int di = std::clamp(curDesktop, 0, static_cast<int>(config_.desktops.size()) - 1);
        curWallpaper = config_.desktops[static_cast<size_t>(di)].wallpaper;
    }
    if (viewScreen_ < 0) {
        viewScreen_ = curScreen;
        viewOverlay_ = curOverlay;
        viewDesktop_ = curDesktop;
        viewTheme_ = config_.theme;
        viewWallpaper_ = curWallpaper;
        viewAccent_ = config_.accent;
        viewEffects_ = config_.wallpaperEffects;
        return false;
    }
    const bool changed = viewScreen_ != curScreen || viewOverlay_ != curOverlay || viewDesktop_ != curDesktop ||
                         viewTheme_ != config_.theme || viewWallpaper_ != curWallpaper ||
                         viewAccent_ != config_.accent || viewEffects_ != config_.wallpaperEffects;
    if (!changed) return false;

    TransitionKind kind = TransitionKind::Fade;
    int dir = 1;
    float base = 0.15f;
    const bool desktopOnly = viewScreen_ == curScreen && viewOverlay_ == curOverlay && viewDesktop_ != curDesktop;
    if (viewScreen_ != curScreen) {
        // Desktop (0) -> Library (1) -> Settings (2): slide in navigation direction.
        kind = TransitionKind::Slide;
        dir = (curScreen >= viewScreen_) ? 1 : -1;
        base = 0.18f;
    } else if (viewOverlay_ != curOverlay) {
        kind = TransitionKind::Fade;
        base = 0.12f;
    } else if (desktopOnly) {
        // Desktop paging: tiles glide across (full incoming slide with a
        // 35% outgoing parallax in normal mode; short glide + dissolve in
        // Reduced Motion so paging still reads as "tiles moving", not a fade).
        kind = TransitionKind::Slide;
        dir = pendingSlideDir_ >= 0 ? 1 : -1;
        base = 0.24f;
    } else {
        // Theme, accent, effects or wallpaper changed.
        kind = TransitionKind::Fade;
        base = 0.16f;
    }
    pendingSlideDir_ = 1;
    if (config_.reduceMotion) {
        if (desktopOnly) {
            kind = TransitionKind::SlideFade;
            base = 0.24f;
        } else if (kind != TransitionKind::Fade) {
            kind = TransitionKind::Fade;
            base = 0.13f;
        }
        // Overlay (0.12) and theme/wallpaper (0.16) fades keep their bases;
        // motionDuration trims them further for Reduced Motion.
    }
    pendingTransKind_ = kind;
    pendingTransDir_ = dir;
    pendingTransDur_ = motionDuration(base);
    viewScreen_ = curScreen;
    viewOverlay_ = curOverlay;
    viewDesktop_ = curDesktop;
    viewTheme_ = config_.theme;
    viewWallpaper_ = curWallpaper;
    viewAccent_ = config_.accent;
    viewEffects_ = config_.wallpaperEffects;
    return true;
}

namespace {

void fadeComposite(RGBA *dst, const RGBA *a, const RGBA *b, size_t bytes, int ti) {
    const RGBA *oldPx = a;
    const RGBA *newPx = b;
#if defined(__SWITCH__)
    uint8_t *d8 = reinterpret_cast<uint8_t *>(dst);
    const uint8_t *o8 = reinterpret_cast<const uint8_t *>(oldPx);
    const uint8_t *n8 = reinterpret_cast<const uint8_t *>(newPx);
    const uint16_t wt = static_cast<uint16_t>(ti);
    const uint16_t wo = static_cast<uint16_t>(256 - ti);
    size_t i = 0;
    for (; i + 16 <= bytes; i += 16) {
        uint8x16_t vo = vld1q_u8(o8 + i);
        uint8x16_t vn = vld1q_u8(n8 + i);
        uint16x8_t lo = vaddq_u16(vmulq_n_u16(vmovl_u8(vget_low_u8(vo)), wo),
                                  vmulq_n_u16(vmovl_u8(vget_low_u8(vn)), wt));
        uint16x8_t hi = vaddq_u16(vmulq_n_u16(vmovl_u8(vget_high_u8(vo)), wo),
                                  vmulq_n_u16(vmovl_u8(vget_high_u8(vn)), wt));
        lo = vrshrq_n_u16(lo, 8);
        hi = vrshrq_n_u16(hi, 8);
        vst1q_u8(d8 + i, vcombine_u8(vmovn_u16(lo), vmovn_u16(hi)));
    }
    for (; i + 8 <= bytes; i += 8) {
        uint8x8_t vo = vld1_u8(o8 + i);
        uint8x8_t vn = vld1_u8(n8 + i);
        uint16x8_t r = vaddq_u16(vmulq_n_u16(vmovl_u8(vo), wo), vmulq_n_u16(vmovl_u8(vn), wt));
        vst1_u8(d8 + i, vmovn_u16(vrshrq_n_u16(r, 8)));
    }
    const int oi = 256 - ti;
    for (; i < bytes; ++i) {
        d8[i] = static_cast<uint8_t>((static_cast<int>(o8[i]) * oi + static_cast<int>(n8[i]) * ti) >> 8);
    }
#else
    const int oi = 256 - ti;
    const size_t n = bytes / 4;
    for (size_t i = 0; i < n; ++i) {
        const RGBA o = oldPx[i];
        const RGBA nx = newPx[i];
        dst[i] = RGBA{
            static_cast<uint8_t>((static_cast<int>(o.r) * oi + static_cast<int>(nx.r) * ti) >> 8),
            static_cast<uint8_t>((static_cast<int>(o.g) * oi + static_cast<int>(nx.g) * ti) >> 8),
            static_cast<uint8_t>((static_cast<int>(o.b) * oi + static_cast<int>(nx.b) * ti) >> 8),
            static_cast<uint8_t>((static_cast<int>(o.a) * oi + static_cast<int>(nx.a) * ti) >> 8),
        };
    }
#endif
}

// Static chrome stays in place while only the content strip slides: the top bar
// (profile, desktop pill, quick buttons, clock, battery) and the bottom dock /
// key hints come from the new frame, while only the desktop/library content
// area moves horizontally. The band starts right below the top bar (64) and
// ends at the dock (636), so the Switch theme's selected-title line (y 67..82)
// and the focus glow edges travel together with the tiles. A short bottom
// feather hides the seam between the old strip and the new dock on desktops
// with different wallpapers.
constexpr int kPageTop = 64;
constexpr int kPageBottom = 636;
constexpr int kPageFeather = 12;
constexpr int kSeamShadow = 18;
constexpr float kPageParallax = 0.35f;
constexpr float kRmTravel = 0.25f;
constexpr float kRmFadeStart = 0.15f;
constexpr int kRmEdgeSoft = 48;

inline void darkenRgb(RGBA &p, float k) {
    p.r = static_cast<uint8_t>(std::clamp(p.r * k, 0.0f, 255.0f));
    p.g = static_cast<uint8_t>(std::clamp(p.g * k, 0.0f, 255.0f));
    p.b = static_cast<uint8_t>(std::clamp(p.b * k, 0.0f, 255.0f));
}

inline RGBA mixNewOld(RGBA n, RGBA o, int wOld256) {
    const int wNew = 256 - wOld256;
    return RGBA{
        static_cast<uint8_t>((static_cast<int>(n.r) * wNew + static_cast<int>(o.r) * wOld256) >> 8),
        static_cast<uint8_t>((static_cast<int>(n.g) * wNew + static_cast<int>(o.g) * wOld256) >> 8),
        static_cast<uint8_t>((static_cast<int>(n.b) * wNew + static_cast<int>(o.b) * wOld256) >> 8),
        static_cast<uint8_t>((static_cast<int>(n.a) * wNew + static_cast<int>(o.a) * wOld256) >> 8),
    };
}

inline void applyPageFeather(RGBA *dRow, const RGBA *nRow, int w, int y) {
    const int featherStart = kPageBottom - kPageFeather;
    if (y < featherStart || y >= kPageBottom) return;
    const int i = y - featherStart + 1; // 1..kPageFeather
    const int oldW = static_cast<int>(
        (static_cast<float>(kPageFeather + 1 - i) / static_cast<float>(kPageFeather + 1)) * 256.0f + 0.5f);
    if (oldW <= 0) return;
    for (int x = 0; x < w; ++x) dRow[x] = mixNewOld(nRow[x], dRow[x], oldW);
}

void slideComposite(RGBA *dstPx, const RGBA *oldPx, const RGBA *newPx, int w, int h, float p, int dir,
                    bool flatSeam) {
    const size_t n = static_cast<size_t>(w) * static_cast<size_t>(h);
    if (p >= 0.9995f) {
        std::memcpy(dstPx, newPx, n * sizeof(RGBA));
        return;
    }
    // Chrome (top bar, dock, hints) is always the current/new frame.
    std::memcpy(dstPx, newPx, n * sizeof(RGBA));
    const float pc = std::clamp(p, 0.0f, 1.0f);
    const int aIn = std::clamp(static_cast<int>(std::lround(pc * static_cast<float>(w))), 0, w);
    const int aOut = std::clamp(static_cast<int>(std::lround(pc * static_cast<float>(w) * kPageParallax)), 0, aIn);
    const int y0 = std::max(0, kPageTop);
    const int y1 = std::min(h, kPageBottom);
    if (aIn >= w) return;
    const size_t rowBytes = static_cast<size_t>(w) * sizeof(RGBA);
    const int seam = w - aIn; // width of the visible outgoing layer
    for (int y = y0; y < y1; ++y) {
        const RGBA *oRow = oldPx + static_cast<size_t>(y) * static_cast<size_t>(w);
        const RGBA *nRow = newPx + static_cast<size_t>(y) * static_cast<size_t>(w);
        RGBA *dRow = dstPx + static_cast<size_t>(y) * static_cast<size_t>(w);
        if (aIn <= 0) {
            // Transition just started: content is still the old frame, chrome
            // is already the new frame. No seam inside the band.
            std::memcpy(dRow, oRow, rowBytes);
            continue;
        }
        if (dir >= 0) {
            // Forward: incoming layer enters from the right; outgoing slides
            // left by 35% of the incoming travel (parallax).
            if (seam > 0) std::memcpy(dRow, oRow + aOut, static_cast<size_t>(seam) * sizeof(RGBA));
            if (aIn > 0) std::memcpy(dRow + seam, nRow, static_cast<size_t>(aIn) * sizeof(RGBA));
            if (seam > 0 && aIn > 0 && aIn < w) {
                if (flatSeam) {
                    for (int x = std::max(0, seam - 2); x < seam; ++x) darkenRgb(dRow[x], 0.72f);
                } else {
                    const int sh = std::min(kSeamShadow, seam);
                    for (int i = 0; i < sh; ++i) {
                        const int x = seam - 1 - i;
                        const float d = static_cast<float>(i) / static_cast<float>(kSeamShadow);
                        darkenRgb(dRow[x], 1.0f - 0.26f * (1.0f - d) * (1.0f - d));
                    }
                }
            }
        } else {
            // Backward: incoming enters from the left; outgoing slides right
            // by the same parallax amount.
            if (aIn > 0) std::memcpy(dRow, nRow + (w - aIn), static_cast<size_t>(aIn) * sizeof(RGBA));
            if (seam > 0) std::memcpy(dRow + aIn, oRow + (aIn - aOut), static_cast<size_t>(seam) * sizeof(RGBA));
            if (seam > 0 && aIn > 0 && aIn < w) {
                // Backward split is at x = aIn (new layer on the left, old
                // layer on the right); shade the old side just right of it.
                const int boundary = aIn;
                if (flatSeam) {
                    for (int x = boundary; x < std::min(w, boundary + 2); ++x) darkenRgb(dRow[x], 0.72f);
                } else {
                    const int sh = std::min(kSeamShadow, w - boundary);
                    for (int i = 0; i < sh; ++i) {
                        const int x = boundary + i;
                        const float d = static_cast<float>(i) / static_cast<float>(kSeamShadow);
                        darkenRgb(dRow[x], 1.0f - 0.26f * (1.0f - d) * (1.0f - d));
                    }
                }
            }
        }
        applyPageFeather(dRow, nRow, w, y);
    }
}

// Reduced Motion desktop paging: the outgoing desktop glides a short distance
// (25% of the width) and dissolves behind the incoming desktop, which fades in
// on the spot. This keeps the "tiles move" cue without a full-screen sweep.
void slideFadeComposite(RGBA *dstPx, const RGBA *oldPx, const RGBA *newPx, int w, int h, float p, int dir) {
    const size_t n = static_cast<size_t>(w) * static_cast<size_t>(h);
    std::memcpy(dstPx, newPx, n * sizeof(RGBA));
    if (p >= 0.9995f) return;
    const float pc = std::clamp(p, 0.0f, 1.0f);
    const int s = std::clamp(static_cast<int>(std::lround(pc * kRmTravel * static_cast<float>(w))), 0, w);
    const float dissolve = ui::smooth01(std::clamp((pc - kRmFadeStart) / (1.0f - kRmFadeStart), 0.0f, 1.0f));
    const float keep = 1.0f - dissolve;
    const int keep256 = std::clamp(static_cast<int>(std::lround(keep * 256.0f)), 0, 256);
    if (keep256 <= 0) return;
    const int R = std::min(kRmEdgeSoft, s);
    const int tiNew = 256 - keep256;
    const int y0 = std::max(0, kPageTop);
    const int y1 = std::min(h, kPageBottom);
    for (int y = y0; y < y1; ++y) {
        const RGBA *oRow = oldPx + static_cast<size_t>(y) * static_cast<size_t>(w);
        const RGBA *nRow = newPx + static_cast<size_t>(y) * static_cast<size_t>(w);
        RGBA *dRow = dstPx + static_cast<size_t>(y) * static_cast<size_t>(w);
        const int cover = w - s;
        if (cover <= 0) continue;
        if (dir >= 0) {
            // Old layer shifted left by s: dst[x] = old[x + s], x in [0, w-s).
            const int softStart = (R > 0) ? std::max(0, cover - R) : cover;
            const int interiorLen = softStart;
            if (interiorLen > 0) {
                if (tiNew <= 0) std::memcpy(dRow, oRow + s, static_cast<size_t>(interiorLen) * sizeof(RGBA));
                else if (tiNew < 256)
                    fadeComposite(dRow, oRow + s, dRow, static_cast<size_t>(interiorLen) * sizeof(RGBA), tiNew);
            }
            if (R > 0) {
                for (int x = softStart; x < cover; ++x) {
                    const float e = ui::smooth01(static_cast<float>(cover - 1 - x) / static_cast<float>(R));
                    const int wOld = std::clamp(static_cast<int>(std::lround(keep * e * 256.0f)), 0, 256);
                    if (wOld <= 0) continue;
                    if (wOld >= 256) dRow[x] = oRow[x + s];
                    else dRow[x] = mixNewOld(dRow[x], oRow[x + s], wOld);
                }
            }
        } else {
            // Old layer shifted right by s: dst[x] = old[x - s], x in [s, w).
            const int softLen = std::min(R, cover);
            const int softEnd = s + softLen;
            const int interiorStart = softEnd;
            const int interiorLen = w - interiorStart;
            if (softLen > 0) {
                for (int x = s; x < softEnd; ++x) {
                    const float e = ui::smooth01(static_cast<float>(x - s) / static_cast<float>(R));
                    const int wOld = std::clamp(static_cast<int>(std::lround(keep * e * 256.0f)), 0, 256);
                    if (wOld <= 0) continue;
                    if (wOld >= 256) dRow[x] = oRow[x - s];
                    else dRow[x] = mixNewOld(dRow[x], oRow[x - s], wOld);
                }
            }
            if (interiorLen > 0) {
                const RGBA *oStart = oRow + (interiorStart - s);
                RGBA *dStart = dRow + interiorStart;
                if (tiNew <= 0) std::memcpy(dStart, oStart, static_cast<size_t>(interiorLen) * sizeof(RGBA));
                else if (tiNew < 256)
                    fadeComposite(dStart, oStart, dStart, static_cast<size_t>(interiorLen) * sizeof(RGBA), tiNew);
            }
        }
        applyPageFeather(dRow, nRow, w, y);
    }
}

} // namespace

void App::compositeTransition(Canvas &canvas, float t) {
    if (!transActive_) return;
    if (transOld_.w != canvas.w || transOld_.h != canvas.h || transNew_.w != canvas.w || transNew_.h != canvas.h ||
        transOld_.px.size() != canvas.px.size() || transNew_.px.size() != canvas.px.size()) {
        transActive_ = false;
        return;
    }
    const float clamped = std::clamp(t, 0.0f, 1.0f);
    if (transKind_ == TransitionKind::Slide) {
        slideComposite(canvas.px.data(), transOld_.px.data(), transNew_.px.data(), canvas.w, canvas.h,
                       ui::easeOutCubic(clamped), transDir_, pal_.chrome == ThemeChrome::Win98);
        return;
    }
    if (transKind_ == TransitionKind::SlideFade) {
        slideFadeComposite(canvas.px.data(), transOld_.px.data(), transNew_.px.data(), canvas.w, canvas.h,
                           ui::smooth01(clamped), transDir_);
        return;
    }
    const float p = ui::smooth01(clamped);
    const int ti = static_cast<int>(p * 256.0f + 0.5f);
    if (ti <= 0) {
        std::memcpy(canvas.px.data(), transOld_.px.data(), canvas.px.size() * sizeof(RGBA));
        return;
    }
    if (ti >= 256) {
        std::memcpy(canvas.px.data(), transNew_.px.data(), canvas.px.size() * sizeof(RGBA));
        return;
    }
    fadeComposite(canvas.px.data(), transOld_.px.data(), transNew_.px.data(), canvas.px.size() * sizeof(RGBA), ti);
}

// Lock-screen exit: the old lock frame lifts up (44 px, normal mode only) and
// dissolves over the already rendered destination screen. Rows are blended via
// the same NEON-friendly fadeComposite used by crossfades.
void App::compositeLockExit(Canvas &canvas) {
    if (!lockExitActive_ || !lockExitBaseValid_) return;
    if (lockExitFrom_.w != canvas.w || lockExitFrom_.h != canvas.h || lockExitTo_.w != canvas.w ||
        lockExitTo_.h != canvas.h || lockExitFrom_.px.size() != canvas.px.size() ||
        lockExitTo_.px.size() != canvas.px.size()) {
        lockExitActive_ = false;
        lockExitBaseValid_ = false;
        lockExitT_ = 0.0f;
        dirty_ = true;
        return;
    }
    const float t = std::clamp(lockExitT_, 0.0f, 1.0f);
    const float p = ui::easeOutCubic(t);
    int lift = config_.reduceMotion ? 0 : static_cast<int>(std::lround(44.0f * p));
    const float alpha = 1.0f - ui::smooth01(t);
    const int tiNew = std::clamp(static_cast<int>(std::lround((1.0f - alpha) * 256.0f)), 0, 256);
    const size_t totalBytes = canvas.px.size() * sizeof(RGBA);
    if (tiNew >= 256) {
        std::memcpy(canvas.px.data(), lockExitTo_.px.data(), totalBytes);
        return;
    }
    if (tiNew <= 0 && lift <= 0) {
        std::memcpy(canvas.px.data(), lockExitFrom_.px.data(), totalBytes);
        return;
    }
    if (lift <= 0) {
        fadeComposite(canvas.px.data(), lockExitFrom_.px.data(), lockExitTo_.px.data(), totalBytes, tiNew);
        return;
    }
    const int w = canvas.w, h = canvas.h;
    lift = std::min(lift, h);
    const size_t rowBytes = static_cast<size_t>(w) * sizeof(RGBA);
    for (int y = 0; y < h; ++y) {
        RGBA *dRow = canvas.px.data() + static_cast<size_t>(y) * static_cast<size_t>(w);
        const RGBA *bRow = lockExitTo_.px.data() + static_cast<size_t>(y) * static_cast<size_t>(w);
        const int srcY = y + lift;
        if (srcY >= h) {
            std::memcpy(dRow, bRow, rowBytes);
        } else {
            const RGBA *lRow = lockExitFrom_.px.data() + static_cast<size_t>(srcY) * static_cast<size_t>(w);
            fadeComposite(dRow, lRow, bRow, rowBytes, tiNew);
        }
    }
}

void App::updateCardMorphs(float dt) {
    if (!config_.animations) {
        if (!cardMorphs_.empty()) {
            cardMorphs_.clear();
            dirty_ = true;
        }
        return;
    }
    if (cardMorphs_.empty()) return;
    const float dur = std::max(0.02f, motionDuration(0.16f));
    for (auto it = cardMorphs_.begin(); it != cardMorphs_.end();) {
        it->second.t += dt / dur;
        if (it->second.t >= 1.0f) it = cardMorphs_.erase(it);
        else ++it;
    }
    dirty_ = true;
}

void App::trackCardGeometry() {
    if (screen_ != Screen::Desktop || config_.desktops.empty()) {
        if (!seenCardRects_.empty() || !cardMorphs_.empty()) {
            seenCardRects_.clear();
            cardMorphs_.clear();
        }
        seenCardDesktop_ = -1;
        return;
    }
    const int di = std::clamp(config_.activeDesktop, 0, static_cast<int>(config_.desktops.size()) - 1);
    if (seenCardDesktop_ != di) {
        seenCardRects_.clear();
        cardMorphs_.clear();
        seenCardDesktop_ = di;
    }
    const Desktop &d = config_.desktops[static_cast<size_t>(di)];
    std::unordered_map<std::string, RectF> current;
    current.reserve(d.cards.size());
    bool started = false;
    for (const Card &card : d.cards) {
        const RectF target = cardScreenRect(card);
        current[card.itemId] = target;
        auto old = seenCardRects_.find(card.itemId);
        if (old == seenCardRects_.end()) {
            if (config_.animations && !config_.reduceMotion && seenCardDesktop_ == di && !seenCardRects_.empty()) {
                float sx = target.w * 0.05f, sy = target.h * 0.05f;
                cardMorphs_[card.itemId] = CardMorph{
                    RectF{target.x + sx, target.y + sy, target.w - sx * 2.0f, target.h - sy * 2.0f}, 0.0f};
                started = true;
            }
            continue;
        }
        const RectF &prev = old->second;
        if (std::fabs(prev.x - target.x) > 0.5f || std::fabs(prev.y - target.y) > 0.5f ||
            std::fabs(prev.w - target.w) > 0.5f || std::fabs(prev.h - target.h) > 0.5f) {
            if (config_.animations && !config_.reduceMotion) {
                cardMorphs_[card.itemId] = CardMorph{prev, 0.0f};
                started = true;
            }
        }
    }
    for (auto it = cardMorphs_.begin(); it != cardMorphs_.end();) {
        if (current.find(it->first) == current.end()) it = cardMorphs_.erase(it);
        else ++it;
    }
    seenCardRects_ = std::move(current);
    if (started) dirty_ = true;
}

RectF App::morphRectFor(const std::string &itemId, const RectF &target) const {
    if (!config_.animations) return target;
    auto it = cardMorphs_.find(itemId);
    if (it == cardMorphs_.end()) return target;
    const float t = ui::easeOutCubic(ui::clamp01(it->second.t));
    const RectF &f = it->second.from;
    return RectF{
        f.x + (target.x - f.x) * t,
        f.y + (target.y - f.y) * t,
        f.w + (target.w - f.w) * t,
        f.h + (target.h - f.h) * t,
    };
}

bool App::cardMorphing(const std::string &itemId) const {
    return config_.animations && cardMorphs_.find(itemId) != cardMorphs_.end();
}
