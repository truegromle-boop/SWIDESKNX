#include "app.h"
#include "icons.h"
#include "log.h"
#include "ui_draw.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <unordered_map>

namespace {
constexpr float kPi = 3.14159265358979323846f;

std::string objectCountText(int n, bool ru) {
    if (!ru) return std::to_string(n) + (n == 1 ? " item" : " items");
    int m100 = n % 100, m10 = n % 10;
    const char *word = "объектов";
    if (m100 < 11 || m100 > 14) {
        if (m10 == 1) word = "объект";
        else if (m10 >= 2 && m10 <= 4) word = "объекта";
    }
    return std::to_string(n) + " " + word;
}

const char *settingSectionName(int section, bool ru) {
    switch (section) {
    case 0: return ru ? "Оформление" : "Appearance";
    case 1: return ru ? "Рабочие столы" : "Desktops";
    case 2: return ru ? "Система" : "System";
    case 3: return ru ? "Управление" : "Controls";
    case 4: return ru ? "О программе" : "About";
    case 5: return ru ? "Функции Switch" : "Switch functions";
    default: return "";
    }
}

} // namespace

void App::addHit(const std::string &action, float x, float y, float w, float h) {
    if (w <= 0.0f || h <= 0.0f) return;
    hits_.push_back(HitRegion{RectF{x, y, w, h}, action});
}

// ---------------------------------------------------------------------------
// Shared helpers
// ---------------------------------------------------------------------------

void App::drawGlass(Canvas &c, float x, float y, float w, float h, float r, bool strong, bool shadow) {
    RGBA base = strong ? pal_.glassStrong : pal_.glass;
    // Overlay sheets are opaque: translucent sheets let underlying grid text
    // bleed through ("ghost text"), which reads as a rendering bug.
    if (strong) base.a = 255;
    if (pal_.retroBevel) {
        // Classic Win98-style 3D bevel: light top/left edge, dark bottom/right edge.
        c.fillRect(x, y, w, h, base);
        const RGBA hi = rgb(255, 255, 255);
        const RGBA mid = rgb(223, 223, 223);
        const RGBA lo = rgb(64, 64, 64);
        const RGBA midLo = rgb(128, 128, 128);
        c.fillRect(x, y, w, 2.0f, hi);
        c.fillRect(x, y, 2.0f, h, hi);
        c.fillRect(x, y + h - 2.0f, w, 2.0f, lo);
        c.fillRect(x + w - 2.0f, y, 2.0f, h, lo);
        c.fillRect(x + 2.0f, y + 2.0f, w - 4.0f, 1.0f, mid);
        c.fillRect(x + 2.0f, y + 2.0f, 1.0f, h - 4.0f, mid);
        c.fillRect(x + 2.0f, y + h - 3.0f, w - 4.0f, 1.0f, midLo);
        c.fillRect(x + w - 3.0f, y + 2.0f, 1.0f, h - 4.0f, midLo);
        return;
    }
    if (pal_.chrome == ThemeChrome::SwitchHome) {
        // Nintendo Switch HOME: flat charcoal panel with a thin light frame, no gradient or shadow.
        c.fillRoundRect(x, y, w, h, r, base);
        c.strokeRoundRect(x + 0.5f, y + 0.5f, w - 1.0f, h - 1.0f, std::max(0.0f, r - 0.5f), 1.0f,
                          strong ? rgba255(255, 255, 255, 66) : rgba255(255, 255, 255, 40));
        return;
    }
    if (pal_.chrome == ThemeChrome::PSP) {
        // PSP XMB chrome is minimal: flat dark translucent surface and a thin blue line.
        // The wave/gradient lives only in the wallpaper, not on UI panels.
        if (shadow) c.softShadow(x, y + 8.0f, w, h, r, 24.0f, 2.0f, pal_.shadow);
        c.fillRoundRect(x, y, w, h, r, base);
        c.strokeRoundRect(x + 0.5f, y + 0.5f, w - 1.0f, h - 1.0f, std::max(0.0f, r - 0.5f), 1.0f,
                          rgba255(110, 190, 255, 95));
        return;
    }
    if (pal_.chrome == ThemeChrome::MacOS) {
        // macOS frosted light panel: clean translucent white, hairline border and subtle top sheen.
        if (shadow) c.softShadow(x, y + 8.0f, w, h, r, 24.0f, 2.0f, pal_.shadow);
        const uint8_t a = strong ? 255 : 224;
        c.fillRoundRect(x, y, w, h, r, rgba255(250, 251, 254, a));
        c.strokeRoundRect(x + 0.5f, y + 0.5f, w - 1.0f, h - 1.0f, std::max(0.0f, r - 0.5f), 1.0f,
                          rgba255(255, 255, 255, 210));
        const float hlH = std::min(h * 0.42f, 26.0f);
        if (hlH > 2.0f) {
            ui::roundVGrad(c, x + 1.5f, y + 1.5f, w - 3.0f, hlH, std::max(0.0f, r - 1.5f), rgba255(255, 255, 255, 80),
                           rgba255(255, 255, 255, 0), 0.0f, 1.0f);
        }
        return;
    }
    if (pal_.chrome == ThemeChrome::Vita) {
        // PS Vita LiveArea light glass: clean translucent white with a hairline and soft sheen.
        if (shadow) c.softShadow(x, y + 8.0f, w, h, r, 24.0f, 2.0f, pal_.shadow);
        const uint8_t a = strong ? 255 : 218;
        c.fillRoundRect(x, y, w, h, r, rgba255(250, 252, 255, a));
        c.strokeRoundRect(x + 0.5f, y + 0.5f, w - 1.0f, h - 1.0f, std::max(0.0f, r - 0.5f), 1.2f,
                          rgba255(255, 255, 255, 236));
        const float hlH = std::min(h * 0.42f, 26.0f);
        if (hlH > 2.0f) {
            ui::roundVGrad(c, x + 1.5f, y + 1.5f, w - 3.0f, hlH, std::max(0.0f, r - 1.5f), rgba255(255, 255, 255, 74),
                           rgba255(255, 255, 255, 0), 0.0f, 1.0f);
        }
        return;
    }
    if (shadow) c.softShadow(x, y + 8.0f, w, h, r, 24.0f, 2.0f, pal_.shadow);
    RGBA top = mixc(base, rgb(255, 255, 255), 0.10f);
    top.a = base.a;
    RGBA bottom = mixc(base, rgb(0, 0, 0), 0.20f);
    bottom.a = base.a;
    ui::roundVGrad(c, x, y, w, h, r, top, bottom);
    c.strokeRoundRect(x + 0.5f, y + 0.5f, w - 1.0f, h - 1.0f, r - 0.5f, 1.0f,
                      alphaOf(rgb(255, 255, 255), strong ? 50 : 40));
    float hlH = std::min(h * 0.45f, 34.0f);
    if (hlH > 2.0f) {
        ui::roundVGrad(c, x + 1.5f, y + 1.5f, w - 3.0f, hlH, std::max(0.0f, r - 1.5f),
                       alphaOf(rgb(255, 255, 255), strong ? 24 : 16), alphaOf(rgb(255, 255, 255), 0), 0.0f, 1.0f);
    }
}

