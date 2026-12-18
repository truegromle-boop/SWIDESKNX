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
        kind = TransitionKind::Slide;
        dir = pendingSlideDir_ >= 0 ? 1 : -1;
        base = 0.20f;
    } else {
        // Theme, accent, effects or wallpaper changed.
        kind = TransitionKind::Fade;
        base = 0.16f;
    }
    pendingSlideDir_ = 1;
    if (config_.reduceMotion) {
        // Reduced Motion keeps a gentle crossfade for every state change
        // without sliding/large movement. Desktop paging (swipes and L/R)
        // gets a slightly longer fade so the change is still clearly visible
        // instead of feeling instant; "Animations off" still switches instantly.
        kind = TransitionKind::Fade;
        base = desktopOnly ? 0.24f : 0.13f;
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
// area moves horizontally.
constexpr int kSlideContentTop = 84;
constexpr int kSlideContentBottom = 630;

void slideComposite(RGBA *dstPx, const RGBA *oldPx, const RGBA *newPx, int w, int h, float p, int dir) {
    const size_t n = static_cast<size_t>(w) * static_cast<size_t>(h);
    if (p >= 0.9995f) {
        std::memcpy(dstPx, newPx, n * sizeof(RGBA));
        return;
    }
    // Chrome (top bar, dock, hints) is always the current/new frame.
    std::memcpy(dstPx, newPx, n * sizeof(RGBA));
    int offset = static_cast<int>(std::lround(std::clamp(p, 0.0f, 1.0f) * static_cast<float>(w)));
    offset = std::clamp(offset, 0, w);
    const int y0 = std::max(0, kSlideContentTop);
    const int y1 = std::min(h, kSlideContentBottom);
    if (offset >= w) return;
    const size_t rowBytes = static_cast<size_t>(w) * sizeof(RGBA);
    const size_t oldBytes = static_cast<size_t>(w - offset) * sizeof(RGBA);
    const size_t newBytes = static_cast<size_t>(offset) * sizeof(RGBA);
    for (int y = y0; y < y1; ++y) {
        const RGBA *oRow = oldPx + static_cast<size_t>(y) * static_cast<size_t>(w);
        const RGBA *nRow = newPx + static_cast<size_t>(y) * static_cast<size_t>(w);
        RGBA *dRow = dstPx + static_cast<size_t>(y) * static_cast<size_t>(w);
        if (offset == 0) {
            std::memcpy(dRow, oRow, rowBytes);
            continue;
        }
        if (dir >= 0) {
            // Forward: old content exits left, new content enters from the right.
            if (oldBytes > 0) std::memcpy(dRow, oRow + offset, oldBytes);
            if (newBytes > 0) std::memcpy(reinterpret_cast<uint8_t *>(dRow) + oldBytes, nRow, newBytes);
        } else {
            // Backward: old content exits right, new content enters from the left.
            if (newBytes > 0) std::memcpy(dRow, nRow + (w - offset), newBytes);
            if (oldBytes > 0) std::memcpy(reinterpret_cast<uint8_t *>(dRow) + newBytes, oRow, oldBytes);
        }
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
        const float p = config_.reduceMotion ? clamped : ui::smooth01(clamped);
        slideComposite(canvas.px.data(), transOld_.px.data(), transNew_.px.data(), canvas.w, canvas.h, p, transDir_);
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
