#include "app.h"
#include "icons.h"
#include "log.h"
#include "ui_draw.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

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
    if (key == "A") return pal_.accent;
    if (key == "B") return pal_.danger;
    if (key == "X") return rgb(98, 184, 255);
    if (key == "Y") return pal_.warning;
    return rgba255(255, 255, 255, 36);
}

float App::keyHintWidth(const std::string &key, const std::string &label) const {
    TextStyle ks;
    ks.weight = FontWeight::Bold;
    ks.size = 11.0f;
    float kw = std::max(22.0f, text_.width(ks, key) + 12.0f);
    TextStyle ls;
    ls.size = 13.0f;
    return kw + 6.0f + text_.width(ls, label);
}

void App::drawKeyHint(Canvas &c, float x, float y, const std::string &key, const std::string &label) {
    TextStyle ks;
    ks.weight = FontWeight::Bold;
    ks.size = 11.0f;
    float kw = std::max(22.0f, text_.width(ks, key) + 12.0f);
    float kh = 22.0f;
    RGBA bg = keyColor(key);
    bool colored = key == "A" || key == "B" || key == "X" || key == "Y";
    c.fillRoundRect(x, y, kw, kh, 6.0f, bg);
    c.strokeRoundRect(x + 0.5f, y + 0.5f, kw - 1.0f, kh - 1.0f, 5.5f, 1.1f,
                      colored ? alphaOf(rgb(255, 255, 255), 70) : alphaOf(rgb(255, 255, 255), 70));
    RGBA ink = colored ? (key == "B" ? rgb(34, 8, 12) : pal_.onAccent) : pal_.text;
    ks.color = ink;
    textVC(c, x + kw * 0.5f, y, kh, ks, key);
    TextStyle ls;
    ls.size = 13.0f;
    ls.color = pal_.textDim;
    textVL(c, x + kw + 6.0f, y, kh, ls, label);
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
    const std::string cacheKey = wpTo_ + "|" + config_.theme;
    if (wpFade_ >= 1.0f) {
        if (!bgCacheValid_ || bgCache_.w != c.w || bgCache_.h != c.h || bgCacheKey_ != cacheKey) {
            bgCache_.resize(c.w, c.h);
            drawWallpaper(bgCache_, wpTo_, 0, 0, kW, kH, 1.0f);
            // Legibility scrims for the top bar and the dock area.
            bgCache_.fillVGradient(0, 0, kW, 118, topScrim, withAlpha(topScrim, 0));
            bgCache_.fillVGradient(0, 548, kW, 172, withAlpha(bottomScrim, 0), bottomScrim);
            bgCacheKey_ = cacheKey;
            bgCacheValid_ = true;
        }
        if (c.w == bgCache_.w && c.h == bgCache_.h) {
            std::memcpy(c.px.data(), bgCache_.px.data(), c.px.size() * sizeof(RGBA));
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
    const bool bareBar = switchBar || macBar;
    if (macBar) {
        // Full-width macOS menu bar: translucent light strip with a hairline and soft edge shadow.
        c.fillRect(0.0f, 0.0f, kW, 62.0f, rgba255(248, 249, 252, 216));
        c.fillRect(0.0f, 62.0f, kW, 1.0f, rgba255(0, 0, 0, 30));
        c.fillVGradient(0.0f, 63.0f, kW, 8.0f, rgba255(0, 0, 0, 24), rgba255(0, 0, 0, 0));
    }
    // Profile chip on the left (replaces the old DeskNX brand pill).
    if (!bareBar) drawGlass(c, 24.0f, 14.0f, 214.0f, 48.0f, 24.0f, false, true);
    const ConsoleProfile *sp = selectedProfile();
    const float ax = 50.0f, ay = 38.0f;
    if (sp) {
        if (sp->avatarValid && sp->avatar.valid()) {
            c.drawImageCover(sp->avatar, ax - 16.0f, ay - 16.0f, 32.0f, 32.0f, 16.0f, 1.0f);
            c.strokeCircle(ax, ay, 17.0f, 1.8f, alphaOf(pal_.accent, 185));
            c.strokeCircle(ax, ay, 18.3f, 1.0f, alphaOf(pal_.text, 42));
        } else {
            ui::roundVGrad(c, ax - 16.0f, ay - 16.0f, 32.0f, 32.0f, 16.0f, pal_.accent, pal_.accent2);
            c.strokeCircle(ax, ay, 17.0f, 1.5f, alphaOf(rgb(255, 255, 255), 96));
            std::string initial = "?";
            auto cps = utf8Decode(sp->nickname);
            if (!cps.empty()) {
                uint32_t cp = cps.front();
                if (cp >= 'a' && cp <= 'z') cp = cp - 'a' + 'A';
                else if (cp >= 0x0430 && cp <= 0x044F) cp = cp - 0x0430 + 0x0410;
                initial = utf8Encode(cp);
            }
            TextStyle its{FontWeight::Bold, 14.5f, pal_.onAccent};
            textVC(c, ax, ay - 10.5f, 21.0f, its, initial);
        }
        TextStyle ps;
        ps.weight = FontWeight::SemiBold;
        ps.size = 14.5f;
        ps.color = pal_.text;
        textVL(c, 74.0f, 14.0f, 48.0f, ps, text_.ellipsize(124.0f, ps, sp->nickname));
    } else {
        c.fillCircle(ax, ay, 16.0f, alphaOf(pal_.textDim, 60));
        drawIcon(c, Icon::Sparkles, ax, ay, 17.0f, pal_.textDim);
        TextStyle ps{FontWeight::Medium, 14.0f, pal_.textDim};
        textVL(c, 74.0f, 14.0f, 48.0f, ps, tr("Профиль", "Profile"));
    }
    drawIcon(c, Icon::ChevronDown, 218.0f, 38.0f, 13.0f, alphaOf(pal_.textDim, 190));

    // Quick shortcuts on the right: system gallery, controllers, DeskNX settings.
    // Round glass buttons with a tinted icon disc; the active one becomes a solid accent pill.
    const Icon toolIcons[3] = {Icon::Folder, Icon::Gamepad, Icon::Settings};
    for (int i = 0; i < 3; ++i) {
        const float bx = 800.0f + static_cast<float>(i) * 52.0f;
        const float cxq = bx + 22.0f, cyq = 38.0f;
        const bool active = (i == 2 && screen_ == Screen::Settings && overlay_ == Overlay::None);
        if (active) {
            if (bareBar) {
                // Switch: flat accent circle; macOS: accent-filled menu-bar item.
                c.fillCircle(cxq, cyq, switchBar ? 21.0f : 19.0f, pal_.accent);
                if (switchBar) c.strokeCircle(cxq, cyq, 21.0f, 1.2f, alphaOf(rgb(255, 255, 255), 110));
            } else {
                if (!gUiStyle.noShadows)
                    c.softShadow(bx, 17.0f, 44.0f, 44.0f, 22.0f, 14.0f, 2.0f, alphaOf(pal_.accent, 92));
                ui::roundVGrad(c, bx, 16.0f, 44.0f, 44.0f, 22.0f, pal_.accent, pal_.accent2);
                if (pal_.chrome != ThemeChrome::Win98 && pal_.chrome != ThemeChrome::PSP) {
                    c.strokeRoundRect(bx + 0.5f, 16.5f, 43.0f, 43.0f, 21.5f, 1.0f, alphaOf(rgb(255, 255, 255), 92));
                    ui::roundVGrad(c, bx + 2.0f, 18.0f, 40.0f, 19.0f, 19.0f, alphaOf(rgb(255, 255, 255), 48),
                                   alphaOf(rgb(255, 255, 255), 0), 0.0f, 1.0f);
                }
            }
            drawIcon(c, toolIcons[i], cxq, cyq, 21.0f, pal_.onAccent);
        } else if (macBar) {
            // Bare monochrome menu-bar glyph.
            drawIcon(c, toolIcons[i], cxq, cyq, 19.0f, pal_.text);
        } else if (switchBar) {
            // Flat dark circular button, no pill or shadow.
            c.fillCircle(cxq, cyq, 20.0f, rgba255(54, 54, 56, 232));
            c.strokeCircle(cxq, cyq, 20.0f, 1.0f, alphaOf(rgb(255, 255, 255), 46));
            drawIcon(c, toolIcons[i], cxq, cyq, 19.0f, pal_.text);
        } else {
            drawGlass(c, bx, 16.0f, 44.0f, 44.0f, 22.0f, false, true);
            if (!pal_.retroBevel) {
                c.fillCircle(cxq, cyq, 15.0f, alphaOf(pal_.text, pal_.dark ? 18 : 24));
                c.strokeCircle(cxq, cyq, 15.0f, 1.0f, alphaOf(pal_.text, 38));
            }
            drawIcon(c, toolIcons[i], cxq, cyq, 20.0f, pal_.text);
        }
    }

    // Center pill: desktop switcher on the desktop, section title elsewhere.
    const float cx = kW * 0.5f, pillW = 280.0f, pillX = cx - pillW * 0.5f, pillY = 13.0f, pillH = 50.0f;
    if (!bareBar) drawGlass(c, pillX, pillY, pillW, pillH, 25, false, true);
    if (screen_ == Screen::Desktop) {
        const int n = static_cast<int>(config_.desktops.size());
        const int di = std::clamp(config_.activeDesktop, 0, std::max(0, n - 1));
        for (int side = 0; side < 2; ++side) {
            const float bx = side == 0 ? pillX + 24.0f : pillX + pillW - 24.0f;
            const float by = pillY + pillH * 0.5f;
            const bool can = n > 1;
            if (switchBar) {
                c.fillCircle(bx, by, 15.0f, rgba255(54, 54, 56, 220));
                c.strokeCircle(bx, by, 15.0f, 1.0f, alphaOf(rgb(255, 255, 255), 46));
            } else if (!macBar) {
                c.fillCircle(bx, by, 15.0f, alphaOf(pal_.accent, can ? 34 : 14));
                c.strokeCircle(bx, by, 15.0f, 1.2f, alphaOf(pal_.accent, can ? 130 : 44));
            }
            drawIcon(c, side == 0 ? Icon::ChevronLeft : Icon::ChevronRight, bx, by, macBar ? 18.0f : 16.0f,
                     can ? (switchBar ? pal_.accent : pal_.text) : pal_.textFaint);
        }
        const std::string name = n > 0 ? config_.desktops[static_cast<size_t>(di)].name : "";
        TextStyle ns;
        ns.weight = FontWeight::SemiBold;
        ns.size = 15.0f;
        ns.color = pal_.text;
        const float maxNameW = pillW - 104.0f;
        textVC(c, cx, pillY + 3.0f, 26.0f, ns, text_.ellipsize(maxNameW, ns, name));
        if (n > 0) {
            const float dotW = 4.0f, activeW = 14.0f, gap = 5.0f;
            float total = 0.0f;
            for (int i = 0; i < n; ++i) total += (i == di ? activeW : dotW) + (i > 0 ? gap : 0.0f);
            float px = cx - total * 0.5f;
            const float py = pillY + 38.0f;
            for (int i = 0; i < n; ++i) {
                if (i == di) {
                    if (bareBar) c.fillRoundRect(px, py, activeW, dotW, 2.0f, pal_.accent);
                    else ui::roundVGrad(c, px, py, activeW, dotW, 2.0f, pal_.accent, pal_.accent2);
                    px += activeW + gap;
                } else {
                    c.fillRoundRect(px, py, dotW, dotW, 2.0f, alphaOf(pal_.text, macBar ? 140 : 110));
                    px += dotW + gap;
                }
            }
        }
    } else {
        const Icon ic = screen_ == Screen::Library ? Icon::Library : Icon::Settings;
        drawIcon(c, ic, pillX + 30.0f, pillY + pillH * 0.5f, 20.0f, pal_.accent);
        TextStyle ts;
        ts.weight = FontWeight::SemiBold;
        ts.size = 16.0f;
        ts.color = pal_.text;
        textVL(c, pillX + 50.0f, pillY, pillH, ts,
               screen_ == Screen::Library ? tr("Библиотека", "Library") : tr("Настройки", "Settings"));
        TextStyle ss;
        ss.weight = FontWeight::Medium;
        ss.size = 12.0f;
        ss.color = pal_.textDim;
        std::string sub;
        if (screen_ == Screen::Library) sub = objectCountText(static_cast<int>(items_.size()), ru());
        else sub = settingSectionName(settingsSection_, ru());
        textVR(c, pillX + pillW - 16.0f, pillY, pillH, ss, text_.ellipsize(84.0f, ss, sub));
    }

    // Time + date pill.
    if (!bareBar) drawGlass(c, 970.0f, 14.0f, 148.0f, 48.0f, 24.0f, false, true);
    TextStyle ts;
    ts.weight = FontWeight::SemiBold;
    ts.size = 15.5f;
    ts.color = pal_.text;
    textVL(c, 986.0f, 14.0f, 48.0f, ts, formatTime(now_, false));
    TextStyle dt;
    dt.weight = FontWeight::Regular;
    dt.size = 11.5f;
    dt.color = pal_.textDim;
    textVR(c, 1102.0f, 14.0f, 48.0f, dt, formatDateShort(now_));

    // System status pill.
    if (!bareBar) drawGlass(c, 1130.0f, 14.0f, 126.0f, 48.0f, 24.0f, false, true);
    const float sy = 38.0f;
    const RGBA wifiCol = sysInfo_.netConnected ? pal_.accent : pal_.textFaint;
    drawIcon(c, Icon::Wifi, 1152.0f, sy, 21.0f, wifiCol);
    if (sysInfo_.netKnown && !sysInfo_.netConnected) c.line(1144.0f, sy + 10.0f, 1160.0f, sy - 10.0f, 1.8f, pal_.danger);
    drawBatteryGlyph(c, 1170.0f, sy, 1.0f, sysInfo_.batteryKnown, sysInfo_.batteryPercent, sysInfo_.charging);
    TextStyle ps;
    ps.weight = FontWeight::SemiBold;
    ps.size = 13.5f;
    ps.color = sysInfo_.batteryKnown ? pal_.text : pal_.textFaint;
    const std::string pct = sysInfo_.batteryKnown
                                ? std::to_string(std::clamp(sysInfo_.batteryPercent, 0, 100)) + "%"
                                : "—";
    textVL(c, 1210.0f, 14.0f, 48.0f, ps, pct);
}

void App::addTopBarHits() {
    addHit("top:profile", 24.0f, 14.0f, 214.0f, 48.0f);
    addHit("top:gallery", 800.0f, 16.0f, 44.0f, 44.0f);
    addHit("top:pads", 852.0f, 16.0f, 44.0f, 44.0f);
    addHit("top:settings", 904.0f, 16.0f, 44.0f, 44.0f);
    if (screen_ == Screen::Desktop) {
        const float pillW = 280.0f, pillH = 50.0f, pillY = 13.0f;
        const float pillX = kW * 0.5f - pillW * 0.5f;
        addHit("top:deskpill", pillX + 44.0f, pillY, pillW - 88.0f, pillH);
        for (int side = 0; side < 2; ++side) {
            const float bx = side == 0 ? pillX + 24.0f : pillX + pillW - 24.0f;
            const float by = pillY + pillH * 0.5f;
            addHit(side == 0 ? "top:prevdesk" : "top:nextdesk", bx - 20.0f, by - 20.0f, 40.0f, 40.0f);
        }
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
            float rad = 16.0f;
            if (act == "top:deskpill" || act == "top:profile") rad = 25.0f;
            else if (act == "top:prevdesk" || act == "top:nextdesk") rad = 20.0f;
            c.softShadow(r.x - 1.0f, r.y - 1.0f, r.w + 2.0f, r.h + 2.0f, rad, 12.0f, 2.0f,
                         alphaOf(pal_.accent, static_cast<uint8_t>(std::clamp(130.0f * fp, 0.0f, 255.0f))));
            c.strokeRoundRect(r.x - 1.0f, r.y - 1.0f, r.w + 2.0f, r.h + 2.0f, rad, 2.2f, pal_.accent);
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
    const float tabW = 124.0f, gap = 4.0f, padX = 10.0f, h = 50.0f;
    const float w = 4.0f * tabW + 3.0f * gap + 2.0f * padX;
    const float x = (kW - w) * 0.5f, y = 634.0f;
    const bool switchDock = pal_.chrome == ThemeChrome::SwitchHome;
    if (!switchDock) drawGlass(c, x, y, w, h, 25, false, true);
    const bool toolsOverlay = overlay_ == Overlay::Tools || overlay_ == Overlay::QuickSettings ||
                              overlay_ == Overlay::AddWidgets || overlay_ == Overlay::Power ||
                              overlay_ == Overlay::Diagnostics;
    for (int i = 0; i < 4; ++i) {
        bool active = false;
        if (i == 0) active = (screen_ == Screen::Desktop && overlay_ == Overlay::None);
        else if (i == 1) active = (screen_ == Screen::Library && overlay_ == Overlay::None);
        else if (i == 2) active = (overlay_ == Overlay::DesktopManager);
        else if (i == 3) active = toolsOverlay;
        float tx = x + padX + static_cast<float>(i) * (tabW + gap);
        float ty = y + 5.0f, th = h - 10.0f;
        const std::string label = ru() ? tabs[i].ru : tabs[i].en;
        TextStyle ts;
        ts.weight = active ? FontWeight::SemiBold : FontWeight::Medium;
        ts.size = 14.0f;
        float tw = text_.width(ts, label);
        float gcy = ty + th * 0.5f;
        if (switchDock) {
            // Nintendo Switch HOME bottom row: flat circular icons with a cyan ring on the active one.
            const float groupW = 40.0f + 9.0f + tw;
            const float gx = tx + (tabW - groupW) * 0.5f;
            const float bcx = gx + 20.0f;
            if (active) {
                c.fillCircle(bcx, gcy, 20.0f, rgba255(54, 54, 56, 238));
                c.strokeCircle(bcx, gcy, 20.0f, 2.4f, pal_.accent);
                drawIcon(c, tabs[i].icon, bcx, gcy, 18.0f, rgb(255, 255, 255));
                ts.color = rgb(255, 255, 255);
            } else {
                c.fillCircle(bcx, gcy, 20.0f, rgba255(50, 50, 52, 214));
                c.strokeCircle(bcx, gcy, 20.0f, 1.0f, alphaOf(rgb(255, 255, 255), 42));
                drawIcon(c, tabs[i].icon, bcx, gcy, 18.0f, pal_.textDim);
                ts.color = pal_.textDim;
            }
            textVL(c, gx + 49.0f, ty, th, ts, label);
            if (focusArea_ == FocusArea::Dock && dockFocus_ == i && overlay_ == Overlay::None) {
                if (!active) c.fillRoundRect(tx + 2.0f, ty, tabW - 4.0f, th, 18.0f, alphaOf(pal_.text, 18));
                c.strokeRoundRect(tx + 1.5f, ty + 1.0f, tabW - 3.0f, th - 2.0f, 21.0f, 2.2f, pal_.accent);
            }
            addHit(tabs[i].action, tx, ty - 4.0f, tabW, th + 8.0f);
            continue;
        }
        float groupW = 18.0f + 8.0f + tw;
        float gx = tx + (tabW - groupW) * 0.5f;
        if (active) {
            if (!gUiStyle.noShadows)
                c.softShadow(tx, ty + 2.0f, tabW, th, th * 0.5f, 14.0f, 2.0f, alphaOf(pal_.accent, 82));
            ui::roundVGrad(c, tx, ty, tabW, th, th * 0.5f, pal_.accent, pal_.accent2);
            if (pal_.chrome != ThemeChrome::Win98 && pal_.chrome != ThemeChrome::SwitchHome &&
                pal_.chrome != ThemeChrome::PSP) {
                c.strokeRoundRect(tx + 0.5f, ty + 0.5f, tabW - 1.0f, th - 1.0f, th * 0.5f - 0.5f, 1.0f,
                                  alphaOf(rgb(255, 255, 255), 86));
                ui::roundVGrad(c, tx + 2.0f, ty + 1.5f, tabW - 4.0f, th * 0.46f, th * 0.5f - 1.5f,
                               alphaOf(rgb(255, 255, 255), 48), alphaOf(rgb(255, 255, 255), 0), 0.0f, 1.0f);
            } else if (pal_.chrome == ThemeChrome::SwitchHome) {
                c.strokeRoundRect(tx + 0.5f, ty + 0.5f, tabW - 1.0f, th - 1.0f, th * 0.5f - 0.5f, 1.0f,
                                  alphaOf(rgb(255, 255, 255), 86));
            }
            drawIcon(c, tabs[i].icon, gx + 9.0f, gcy, 18.5f, pal_.onAccent);
            ts.color = pal_.onAccent;
            textVL(c, gx + 26.0f, ty, th, ts, label);
        } else {
            drawIcon(c, tabs[i].icon, gx + 9.0f, gcy, 18.0f, pal_.textDim);
            ts.color = pal_.textDim;
            textVL(c, gx + 26.0f, ty, th, ts, label);
        }
        if (focusArea_ == FocusArea::Dock && dockFocus_ == i && overlay_ == Overlay::None) {
            if (!active) {
                c.fillRoundRect(tx, ty, tabW, th, th * 0.5f, alphaOf(pal_.text, pal_.dark ? 20 : 24));
            }
            if (!gUiStyle.noShadows)
                c.softShadow(tx - 1.0f, ty - 1.0f, tabW + 2.0f, th + 2.0f, th * 0.5f + 1.0f, 12.0f, 2.0f,
                             alphaOf(pal_.accent, 110));
            c.strokeRoundRect(tx - 1.5f, ty - 1.5f, tabW + 3.0f, th + 3.0f, th * 0.5f + 1.5f, 2.2f, pal_.accent);
        }
        addHit(tabs[i].action, tx, ty - 4.0f, tabW, th + 8.0f);
    }
}

// ---------------------------------------------------------------------------
// Hints & toast
// ---------------------------------------------------------------------------

void App::drawHints(Canvas &c, const std::vector<HintItem> &left, const std::vector<HintItem> &right) {
    // Modal overlays cover the screen and carry their own cues; page hints would be stale there.
    if (launching_ || overlay_ != Overlay::None || !config_.showKeyHints) return;
    const float y = 692.0f;
    const float h = 28.0f;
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
        drawGlass(c, 16.0f, y - 5.0f, groupW + 16.0f, h + 2.0f, 15.0f, false, true);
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
        drawGlass(c, rx0 - 8.0f, y - 5.0f, total + 16.0f, h + 2.0f, 15.0f, false, true);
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
    const float fadeIn = 0.16f, fadeOut = 0.24f;
    if (t < fadeIn) a = ui::smooth01(t / fadeIn);
    else if (t > toast_.ttl - fadeOut) a = ui::smooth01((toast_.ttl - t) / fadeOut);
    a = std::clamp(a, 0.0f, 1.0f);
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
    float y = 578.0f - (1.0f - a) * 8.0f;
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