void App::drawChip(Canvas &c, float x, float y, float w, float h, const std::string &label, const TextStyle &st,
                   RGBA fill, RGBA stroke, RGBA textColor) {
    c.fillRoundRect(x, y, w, h, h * 0.5f, fill);
    if (stroke.a > 0) c.strokeRoundRect(x + 0.5f, y + 0.5f, w - 1.0f, h - 1.0f, h * 0.5f, 1.0f, stroke);
    TextStyle ts = st;
    ts.color = textColor;
    textVC(c, x + w * 0.5f, y, h, ts, label);
}

float App::drawChipAuto(Canvas &c, float x, float y, float h, const std::string &label, bool active, bool focused) {
    TextStyle st;
    st.weight = active ? FontWeight::SemiBold : FontWeight::Medium;
    st.size = 14.0f;
    float tw = text_.width(st, label);
    float w = tw + 30.0f;
    float r = h * 0.5f;
    if (focused) {
        c.softShadow(x - 1, y - 1, w + 2, h + 2, r, 10, 2, alphaOf(pal_.accent, 90));
        c.strokeRoundRect(x - 1.0f, y - 1.0f, w + 2.0f, h + 2.0f, r + 1.0f, 2.0f, pal_.accent);
    }
    if (active) {
        ui::roundVGrad(c, x, y, w, h, r, pal_.accent, pal_.accent2);
        st.color = pal_.onAccent;
        textVC(c, x + w * 0.5f, y, h, st, label);
    } else {
        c.fillRoundRect(x, y, w, h, r, rgba255(255, 255, 255, 20));
        c.strokeRoundRect(x + 0.5f, y + 0.5f, w - 1.0f, h - 1.0f, r, 1.0f, pal_.stroke);
        st.color = pal_.textDim;
        textVC(c, x + w * 0.5f, y, h, st, label);
    }
    return w;
}

RGBA App::keyColor(const std::string &key) const {
    (void)key;
    // Neutral keycap tone: hints use the theme's own text colour instead of
    // hard-coded Xbox-style button colours.
    return alphaOf(pal_.text, pal_.dark ? 26 : 22);
}

float App::keyHintWidth(const std::string &key, const std::string &label) const {
    TextStyle ks;
    ks.weight = FontWeight::SemiBold;
    ks.size = 10.6f;
    const float kw = std::max(21.0f, text_.width(ks, key) + 12.0f);
    TextStyle ls;
    ls.weight = FontWeight::Medium;
    ls.size = 12.5f;
    return kw + 6.0f + text_.width(ls, label);
}

void App::drawKeyHint(Canvas &c, float x, float y, const std::string &key, const std::string &label) {
    TextStyle ks;
    ks.weight = FontWeight::SemiBold;
    ks.size = 10.6f;
    const float kw = std::max(21.0f, text_.width(ks, key) + 12.0f);
    const float kh = 21.0f;
    if (pal_.retroBevel) {
        drawGlass(c, x, y + 0.5f, kw, kh, 0.0f, false, false);
    } else {
        c.fillRoundRect(x, y + 0.5f, kw, kh, 6.0f, keyColor(key));
        c.strokeRoundRect(x + 0.5f, y + 1.0f, kw - 1.0f, kh - 1.0f, 5.5f, 1.0f, alphaOf(pal_.text, pal_.dark ? 70 : 64));
    }
    ks.color = pal_.text;
    textVC(c, x + kw * 0.5f, y + 0.5f, kh, ks, key);
    TextStyle ls;
    ls.weight = FontWeight::Medium;
    ls.size = 12.5f;
    ls.color = pal_.textDim;
    textVL(c, x + kw + 6.0f, y + 0.5f, kh, ls, label);
}

void App::textVC(Canvas &c, float cx, float y, float h, const TextStyle &st, const std::string &t) const {
    if (t.empty()) return;
    float lh = text_.lineHeight(st.weight, st.size);
    text_.draw(c, cx - text_.width(st, t) * 0.5f, y + (h - lh) * 0.5f, st, t);
}

void App::textVL(Canvas &c, float x, float y, float h, const TextStyle &st, const std::string &t) const {
    if (t.empty()) return;
    float lh = text_.lineHeight(st.weight, st.size);
    text_.draw(c, x, y + (h - lh) * 0.5f, st, t);
}

void App::textVR(Canvas &c, float right, float y, float h, const TextStyle &st, const std::string &t) const {
    if (t.empty()) return;
    float lh = text_.lineHeight(st.weight, st.size);
    text_.drawRight(c, right, y + (h - lh) * 0.5f, st, t);
}

void App::drawSpinner(Canvas &c, float cx, float cy, float r, float thickness, float phase, RGBA color) {
    const int dots = 10;
    for (int i = 0; i < dots; ++i) {
        float ang = phase + static_cast<float>(i) * 2.0f * kPi / static_cast<float>(dots);
        float fade = static_cast<float>(i + 1) / static_cast<float>(dots);
        float px = cx + std::cos(ang) * r;
        float py = cy + std::sin(ang) * r;
        RGBA col = alphaMul(color, 0.18f + 0.82f * fade);
        c.fillCircle(px, py, thickness * 0.5f, col);
    }
}

void App::drawBatteryGlyph(Canvas &c, float x, float cy, float scale, bool known, int percent, bool charging) {
    float w = 30.0f * scale, h = 15.0f * scale;
    float y = cy - h * 0.5f;
    RGBA stroke = known ? pal_.textDim : pal_.textFaint;
    c.strokeRoundRect(x, y, w, h, 4.5f * scale, 1.6f, stroke);
    c.fillRoundRect(x + w + 1.5f * scale, cy - 3.5f * scale, 3.0f * scale, 7.0f * scale, 1.5f * scale, stroke);
    if (known) {
        float t = std::clamp(static_cast<float>(percent) / 100.0f, 0.0f, 1.0f);
        RGBA fill = charging ? pal_.success : (percent <= 15 ? pal_.danger : pal_.text);
        float iw = (w - 6.0f * scale) * t;
        if (iw > 0.5f) c.fillRoundRect(x + 3.0f * scale, y + 3.0f * scale, iw, h - 6.0f * scale, 2.2f * scale, fill);
    } else {
        c.fillRoundRect(x + 7.0f * scale, cy - 1.0f * scale, w - 14.0f * scale, 2.0f * scale, 1.0f * scale, pal_.textFaint);
    }
}

void App::drawBar(Canvas &c, float x, float y, float w, float h, float t, RGBA track, RGBA fill) {
    c.fillRoundRect(x, y, w, h, h * 0.5f, track);
    t = std::clamp(t, 0.0f, 1.0f);
    if (t > 0.001f) c.fillRoundRect(x, y, std::max(h, w * t), h, h * 0.5f, fill);
}

void App::drawRing(Canvas &c, float cx, float cy, float r, float t, float thickness, RGBA track, RGBA fill) {
    c.strokeCircle(cx, cy, r, thickness, track);
    float tt = std::clamp(t, 0.0f, 1.0f);
    if (tt > 0.002f) ui::arc(c, cx, cy, r, thickness, -kPi * 0.5f, -kPi * 0.5f + tt * 2.0f * kPi, fill);
}

