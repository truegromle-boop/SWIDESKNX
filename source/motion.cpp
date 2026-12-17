#include "app.h"
#include "ui_draw.h"

#include <algorithm>
#include <cmath>
#include <cstring>

float App::motionDuration(float base) const {
    if (!config_.animations) return 0.0f;
    return config_.reduceMotion ? base * 0.42f : base;
}

float App::focusPhase() const {
    if (!config_.animations) return 1.0f;
    return ui::easeOutCubic(ui::clamp01(focusAnim_));
}

void App::bumpFocus() {
    focusAnim_ = 0.0f;
    focusAnimActive_ = config_.animations;
}

void App::maybeStartTransition(Canvas &canvas) {
    const int curOverlay = static_cast<int>(overlay_);
    const int curScreen = static_cast<int>(screen_);
    const int curDesktop = config_.activeDesktop;
    const bool initialized = (viewScreen_ != -1);
    const bool changed = initialized &&
                         (viewScreen_ != curScreen || viewOverlay_ != curOverlay ||
                          viewDesktop_ != curDesktop || viewTheme_ != config_.theme);
    if (changed && hasRenderedFrame_ && config_.animations) {
        if (transitionCanvas_.w != canvas.w || transitionCanvas_.h != canvas.h) {
            transitionCanvas_.resize(canvas.w, canvas.h);
        }
        if (transitionCanvas_.px.size() == canvas.px.size()) {
            std::memcpy(transitionCanvas_.px.data(), canvas.px.data(), canvas.px.size() * sizeof(RGBA));
            float base = 0.14f;
            if (viewScreen_ != curScreen) base = 0.15f;
            else if (viewOverlay_ != curOverlay) base = 0.14f;
            else if (viewDesktop_ != curDesktop) base = 0.17f;
            else base = 0.16f; // theme
            transitionDur_ = motionDuration(base);
            if (transitionDur_ > 0.004f) {
                transitionActive_ = true;
                transitionT_ = 0.0f;
            }
        }
    }
    viewScreen_ = curScreen;
    viewOverlay_ = curOverlay;
    viewDesktop_ = curDesktop;
    viewTheme_ = config_.theme;
}

void App::blendTransition(Canvas &canvas) {
    if (!transitionActive_) return;
    if (transitionCanvas_.w != canvas.w || transitionCanvas_.h != canvas.h ||
        transitionCanvas_.px.size() != canvas.px.size()) {
        transitionActive_ = false;
        return;
    }
    const float t = ui::smooth01(ui::clamp01(transitionT_));
    if (t >= 0.999f) return;
    const int ti = static_cast<int>(t * 256.0f + 0.5f);
    const int oi = 256 - ti;
    const RGBA *oldPx = transitionCanvas_.px.data();
    RGBA *dst = canvas.px.data();
    const size_t n = canvas.px.size();
    if (ti <= 0) {
        std::memcpy(dst, oldPx, n * sizeof(RGBA));
        return;
    }
    for (size_t i = 0; i < n; ++i) {
        const RGBA o = oldPx[i];
        const RGBA d = dst[i];
        dst[i] = RGBA{
            static_cast<uint8_t>((static_cast<int>(o.r) * oi + static_cast<int>(d.r) * ti) >> 8),
            static_cast<uint8_t>((static_cast<int>(o.g) * oi + static_cast<int>(d.g) * ti) >> 8),
            static_cast<uint8_t>((static_cast<int>(o.b) * oi + static_cast<int>(d.b) * ti) >> 8),
            static_cast<uint8_t>((static_cast<int>(o.a) * oi + static_cast<int>(d.a) * ti) >> 8),
        };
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
            if (config_.animations && seenCardDesktop_ == di && !seenCardRects_.empty()) {
                // Newly placed card: grow in from a slightly smaller footprint.
                float sx = target.w * 0.06f, sy = target.h * 0.06f;
                cardMorphs_[card.itemId] = CardMorph{
                    RectF{target.x + sx, target.y + sy, target.w - sx * 2.0f, target.h - sy * 2.0f}, 0.0f};
                started = true;
            }
            continue;
        }
        const RectF &prev = old->second;
        if (std::fabs(prev.x - target.x) > 0.5f || std::fabs(prev.y - target.y) > 0.5f ||
            std::fabs(prev.w - target.w) > 0.5f || std::fabs(prev.h - target.h) > 0.5f) {
            if (config_.animations) {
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