void App::drawSparkline(Canvas &c, float x, float y, float w, float h, const std::vector<float> &vals, RGBA color) {
    if (vals.size() < 2) return;
    float lo = vals[0], hi = vals[0];
    for (float v : vals) {
        lo = std::min(lo, v);
        hi = std::max(hi, v);
    }
    float span = std::max(1e-4f, hi - lo);
    for (size_t i = 1; i < vals.size(); ++i) {
        float x0 = x + w * static_cast<float>(i - 1) / static_cast<float>(vals.size() - 1);
        float x1 = x + w * static_cast<float>(i) / static_cast<float>(vals.size() - 1);
        float y0 = y + h - (vals[i - 1] - lo) / span * h;
        float y1 = y + h - (vals[i] - lo) / span * h;
        c.line(x0, y0, x1, y1, 2.0f, color);
    }
}

namespace {
struct GlowMaskPixel {
    int16_t dx;
    int16_t dy;
    uint8_t cov;
    uint8_t around; // normalized 0..1 angle around the tile (for flowing sheen)
};
struct GlowMask {
    std::vector<GlowMaskPixel> px;
};
float sdRoundBoxGlow(float px, float py, float cx, float cy, float hw, float hh, float r) {
    const float qx = std::fabs(px - cx) - (hw - r);
    const float qy = std::fabs(py - cy) - (hh - r);
    const float ox = std::max(qx, 0.0f), oy = std::max(qy, 0.0f);
    return std::sqrt(ox * ox + oy * oy) + std::min(std::max(qx, qy), 0.0f) - r;
}
// Cached soft-halo mask around a rounded rectangle. Only pixels close to the
// border are stored, so applying the glow is cheap even on large tiles.
const std::vector<GlowMaskPixel> &selectionGlowMask(int w, int h, float rawR, float spread) {
    static std::unordered_map<uint64_t, GlowMask> cache;
    const int wq = std::clamp(w, 0, 4095);
    const int hq = std::clamp(h, 0, 4095);
    const int rq = std::clamp(static_cast<int>(std::lround(rawR * 2.0f)), 0, 1023);
    const int sq = std::clamp(static_cast<int>(std::lround(spread * 2.0f)), 1, 1023);
    const uint64_t key = static_cast<uint64_t>(wq) | (static_cast<uint64_t>(hq) << 12) |
                         (static_cast<uint64_t>(rq) << 24) | (static_cast<uint64_t>(sq) << 36);
    auto it = cache.find(key);
    if (it != cache.end()) return it->second.px;
    if (cache.size() >= 32) cache.clear();
    GlowMask mask;
    const float r = static_cast<float>(rq) * 0.5f;
    const float sp = static_cast<float>(sq) * 0.5f;
    const float cx = static_cast<float>(w) * 0.5f;
    const float cy = static_cast<float>(h) * 0.5f;
    const float hw = static_cast<float>(w) * 0.5f;
    const float hh = static_cast<float>(h) * 0.5f;
    const float sigmaWide = std::max(1.0f, sp * 0.42f);
    const float sigmaCore = std::max(0.9f, sp * 0.13f);
    const int pad = static_cast<int>(std::ceil(sp * 1.9f));
    const float innerPad = sp * 0.55f;
    for (int yy = -pad; yy < h + pad; ++yy) {
        for (int xx = -pad; xx < w + pad; ++xx) {
            const float fx = static_cast<float>(xx) + 0.5f;
            const float fy = static_cast<float>(yy) + 0.5f;
            const float d = sdRoundBoxGlow(fx, fy, cx, cy, hw, hh, r);
            if (d > sp * 1.75f || d < -innerPad) continue;
            float a;
            if (d >= 0.0f) {
                const float wide = std::exp(-(d * d) / (sigmaWide * sigmaWide));
                const float core = std::exp(-(d * d) / (sigmaCore * sigmaCore));
                a = std::clamp(wide * 0.55f + core * 0.45f, 0.0f, 1.0f);
            } else {
                const float in = -d;
                const float wide = std::exp(-(in * in) / (sigmaWide * sigmaWide * 0.25f));
                const float core = std::exp(-(in * in) / (sigmaCore * sigmaCore * 0.30f));
                a = std::clamp(wide * 0.20f + core * 0.36f, 0.0f, 1.0f);
            }
            if (a < 0.02f) continue;
            const float ang = std::atan2(fy - cy, fx - cx);
            const float around = std::clamp(ang / (2.0f * kPi) + 0.5f, 0.0f, 1.0f);
            mask.px.push_back(GlowMaskPixel{static_cast<int16_t>(xx), static_cast<int16_t>(yy),
                                            static_cast<uint8_t>(std::clamp(a * 255.0f + 0.5f, 0.0f, 255.0f)),
                                            static_cast<uint8_t>(around * 255.0f + 0.5f)});
        }
    }
    auto res = cache.emplace(key, std::move(mask));
    return res.first->second.px;
}
} // namespace

void App::drawSelectionGlow(Canvas &c, const RectF &r, float radius, RGBA colA, RGBA colB, float intensity,
                            float spread) const {
    if (r.w <= 1.0f || r.h <= 1.0f) return;
    intensity = std::clamp(intensity, 0.0f, 1.0f);
    if (intensity <= 0.002f) return;
    const int x = static_cast<int>(std::lround(r.x));
    const int y = static_cast<int>(std::lround(r.y));
    const int w = std::max(2, static_cast<int>(std::lround(r.w)));
    const int h = std::max(2, static_cast<int>(std::lround(r.h)));
    const float scale = std::max(0.05f, gUiStyle.cornerScale);
    const float rawR = std::clamp(radius * scale, 0.0f, static_cast<float>(std::min(w, h)) * 0.5f);
    // The glow overlay is used consistently on every theme (including Win98,
    // where it is a deliberate focus-state highlight over the flat chrome).
    const auto &mask = selectionGlowMask(w, h, rawR, spread);
    const float maxA = 238.0f * intensity;
    // Animated "перелив": accent/accent2 alternate around the contour while a
    // brighter highlight arc travels along the halo. Reduced Motion slows it
    // down, Animations off freezes it at a pleasant static position.
    const float flowSpeed = config_.reduceMotion ? 1.25f : 2.6f;
    const float phase = config_.animations ? animTime_ * flowSpeed : 0.35f;
    for (const GlowMaskPixel &p : mask) {
        const int px = x + p.dx;
        const int py = y + p.dy;
        if (px < 0 || py < 0 || px >= c.w || py >= c.h) continue;
        const float ang = static_cast<float>(p.around) * (1.0f / 255.0f) * 2.0f * kPi;
        const float wave = 0.5f + 0.5f * std::sin(ang + phase);
        const float sheenArg = 0.5f + 0.5f * std::sin(ang - phase * 0.85f + 1.15f);
        const float sheen = sheenArg * sheenArg * sheenArg * sheenArg;
        RGBA col = mixc(colA, colB, wave);
        col = mixc(col, rgb(255, 255, 255), 0.58f * sheen);
        const float strength = 0.78f + 0.22f * wave + 0.34f * sheen;
        col.a = static_cast<uint8_t>(
            std::clamp((static_cast<float>(p.cov) * maxA * strength) / 255.0f + 0.5f, 0.0f, 255.0f));
        if (col.a == 0) continue;
        if (col.a == 255) {
            c.px[static_cast<size_t>(py) * static_cast<size_t>(c.w) + static_cast<size_t>(px)] = col;
        } else {
            c.blendPixel(px, py, col);
        }
    }
}

void App::drawSuspendedGlow(Canvas &c, const RectF &r, float radius, float spread) const {
    // A strong green halo marks a game that is still running but suspended
    // behind the DESKNX HOME menu. It is deliberately brighter and wider than
    // the normal focus glow so it reads at a glance on every theme.
    const RGBA base = mixc(pal_.success, rgb(255, 255, 255), 0.28f);
    const RGBA bright = mixc(pal_.success, rgb(255, 255, 255), 0.62f);
    drawSelectionGlow(c, r, radius, base, bright, 1.0f, spread);
}

void App::drawWidgetGlyph(Canvas &c, WidgetKind kind, float cx, float cy, float size, RGBA color) {
    Icon ic = Icon::Sparkles;
    switch (kind) {
    case WidgetKind::Clock: ic = Icon::Clock; break;
    case WidgetKind::Battery: ic = Icon::Battery; break;
    case WidgetKind::Memory: ic = Icon::Memory; break;
    case WidgetKind::Storage: ic = Icon::Storage; break;
    case WidgetKind::Network: ic = Icon::Wifi; break;
    case WidgetKind::Controllers: ic = Icon::Gamepad; break;
    default: break;
    }
    drawIcon(c, ic, cx, cy, size, color);
}

// ---------------------------------------------------------------------------
// Background
// ---------------------------------------------------------------------------

void App::drawBackground(Canvas &c) {
    const RGBA topScrim = pal_.dark ? rgba255(3, 5, 12, 118) : rgba255(255, 255, 255, 0);
    const RGBA bottomScrim = pal_.dark ? rgba255(3, 5, 12, 158) : rgba255(0, 0, 0, 58);
    const int pad = ui_layout::kBgPad;
    const int cachedW = static_cast<int>(kW) + pad * 2;
    const int cachedH = static_cast<int>(kH) + pad * 2;
    const std::string cacheKey = wpTo_ + "|" + config_.theme + (config_.wallpaperEffects ? "|fx" : "|plain");
    if (wpFade_ >= 1.0f) {
        pageBgHit_ = bgCacheValid_ && bgCache_.w == cachedW && bgCache_.h == cachedH;
        if (pageBgHit_ && bgCacheKey_ != cacheKey) {
            pageBgHit_ = screen_ == Screen::Desktop && config_.desktops.size() > 1 &&
                         bgHistory_.exchange(bgCache_, bgCacheKey_, cacheKey,
                                             platform_.canCachePages(bgCache_.px.size() * sizeof(RGBA)));
            if (pageBgHit_) bgCacheKey_ = cacheKey;
        }
        if (!bgCacheValid_ || bgCache_.w != cachedW || bgCache_.h != cachedH || bgCacheKey_ != cacheKey) {
            bgCache_.resize(cachedW, cachedH);
            drawWallpaper(bgCache_, wpTo_, 0, 0, static_cast<float>(cachedW), static_cast<float>(cachedH), 1.0f);
            // Legibility scrims for the top bar and the dock area, extended
            // into the overscan margin so shifting never reveals raw wallpaper.
            const float fullW = static_cast<float>(cachedW);
            if (topScrim.a > 0) {
                bgCache_.fillRect(0, 0, fullW, static_cast<float>(pad), topScrim);
                bgCache_.fillVGradient(0, static_cast<float>(pad), fullW, 118, topScrim,
                                       withAlpha(topScrim, 0));
            }
            bgCache_.fillVGradient(0, static_cast<float>(pad) + 548.0f, fullW, 172.0f,
                                   withAlpha(bottomScrim, 0), bottomScrim);
            bgCache_.fillRect(0, static_cast<float>(pad) + 720.0f, fullW, static_cast<float>(pad), bottomScrim);
            bgCacheKey_ = cacheKey;
            bgCacheValid_ = true;
        }
        if (c.w == static_cast<int>(kW) && c.h == static_cast<int>(kH)) {
            const int dx = std::clamp(static_cast<int>(std::lround(parallaxX_)),
                                      -static_cast<int>(ui_layout::kParallaxMaxX),
                                      static_cast<int>(ui_layout::kParallaxMaxX));
            const int dy = std::clamp(static_cast<int>(std::lround(parallaxY_)),
                                      -static_cast<int>(ui_layout::kParallaxMaxY),
                                      static_cast<int>(ui_layout::kParallaxMaxY));
            const int srcX = pad - dx;
            const int srcY = pad - dy;
            for (int y = 0; y < c.h; ++y) {
                const RGBA *srcRow = bgCache_.px.data() + static_cast<size_t>(srcY + y) * static_cast<size_t>(bgCache_.w) +
                                     static_cast<size_t>(srcX);
                RGBA *dstRow = c.px.data() + static_cast<size_t>(y) * static_cast<size_t>(c.w);
                std::memcpy(dstRow, srcRow, static_cast<size_t>(c.w) * sizeof(RGBA));
            }
            return;
        }
    }
    if (wpFade_ < 1.0f) {
        drawWallpaper(c, wpFrom_, 0, 0, kW, kH, 1.0f);
        float t = ui::smooth01(wpFade_);
        if (t > 0.002f) drawWallpaper(c, wpTo_, 0, 0, kW, kH, t);
    } else {
        drawWallpaper(c, wpTo_, 0, 0, kW, kH, 1.0f);
    }
    // Legibility scrims for the top bar and the dock area.
    c.fillVGradient(0, 0, kW, 118, topScrim, withAlpha(topScrim, 0));
    c.fillVGradient(0, 548, kW, 172, withAlpha(bottomScrim, 0), bottomScrim);
}

// ---------------------------------------------------------------------------
// Top bar
// ---------------------------------------------------------------------------

void App::drawTrafficLights(Canvas &c, float x, float y) {
    if (pal_.chrome != ThemeChrome::MacOS) return;
    const RGBA cols[3] = {rgb(255, 95, 87), rgb(254, 188, 46), rgb(40, 200, 64)};
    for (int i = 0; i < 3; ++i) {
        const float cx = x + static_cast<float>(i) * 18.0f;
        c.fillCircle(cx, y, 5.6f, cols[i]);
        c.strokeCircle(cx, y, 5.6f, 1.0f, rgba255(0, 0, 0, 42));
    }
}

void App::drawTopBar(Canvas &c) {
    const ThemeChrome chrome = pal_.chrome;
    const bool switchBar = (chrome == ThemeChrome::SwitchHome);
    const bool macBar = (chrome == ThemeChrome::MacOS);
    const bool vitaBar = (chrome == ThemeChrome::Vita);
    const bool lightStrip = macBar || vitaBar;
    const bool bareBar = switchBar || lightStrip;
    // Layout surfaces sit at y=15..59 (visual centre 37), while the light
    // strips are 62px tall (centre 31). Shift the drawn lane up so controls and
    // read-outs are centred on the plate; hit rectangles keep their full size.
    const float dy = lightStrip ? -6.0f : 0.0f;

    // Light themes get a full-width frosted status strip so bare text stays
    // readable; dark themes rely on the wallpaper's top scrim instead.
    if (macBar) {
        c.fillRect(0.0f, 0.0f, kW, 62.0f, rgba255(248, 249, 252, 222));
        c.fillRect(0.0f, 62.0f, kW, 1.0f, rgba255(0, 0, 0, 28));
        c.fillVGradient(0.0f, 63.0f, kW, 8.0f, rgba255(0, 0, 0, 22), rgba255(0, 0, 0, 0));
    } else if (vitaBar) {
        c.fillRect(0.0f, 0.0f, kW, 62.0f, rgba255(250, 252, 255, 228));
        c.fillRect(0.0f, 62.0f, kW, 1.0f, rgba255(10, 30, 80, 26));
        c.fillVGradient(0.0f, 63.0f, kW, 8.0f, rgba255(0, 24, 64, 20), rgba255(0, 24, 64, 0));
    }

    // Profile control on the left.
    const RectF profR = ui_layout::topProfileSurface();
    if (!bareBar) drawGlass(c, profR.x, profR.y, profR.w, profR.h, 22.0f, false, false);
    const ConsoleProfile *sp = selectedProfile();
    const float ax = profR.x + 23.0f, ay = profR.cy() + dy;
    if (sp) {
        if (sp->avatarValid && sp->avatar.valid()) {
            c.drawImageCover(sp->avatar, ax - 17.0f, ay - 17.0f, 34.0f, 34.0f, 17.0f, 1.0f);
            c.strokeCircle(ax, ay, 18.0f, 1.6f, alphaOf(pal_.accent, 180));
        } else {
            ui::roundVGrad(c, ax - 17.0f, ay - 17.0f, 34.0f, 34.0f, 17.0f, pal_.accent, pal_.accent2);
            c.strokeCircle(ax, ay, 17.8f, 1.2f, alphaOf(rgb(255, 255, 255), 80));
            std::string initial = "?";
            auto cps = utf8Decode(sp->nickname);
            if (!cps.empty()) {
                uint32_t cp = cps.front();
                if (cp >= 'a' && cp <= 'z') cp = cp - 'a' + 'A';
                else if (cp >= 0x0430 && cp <= 0x044F) cp = cp - 0x0430 + 0x0410;
                initial = utf8Encode(cp);
            }
            TextStyle its{FontWeight::Bold, 15.5f, pal_.onAccent};
            textVC(c, ax, ay - 11.5f, 23.0f, its, initial);
        }
        TextStyle ps;
        ps.weight = FontWeight::SemiBold;
        ps.size = 14.5f;
        ps.color = pal_.text;
        textVL(c, profR.x + 48.0f, profR.y + dy, profR.h, ps, text_.ellipsize(profR.w - 76.0f, ps, sp->nickname));
    } else {
        c.fillCircle(ax, ay, 16.0f, alphaOf(pal_.textDim, 52));
        drawIcon(c, Icon::Sparkles, ax, ay, 18.0f, pal_.textDim);
        TextStyle ps{FontWeight::Medium, 13.8f, pal_.textDim};
        textVL(c, profR.x + 48.0f, profR.y + dy, profR.h, ps, tr("Профиль", "Profile"));
    }
    drawIcon(c, Icon::ChevronDown, profR.right() - 14.0f, ay, 14.0f, alphaOf(pal_.textDim, 190));

    // Quick shortcuts: gallery, controllers, settings.
    const Icon toolIcons[3] = {Icon::Folder, Icon::Gamepad, Icon::Settings};
    for (int i = 0; i < 3; ++i) {
        const RectF qs = ui_layout::topQuickSurface(i);
        const RectF qr{qs.x, qs.y + dy, qs.w, qs.h};
        const bool active = (i == 2 && screen_ == Screen::Settings && overlay_ == Overlay::None);
        if (active) {
            if (pal_.chrome == ThemeChrome::Win98) {
                c.fillRect(qr.x, qr.y, qr.w, qr.h, pal_.accent);
                c.fillRect(qr.x, qr.y, qr.w, 1.0f, rgba255(255, 255, 255, 140));
                c.fillRect(qr.x, qr.y, 1.0f, qr.h, rgba255(255, 255, 255, 140));
                c.fillRect(qr.x, qr.bottom() - 1.0f, qr.w, 1.0f, rgba255(0, 0, 0, 150));
                c.fillRect(qr.right() - 1.0f, qr.y, 1.0f, qr.h, rgba255(0, 0, 0, 150));
            } else {
                if (!gUiStyle.noShadows && !switchBar)
                    c.softShadow(qr.x, qr.y + 2.0f, qr.w, qr.h, qr.w * 0.5f, 12.0f, 2.0f, alphaOf(pal_.accent, 78));
                ui::roundVGrad(c, qr.x, qr.y, qr.w, qr.h, qr.w * 0.5f, pal_.accent, pal_.accent2);
                if (switchBar) {
                    // Flat dark theme: solid circle with a crisp light rim.
                    c.fillCircle(qr.cx(), qr.cy(), 20.0f, pal_.accent);
                    c.strokeCircle(qr.cx(), qr.cy(), 20.0f, 1.2f, alphaOf(rgb(255, 255, 255), 100));
                } else if (pal_.chrome != ThemeChrome::PSP) {
                    c.strokeRoundRect(qr.x + 0.5f, qr.y + 0.5f, qr.w - 1.0f, qr.h - 1.0f, qr.w * 0.5f - 0.5f, 1.0f,
                                      alphaOf(rgb(255, 255, 255), 76));
                }
            }
            drawIcon(c, toolIcons[i], qr.cx(), qr.cy(), 23.5f, pal_.onAccent);
        } else if (macBar) {
            drawIcon(c, toolIcons[i], qr.cx(), qr.cy(), 22.0f, pal_.text);
        } else if (switchBar) {
            c.fillCircle(qr.cx(), qr.cy(), 20.0f, rgba255(52, 52, 54, 232));
            c.strokeCircle(qr.cx(), qr.cy(), 20.0f, 1.0f, alphaOf(rgb(255, 255, 255), 44));
            drawIcon(c, toolIcons[i], qr.cx(), qr.cy(), 22.5f, pal_.text);
        } else {
            drawGlass(c, qr.x, qr.y, qr.w, qr.h, qr.w * 0.5f, false, false);
            drawIcon(c, toolIcons[i], qr.cx(), qr.cy(), 22.5f, pal_.text);
        }
    }

    // Center: workspace switcher on the desktop, section title elsewhere.
    const RectF cr = ui_layout::topCenterSurface();
    const bool centerSurface = !bareBar;
    if (centerSurface) drawGlass(c, cr.x, cr.y, cr.w, cr.h, 22.0f, false, false);
    if (screen_ == Screen::Desktop) {
        const int n = static_cast<int>(config_.desktops.size());
        const int di = std::clamp(config_.activeDesktop, 0, std::max(0, n - 1));
        const bool can = n > 1;
        const RectF prevR = ui_layout::topPrevSurface(), nextR = ui_layout::topNextSurface();
        drawIcon(c, Icon::ChevronLeft, prevR.cx(), prevR.cy() + dy, 20.0f,
                 can ? (switchBar ? pal_.accent : pal_.text) : pal_.textFaint);
        drawIcon(c, Icon::ChevronRight, nextR.cx(), nextR.cy() + dy, 20.0f,
                 can ? (switchBar ? pal_.accent : pal_.text) : pal_.textFaint);
        const std::string name = n > 0 ? config_.desktops[static_cast<size_t>(di)].name : "";
        TextStyle ns;
        ns.weight = FontWeight::SemiBold;
        ns.size = 15.0f;
        ns.color = pal_.text;
        textVC(c, cr.cx(), cr.y + 1.0f, 24.0f, ns, text_.ellipsize(cr.w - 110.0f, ns, name));
        if (n > 0) {
            const float dotW = 4.0f, activeW = 14.0f, gap = 5.0f;
            float total = 0.0f;
            for (int i = 0; i < n; ++i) total += (i == di ? activeW : dotW) + (i > 0 ? gap : 0.0f);
            float px = cr.cx() - total * 0.5f;
            const float py = cr.bottom() - 15.0f;
            for (int i = 0; i < n; ++i) {
                if (i == di) {
                    ui::roundVGrad(c, px, py, activeW, dotW, 2.0f, pal_.accent, pal_.accent2);
                    px += activeW + gap;
                } else {
                    c.fillRoundRect(px, py, dotW, dotW, 2.0f, alphaOf(pal_.text, 120));
                    px += dotW + gap;
                }
            }
        }
    } else {
        const Icon ic = screen_ == Screen::Library ? Icon::Library : Icon::Settings;
        drawIcon(c, ic, cr.x + 26.0f, cr.cy() + dy, 22.0f, pal_.accent);
        TextStyle ts;
        ts.weight = FontWeight::SemiBold;
        ts.size = 15.5f;
        ts.color = pal_.text;
        const std::string title = screen_ == Screen::Library ? tr("Библиотека", "Library") : tr("Настройки", "Settings");
        textVL(c, cr.x + 46.0f, cr.y + dy, cr.h, ts, text_.ellipsize(cr.w - 158.0f, ts, title));
        TextStyle ss;
        ss.weight = FontWeight::Medium;
        ss.size = 12.0f;
        ss.color = pal_.textDim;
        std::string sub;
        if (screen_ == Screen::Library) sub = objectCountText(static_cast<int>(items_.size()), ru());
        else sub = settingSectionName(settingsSection_, ru());
        textVR(c, cr.right() - 15.0f, cr.y + dy, cr.h, ss, text_.ellipsize(94.0f, ss, sub));
    }

    // Time + date: passive readout (no fake button affordance).
    if (pal_.chrome == ThemeChrome::Win98) drawGlass(c, 972.0f, 16.0f, 144.0f, 44.4f, 0.0f, false, false);
    TextStyle ts;
    ts.weight = FontWeight::SemiBold;
    ts.size = 15.5f;
    ts.color = pal_.text;
    textVL(c, 986.0f, 14.0f + dy, 48.0f, ts, formatTime(now_, false));
    TextStyle dt;
    dt.weight = FontWeight::Regular;
    dt.size = 11.5f;
    dt.color = pal_.textDim;
    textVR(c, 1102.0f, 14.0f + dy, 48.0f, dt, formatDateShort(now_));

    // System status: passive readout.
    if (pal_.chrome == ThemeChrome::Win98) drawGlass(c, 1124.0f, 16.0f, 132.0f, 44.0f, 0.0f, false, false);
    const float sy = 38.0f + dy;
    const RGBA wifiCol = sysInfo_.netConnected ? pal_.accent : pal_.textFaint;
    drawIcon(c, Icon::Wifi, 1150.0f, sy, 24.0f, wifiCol);
    if (sysInfo_.netKnown && !sysInfo_.netConnected)
        c.line(1141.0f, sy + 11.0f, 1159.0f, sy - 11.0f, 1.9f, pal_.danger);
    drawBatteryGlyph(c, 1168.0f, sy, 1.2f, sysInfo_.batteryKnown, sysInfo_.batteryPercent, sysInfo_.charging);
    TextStyle ps;
    ps.weight = FontWeight::SemiBold;
    ps.size = 14.2f;
    ps.color = sysInfo_.batteryKnown ? pal_.text : pal_.textFaint;
    const std::string pct = sysInfo_.batteryKnown
                                ? std::to_string(std::clamp(sysInfo_.batteryPercent, 0, 100)) + "%"
                                : "—";
    textVL(c, 1214.0f, 14.0f + dy, 48.0f, ps, pct);
}

void App::addTopBarHits() {
    const RectF prof = ui_layout::topProfileHit();
    addHit("top:profile", prof.x, prof.y, prof.w, prof.h);
    for (int i = 0; i < 3; ++i) {
        const RectF qr = ui_layout::topQuickHit(i);
        static const char *acts[3] = {"top:gallery", "top:pads", "top:settings"};
        addHit(acts[i], qr.x, qr.y, qr.w, qr.h);
    }
    if (screen_ == Screen::Desktop) {
        const RectF center = ui_layout::topCenterHit();
        addHit("top:deskpill", center.x + 44.0f, center.y, center.w - 88.0f, center.h);
        const RectF prev = ui_layout::topPrevHit(), next = ui_layout::topNextHit();
        addHit("top:prevdesk", prev.x, prev.y, prev.w, prev.h);
        addHit("top:nextdesk", next.x, next.y, next.w, next.h);
    }
}

void App::drawTopBarCached(Canvas &c) {
    std::string key;
    key.reserve(192);
    key += std::to_string(static_cast<int>(screen_));
    key += '|';
    key += config_.theme;
    key += '|';
    key += config_.accent;
    key += '|';
    key += config_.language;
    key += '|';
    key += config_.selectedProfileUid;
    if (const ConsoleProfile *sp = selectedProfile()) {
        key += '|';
        key += sp->nickname;
        key += sp->avatarValid ? "|a1" : "|a0";
    }
    key += '|';
    key += formatTime(now_, false);
    key += '|';
    key += formatDateShort(now_);
    key += now_.valid ? "|1" : "|0";
    key += sysInfo_.netKnown ? "|n1" : "|n0";
    key += sysInfo_.netConnected ? "|c1" : "|c0";
    key += sysInfo_.batteryKnown ? "|b1" : "|b0";
    key += '|';
    key += std::to_string(sysInfo_.batteryPercent);
    key += sysInfo_.charging ? "|ch1" : "|ch0";
    if (screen_ == Screen::Desktop) {
        key += '|';
        key += std::to_string(config_.activeDesktop);
        key += '|';
        key += std::to_string(config_.desktops.size());
        if (!config_.desktops.empty()) {
            const int di = std::clamp(config_.activeDesktop, 0,
                                      static_cast<int>(config_.desktops.size()) - 1);
            key += '|';
            key += config_.desktops[static_cast<size_t>(di)].name;
        }
    } else if (screen_ == Screen::Library) {
        key += '|';
        key += std::to_string(items_.size());
    } else {
        key += '|';
        key += std::to_string(settingsSection_);
    }
    key += (overlay_ == Overlay::None) ? "|on" : "|ov";
    if (!topbarCacheValid_ || topbarCacheKey_ != key || topbarCache_.w != c.w) {
        if (topbarCache_.w != c.w || topbarCache_.h != 112) topbarCache_.resize(c.w, 112);
        topbarCache_.clear(RGBA{0, 0, 0, 0});
        drawTopBar(topbarCache_);
        topbarCacheKey_ = key;
        topbarCacheValid_ = true;
    }
    c.blit(topbarCache_, 0.0f, 0.0f, 1.0f);
    if (focusArea_ == FocusArea::TopBar && overlay_ == Overlay::None) {
        const auto items = topBarFocusItems();
        if (!items.empty()) {
            const int idx = std::clamp(topBarFocus_, 0, static_cast<int>(items.size()) - 1);
            const std::string &act = items[static_cast<size_t>(idx)];
            const RectF r = topBarItemRect(act);
            const float fp = focusPhase();
            float rad = 20.0f;
            if (act == "top:deskpill" || act == "top:profile") rad = 22.0f;
            else if (act == "top:prevdesk" || act == "top:nextdesk") rad = 17.0f;
            drawSelectionGlow(c, r, rad, pal_.accent, pal_.accent2, std::max(0.30f, fp), 11.0f);
        }
    }
    addTopBarHits();
}

// ---------------------------------------------------------------------------
// Dock
// ---------------------------------------------------------------------------

void App::drawDock(Canvas &c) {
    struct Tab {
        const char *ru;
        const char *en;
        Icon icon;
        const char *action;
    };
    static const Tab tabs[4] = {
        {"Стол", "Desktop", Icon::Home, "dock:desktop"},
        {"Библиотека", "Library", Icon::Library, "dock:library"},
        {"Столы", "Desktops", Icon::Layers, "dock:desktops"},
        {"Инструменты", "Tools", Icon::More, "dock:tools"},
    };
    const RectF panel = ui_layout::dockPanel();
    const bool switchDock = pal_.chrome == ThemeChrome::SwitchHome;
    if (!switchDock) drawGlass(c, panel.x, panel.y, panel.w, panel.h, 23.0f, false, true);
    const bool toolsOverlay = overlay_ == Overlay::Tools || overlay_ == Overlay::QuickSettings ||
                              overlay_ == Overlay::AddWidgets || overlay_ == Overlay::Power ||
                              overlay_ == Overlay::Diagnostics || overlay_ == Overlay::MenuSetup;
    for (int i = 0; i < 4; ++i) {
        bool active = false;
        if (i == 0) active = (screen_ == Screen::Desktop && overlay_ == Overlay::None);
        else if (i == 1) active = (screen_ == Screen::Library && overlay_ == Overlay::None);
        else if (i == 2) active = (overlay_ == Overlay::DesktopManager);
        else if (i == 3) active = toolsOverlay;
        const RectF tab = ui_layout::dockTab(i);
        const RectF hit = ui_layout::dockTabHit(i);
        const float gcy = tab.cy();
        const std::string label = ru() ? tabs[i].ru : tabs[i].en;
        TextStyle ts;
        ts.weight = active ? FontWeight::SemiBold : FontWeight::Medium;
        ts.size = 13.6f;
        const float tw = text_.width(ts, label);
        if (switchDock) {
            // Flat circular icons with an accent ring on the active one (no panel).
            const float groupW = 38.0f + 9.0f + tw;
            const float gx = tab.x + (tab.w - groupW) * 0.5f;
            const float bcx = gx + 19.0f;
            if (active) {
                c.fillCircle(bcx, gcy, 19.0f, rgba255(54, 54, 56, 238));
                c.strokeCircle(bcx, gcy, 19.0f, 2.2f, pal_.accent);
                drawIcon(c, tabs[i].icon, bcx, gcy, 17.5f, rgb(255, 255, 255));
                ts.color = rgb(255, 255, 255);
            } else {
                c.fillCircle(bcx, gcy, 19.0f, rgba255(50, 50, 52, 210));
                c.strokeCircle(bcx, gcy, 19.0f, 1.0f, alphaOf(rgb(255, 255, 255), 40));
                drawIcon(c, tabs[i].icon, bcx, gcy, 17.5f, pal_.textDim);
                ts.color = pal_.textDim;
            }
            textVL(c, gx + 47.0f, tab.y, tab.h, ts, label);
            if (focusArea_ == FocusArea::Dock && dockFocus_ == i && overlay_ == Overlay::None) {
                if (!active) c.fillRoundRect(tab.x + 2.0f, tab.y, tab.w - 4.0f, tab.h, 18.0f, alphaOf(pal_.text, 16));
                c.strokeRoundRect(tab.x + 1.0f, tab.y, tab.w - 2.0f, tab.h, 21.0f, 2.2f, pal_.accent);
            }
            addHit(tabs[i].action, hit.x, hit.y, hit.w, hit.h);
            continue;
        }
        const float groupW = 18.0f + 8.0f + tw;
        const float gx = tab.x + (tab.w - groupW) * 0.5f;
        if (active) {
            if (!gUiStyle.noShadows) {
                c.softShadow(tab.x, tab.y + 2.0f, tab.w, tab.h, tab.h * 0.5f, 12.0f, 2.0f, alphaOf(pal_.accent, 68));
            }
            if (pal_.chrome == ThemeChrome::Win98) {
                // Classic beveled selected button: accent face with light/dark edges.
                c.fillRect(tab.x, tab.y, tab.w, tab.h, pal_.accent);
                c.fillRect(tab.x, tab.y, tab.w, 1.5f, rgba255(255, 255, 255, 130));
                c.fillRect(tab.x, tab.y, 1.5f, tab.h, rgba255(255, 255, 255, 130));
                c.fillRect(tab.x, tab.bottom() - 1.5f, tab.w, 1.5f, rgba255(0, 0, 0, 150));
                c.fillRect(tab.right() - 1.5f, tab.y, 1.5f, tab.h, rgba255(0, 0, 0, 150));
            } else {
                ui::roundVGrad(c, tab.x, tab.y, tab.w, tab.h, tab.h * 0.5f, pal_.accent, pal_.accent2);
                if (pal_.chrome != ThemeChrome::PSP) {
                    c.strokeRoundRect(tab.x + 0.5f, tab.y + 0.5f, tab.w - 1.0f, tab.h - 1.0f, tab.h * 0.5f - 0.5f,
                                      1.0f, alphaOf(rgb(255, 255, 255), 68));
                }
            }
            drawIcon(c, tabs[i].icon, gx + 9.0f, gcy, 17.5f, pal_.onAccent);
            ts.color = pal_.onAccent;
            textVL(c, gx + 26.0f, tab.y, tab.h, ts, label);
        } else {
            drawIcon(c, tabs[i].icon, gx + 9.0f, gcy, 17.5f, pal_.textDim);
            ts.color = pal_.textDim;
            textVL(c, gx + 26.0f, tab.y, tab.h, ts, label);
        }
        if (focusArea_ == FocusArea::Dock && dockFocus_ == i && overlay_ == Overlay::None) {
            if (!active) c.fillRoundRect(tab.x, tab.y, tab.w, tab.h, tab.h * 0.5f, alphaOf(pal_.text, pal_.dark ? 18 : 22));
            if (!gUiStyle.noShadows)
                c.strokeRoundRect(tab.x - 1.0f, tab.y - 1.0f, tab.w + 2.0f, tab.h + 2.0f, tab.h * 0.5f + 1.0f, 2.2f,
                                  pal_.accent);
            else
                c.strokeRoundRect(tab.x - 1.0f, tab.y - 1.0f, tab.w + 2.0f, tab.h + 2.0f, tab.h * 0.5f + 1.0f, 2.2f,
                                  pal_.accent);
        }
        addHit(tabs[i].action, hit.x, hit.y, hit.w, hit.h);
    }
}

// ---------------------------------------------------------------------------
// Hints & toast
// ---------------------------------------------------------------------------

void App::drawHints(Canvas &c, const std::vector<HintItem> &left, const std::vector<HintItem> &right) {
    // Modal overlays cover the screen and carry their own cues; page hints would be stale there.
    if (launching_ || overlay_ != Overlay::None || !config_.showKeyHints) return;
    const float y = 691.0f;
    const float h = 25.0f;
    // Left group.
    std::vector<std::pair<const HintItem *, float>> leftVisible;
    float leftTotal = 0.0f;
    for (const HintItem &hint : left) {
        const float w = keyHintWidth(hint.key, hint.label);
        if (24.0f + leftTotal + w > 820.0f) break;
        leftVisible.push_back({&hint, w});
        leftTotal += w + 16.0f;
    }
    if (!leftVisible.empty()) {
        const float groupW = leftTotal - 16.0f;
        drawGlass(c, 16.0f, y - 4.0f, groupW + 16.0f, h + 2.0f, 13.5f, false, true);
        float x = 24.0f;
        for (const auto &entry : leftVisible) {
            drawKeyHint(c, x, y, entry.first->key, entry.first->label);
            x += entry.second + 16.0f;
        }
    }
    // Right group right-aligned.
    float total = 0.0f;
    for (size_t i = 0; i < right.size(); ++i) total += keyHintWidth(right[i].key, right[i].label) + (i ? 16.0f : 0.0f);
    if (total > 0.0f) {
        const float rx0 = kW - 24.0f - total;
        drawGlass(c, rx0 - 8.0f, y - 4.0f, total + 16.0f, h + 2.0f, 13.5f, false, true);
        float rx = rx0;
        for (const HintItem &hint : right) {
            drawKeyHint(c, rx, y, hint.key, hint.label);
            rx += keyHintWidth(hint.key, hint.label) + 16.0f;
        }
    }
}

void App::drawToast(Canvas &c) {
    if (!toast_.active || toast_.text.empty()) return;
    float t = toast_.age;
    float a = 1.0f;
    if (config_.animations) {
        const float fadeIn = 0.16f, fadeOut = 0.24f;
        if (t < fadeIn) a = ui::smooth01(t / fadeIn);
        else if (t > toast_.ttl - fadeOut) a = ui::smooth01((toast_.ttl - t) / fadeOut);
        a = std::clamp(a, 0.0f, 1.0f);
    }
    if (a <= 0.01f) return;

    TextStyle ts;
    ts.weight = FontWeight::Medium;
    ts.size = 15.0f;
    std::string label = toast_.text;
    const float maxW = 760.0f;
    ts.color = pal_.text;
    float tw = text_.width(ts, label);
    if (tw > maxW - 60.0f) {
        label = text_.ellipsize(maxW - 60.0f, ts, label);
        tw = text_.width(ts, label);
    }
    float w = tw + 64.0f, h = 38.0f;
    float x = 640.0f - w * 0.5f;
    float y = 578.0f - (config_.animations ? (1.0f - a) * 8.0f : 0.0f);
    RGBA sh = pal_.shadow;
    sh.a = static_cast<uint8_t>(sh.a * a);
    c.softShadow(x, y + 6.0f, w, h, 19.0f, 18.0f, 2.0f, sh);
    RGBA base = pal_.glassStrong;
    base.a = static_cast<uint8_t>(base.a * a);
    RGBA top = mixc(base, rgb(255, 255, 255), 0.09f);
    top.a = base.a;
    RGBA bottom = mixc(base, rgb(0, 0, 0), 0.16f);
    bottom.a = base.a;
    ui::roundVGrad(c, x, y, w, h, 19.0f, top, bottom);
    RGBA border = toast_.kind == 1 ? pal_.success : (toast_.kind == 2 ? pal_.danger : rgba255(255, 255, 255, 86));
    RGBA bcol = border;
    bcol.a = static_cast<uint8_t>(border.a * a);
    c.strokeRoundRect(x + 1.0f, y + 1.0f, w - 2.0f, h - 2.0f, 18.0f, 1.6f, bcol);
    c.fillCircle(x + 23.0f, y + h * 0.5f, 4.2f, bcol);
    ts.color.a = static_cast<uint8_t>(255.0f * a);
    textVL(c, x + 36.0f, y, h, ts, label);
}

// ---------------------------------------------------------------------------
// Frame rendering
// ---------------------------------------------------------------------------

void App::render(Canvas &canvas) {
    const bool trace = renderTrace_;
    hits_.clear();
    if (locked_) {
        drawLockScreen(canvas);
        canvasHoldsLockFrame_ = true;
        if (trace) {
            LOG_INFO("render: lock screen complete hits=%zu", hits_.size());
            renderTrace_ = false;
        }
        return;
    }
    canvasHoldsLockFrame_ = false;
    if (screen_ == Screen::Desktop) {
        renderDesktop(canvas); // handles cached background + cards
    } else {
        drawBackground(canvas);
        if (screen_ == Screen::Library) renderLibrary(canvas);
        else renderSettings(canvas);
    }
    if (trace) LOG_INFO("render: screen done");
    drawTopBarCached(canvas);
    if (trace) LOG_INFO("render: top bar done");
    drawDock(canvas);
    if (trace) LOG_INFO("render: dock done");
    renderOverlays(canvas);
    if (trace) LOG_INFO("render: overlays done");
    // Toasts stay visible over the desktop manager (e.g. "Desktop added"), but modal dialogs,
    // menus and the launching screen should stay clean.
    if (overlay_ == Overlay::None || overlay_ == Overlay::DesktopManager) drawToast(canvas);
    if (trace) LOG_INFO("render: toast done");
    if (launching_ || overlay_ == Overlay::Launching) drawLaunchingOverlay(canvas);
    if (trace) {
        LOG_INFO("render: first frame complete hits=%zu", hits_.size());
        renderTrace_ = false;
    }
}
