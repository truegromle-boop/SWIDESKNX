#include "app.h"
#include "icons.h"
#include "log.h"
#include "ui_draw.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>

namespace {
constexpr float kPi = 3.14159265358979323846f;
constexpr float kGridX = 65.0f;
constexpr float kGridY = 96.0f;
constexpr float kCellPitchX = 194.0f; // 180 + 14 gap
constexpr float kCellPitchY = 178.0f; // 164 + 14 gap

uint32_t hashStr(const std::string &s) {
    uint32_t h = 2166136261u;
    for (unsigned char ch : s) {
        h ^= ch;
        h *= 16777619u;
    }
    return h;
}

const char *weekdayName(int wday, bool ru) {
    static const char *ruWd[] = {"Воскресенье", "Понедельник", "Вторник", "Среда", "Четверг", "Пятница", "Суббота"};
    static const char *enWd[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
    int w = ((wday % 7) + 7) % 7;
    return ru ? ruWd[w] : enWd[w];
}

std::string versionText(const std::string &version) {
    if (version.empty()) return "";
    if (version[0] >= '0' && version[0] <= '9') return "v" + version;
    return version;
}

std::string cardSubtitle(const LibraryItem *it, const Card &card, bool ru) {
    (void)card;
    if (!it) return ru ? "Недоступно" : "Unavailable";
    auto join = [](const std::string &a, const std::string &b) {
        if (a.empty()) return b;
        if (b.empty()) return a;
        return a + " · " + b;
    };
    if (it->type == ObjType::Homebrew) {
        std::string s = join(it->author, versionText(it->version));
        return s.empty() ? "Homebrew" : s;
    }
    std::string s = join(it->author, versionText(it->version));
    if (!s.empty()) return s;
    return ru ? "Игра" : "Game";
}

void drawAnalogClock(Canvas &c, float cx, float cy, float rad, const DateTime &dt, RGBA ink, RGBA accent, RGBA track) {
    c.fillCircle(cx, cy, rad, alphaOf(ink, 16));
    c.strokeCircle(cx, cy, rad, 2.0f, track);
    for (int i = 0; i < 12; ++i) {
        float a = -kPi * 0.5f + static_cast<float>(i) * kPi / 6.0f;
        float inner = rad - (i % 3 == 0 ? 11.0f : 6.0f);
        c.line(cx + std::cos(a) * inner, cy + std::sin(a) * inner, cx + std::cos(a) * (rad - 2.5f),
               cy + std::sin(a) * (rad - 2.5f), i % 3 == 0 ? 2.2f : 1.2f,
               alphaMul(ink, i % 3 == 0 ? 0.75f : 0.45f));
    }
    if (!dt.valid) return;
    int h = dt.hour % 12, m = dt.minute % 60, s = dt.second % 60;
    float ma = -kPi * 0.5f + (static_cast<float>(m) + static_cast<float>(s) / 60.0f) * kPi / 30.0f;
    float ha = -kPi * 0.5f + (static_cast<float>(h) + static_cast<float>(m) / 60.0f) * kPi / 6.0f;
    float sa = -kPi * 0.5f + static_cast<float>(s) * kPi / 30.0f;
    c.line(cx, cy, cx + std::cos(ha) * rad * 0.50f, cy + std::sin(ha) * rad * 0.50f, std::max(3.0f, rad * 0.075f), ink);
    c.line(cx, cy, cx + std::cos(ma) * rad * 0.72f, cy + std::sin(ma) * rad * 0.72f, std::max(2.2f, rad * 0.05f), ink);
    c.line(cx, cy, cx + std::cos(sa) * rad * 0.78f, cy + std::sin(sa) * rad * 0.78f, 1.5f, accent);
    c.fillCircle(cx, cy, std::max(3.0f, rad * 0.065f), ink);
}

std::string ruControllersLabel(int n) {
    int m100 = n % 100, m10 = n % 10;
    if (m100 >= 11 && m100 <= 14) return "контроллеров подключено";
    if (m10 == 1) return "контроллер подключён";
    if (m10 >= 2 && m10 <= 4) return "контроллера подключено";
    return "контроллеров подключено";
}

} // namespace

// ---------------------------------------------------------------------------
// Grid geometry
// ---------------------------------------------------------------------------

RectF App::cellRect(int col, int row, int w, int h) const {
    return RectF{kGridX + static_cast<float>(col) * kCellPitchX, kGridY + static_cast<float>(row) * kCellPitchY,
                 static_cast<float>(w) * kCellPitchX - 14.0f, static_cast<float>(h) * kCellPitchY - 14.0f};
}

RectF App::cardScreenRect(const Card &card, float grow) const {
    RectF r = cellRect(card.col, card.row, card.w, card.h);
    r.x -= grow;
    r.y -= grow;
    r.w += grow * 2.0f;
    r.h += grow * 2.0f;
    return r;
}

// ---------------------------------------------------------------------------
// Covers
// ---------------------------------------------------------------------------

void App::drawVitaArtwork(Canvas &c, const RectF &r, float radius, float opacity, uint32_t seed, bool homebrew,
                          const Image *icon, WidgetKind widgetKind, bool isWidget, const std::string &style) {
    if (r.w <= 0.0f || r.h <= 0.0f || opacity <= 0.001f) return;
    const float cscale = std::max(0.05f, gUiStyle.cornerScale);
    const float rawR = std::clamp(radius * cscale, 0.0f, std::min(r.w, r.h) * 0.5f);
    static const RGBA tops[6] = {rgb(56, 154, 252), rgb(146, 96, 255), rgb(255, 114, 116),
                                 rgb(26, 176, 192), rgb(246, 158, 52), rgb(74, 108, 234)};
    static const RGBA bots[6] = {rgb(14, 78, 204), rgb(80, 40, 192), rgb(214, 54, 110),
                                 rgb(12, 104, 134), rgb(216, 86, 38), rgb(34, 44, 140)};
    RGBA top, bot, glyphCol = rgb(255, 255, 255);
    if (style == "accent") {
        top = mixc(pal_.accent, rgb(255, 255, 255), 0.14f);
        bot = mixc(pal_.accent, rgb(0, 0, 0), 0.36f);
        glyphCol = pal_.onAccent;
    } else if (style == "light") {
        top = rgb(255, 255, 255);
        bot = rgb(196, 222, 250);
        glyphCol = ui::inkDark();
    } else if (style == "dark") {
        top = rgb(62, 70, 108);
        bot = rgb(15, 19, 40);
    } else {
        const int pi = static_cast<int>(seed % 6u);
        top = tops[pi];
        bot = bots[pi];
    }
    const uint8_t bgAlpha = static_cast<uint8_t>(std::clamp(255.0f * opacity, 0.0f, 255.0f));
    if (icon && icon->valid()) {
        // Full-bleed square cover artwork: the image owns the whole tile, not
        // a small inset circle inside a mostly empty frosted card.
        ui::roundRectRaw(c, r.x, r.y, r.w, r.h, rawR, rgba255(18, 28, 66, bgAlpha));
        c.drawImageCover(*icon, r.x, r.y, r.w, r.h, radius, opacity);
    } else {
        ui::roundGradRaw(c, r.x, r.y, r.w, r.h, rawR, alphaMul(top, opacity), alphaMul(bot, opacity));
        // Full-tile LiveArea-style wave ribbons: soft diagonal bands filling the
        // card. The inner rect is safely inside the rounded corners, so no
        // clipping artifacts or circular "bubble" motifs are needed.
        const float inset = std::max(11.0f, rawR * 0.45f) + 1.0f;
        const float ix0 = r.x + inset, iy0 = r.y + inset;
        const float ix1 = r.right() - inset, iy1 = r.bottom() - inset;
        const float dx = ix1 - ix0, spanH = iy1 - iy0;
        if (dx > 4.0f && spanH > 4.0f) {
            const float slope = 0.58f;
            const float dy = slope * dx;
            auto ribbon = [&](float frac, float thick, uint8_t a) {
                const float yLeft = iy0 + frac * spanH - dy * 0.5f;
                float t0 = 0.0f, t1 = 1.0f;
                if (dy > 0.001f) {
                    const float ta = (iy0 - yLeft) / dy, tb = (iy1 - yLeft) / dy;
                    t0 = std::max(t0, std::min(ta, tb));
                    t1 = std::min(t1, std::max(ta, tb));
                } else if (yLeft < iy0 || yLeft > iy1) {
                    return;
                }
                if (t1 - t0 <= 0.02f) return;
                const float ax = ix0 + dx * t0, ay = yLeft + dy * t0;
                const float bx = ix0 + dx * t1, by = yLeft + dy * t1;
                const float fade = std::clamp(opacity, 0.0f, 1.0f);
                c.line(ax, ay, bx, by, thick, rgba255(255, 255, 255, static_cast<uint8_t>(static_cast<float>(a) * fade)));
            };
            ribbon(0.18f, std::max(4.0f, rawR * 0.62f), 20);
            ribbon(0.42f, std::max(2.0f, rawR * 0.16f), 34);
            ribbon(0.64f, std::max(5.0f, rawR * 0.72f), 16);
            ribbon(0.84f, std::max(2.0f, rawR * 0.12f), 28);
        }
        // Large type-specific glyph fills the tile (no enclosing disc).
        const float m = std::min(r.w, r.h);
        const float gcx = r.x + r.w * 0.5f, gcy = r.y + r.h * 0.43f;
        const RGBA gcol = alphaMul(glyphCol, opacity);
        if (isWidget) {
            drawWidgetGlyph(c, widgetKind, gcx, gcy, m * 0.48f, gcol);
        } else if (homebrew) {
            TextStyle nts{FontWeight::Bold, std::clamp(m * 0.23f, 15.0f, 62.0f), gcol};
            textVC(c, gcx, gcy - m * 0.28f, m * 0.56f, nts, "NRO");
        } else {
            drawIcon(c, Icon::Gamepad, gcx, gcy, m * 0.46f, gcol);
        }
    }
    // Glass sheen clipped to the tile, then crisp glossy rim.
    ui::roundGradRaw(c, r.x, r.y, r.w, r.h, rawR, rgba255(255, 255, 255, static_cast<uint8_t>(32.0f * opacity)),
                     rgba255(255, 255, 255, 0), 0.0f, 0.40f);
    ui::roundStrokeRaw(c, r.x + 1.0f, r.y + 1.0f, r.w - 2.0f, r.h - 2.0f, std::max(0.0f, rawR - 1.0f), 1.6f,
                       rgba255(255, 255, 255, static_cast<uint8_t>(190.0f * opacity)));
    ui::roundStrokeRaw(c, r.x + 2.5f, r.y + 2.5f, r.w - 5.0f, r.h - 5.0f, std::max(0.0f, rawR - 2.5f), 1.0f,
                       rgba255(8, 16, 48, static_cast<uint8_t>(34.0f * opacity)));
}

void App::drawFallbackCover(Canvas &c, const Card &card, const RectF &r, float radius, float opacity, bool compact) {
    const uint32_t hsh = hashStr(card.itemId);
    if (pal_.chrome == ThemeChrome::Vita) {
        drawVitaArtwork(c, r, radius, opacity, hsh, card.snapshotType == ObjType::Homebrew, nullptr, WidgetKind::Clock,
                        card.snapshotType == ObjType::Widget);
        return;
    }
    if (pal_.chrome == ThemeChrome::Win98) {
        // Classic Windows tile: light gray beveled plate with the navy system disc.
        const uint8_t alpha = static_cast<uint8_t>(std::clamp(255.0f * opacity, 0.0f, 255.0f));
        const float rad = std::max(0.0f, radius - 8.0f);
        c.fillRoundRect(r.x, r.y, r.w, r.h, rad, rgb(212, 208, 200, alpha));
        c.strokeRoundRect(r.x + 0.5f, r.y + 0.5f, r.w - 1.0f, r.h - 1.0f, rad, 1.4f, rgb(128, 128, 128, alpha));
        c.fillRect(r.x + 2.0f, r.y + 2.0f, r.w - 4.0f, 2.0f, rgba255(255, 255, 255, 200));
        c.fillRect(r.x + 2.0f, r.y + 2.0f, 2.0f, r.h - 4.0f, rgba255(255, 255, 255, 200));
        bool hb = card.snapshotType == ObjType::Homebrew;
        float glyph = std::clamp(std::min(r.w, r.h) * 0.30f, 26.0f, 70.0f);
        if (compact && r.w > 300.0f) glyph = std::clamp(r.h * 0.36f, 26.0f, 46.0f);
        float gcx = r.x + r.w * 0.5f;
        float gcy = r.y + r.h * 0.38f;
        float circR = glyph * 0.90f;
        c.fillCircle(gcx, gcy, circR, rgba255(0, 0, 128, alpha));
        c.strokeCircle(gcx, gcy, circR, 1.4f, rgba255(0, 0, 64, alpha));
        if (hb) {
            TextStyle ts{FontWeight::Bold, glyph * 0.42f, rgba255(255, 255, 255, alpha)};
            textVC(c, gcx, gcy - glyph * 0.60f, glyph * 1.20f, ts, "NRO");
        } else {
            drawIcon(c, Icon::Gamepad, gcx, gcy, glyph * 0.80f, rgba255(255, 255, 255, alpha));
        }
        return;
    }
    const float mix1 = 0.20f + 0.22f * static_cast<float>(hsh & 0xFF) / 255.0f;
    RGBA cA = (hsh & 0x100) ? pal_.accent : pal_.accent2;
    RGBA cB = (hsh & 0x100) ? pal_.accent2 : pal_.accent;
    RGBA top = mixc(rgb(15, 21, 44), cA, mix1);
    RGBA bot = mixc(rgb(7, 10, 22), cB, mix1 * 0.80f);
    uint8_t alpha = static_cast<uint8_t>(std::clamp(255.0f * opacity, 0.0f, 255.0f));
    c.fillRoundRect(r.x, r.y, r.w, r.h, radius, rgba255(8, 11, 24, alpha));
    top.a = bot.a = alpha;
    ui::roundVGrad(c, r.x, r.y, r.w, r.h, radius, top, bot);
    float big = std::max(r.w, r.h);
    ui::roundGlow(c, r.x, r.y, r.w, r.h, radius, r.x + r.w * 0.82f, r.y + r.h * 0.14f, big * 0.60f, alphaMul(cA, 0.36f * opacity));
    ui::roundGlow(c, r.x, r.y, r.w, r.h, radius, r.x + r.w * 0.10f, r.y + r.h * 0.95f, big * 0.55f, alphaMul(cB, 0.30f * opacity));

    bool hb = card.snapshotType == ObjType::Homebrew;
    float glyph = std::clamp(std::min(r.w, r.h) * 0.30f, 26.0f, 70.0f);
    if (compact && r.w > 300.0f) glyph = std::clamp(r.h * 0.36f, 26.0f, 46.0f);
    float gcx = r.x + r.w * 0.5f;
    float gcy = r.y + r.h * 0.40f;
    float circR = glyph * 0.96f;
    c.fillCircle(gcx, gcy, circR, alphaMul(rgba255(255, 255, 255, 34), opacity));
    c.strokeCircle(gcx, gcy, circR, 1.4f, alphaMul(rgba255(255, 255, 255, 64), opacity));
    if (hb) {
        TextStyle ts{FontWeight::Bold, glyph * 0.44f, alphaMul(rgb(255, 255, 255), opacity)};
        textVC(c, gcx, gcy - glyph * 0.60f, glyph * 1.20f, ts, "NRO");
    } else {
        drawIcon(c, Icon::Gamepad, gcx, gcy, glyph * 0.80f, alphaMul(rgb(255, 255, 255, 240), opacity));
    }
    // Small sparkle accents.
    RGBA sp = alphaMul(rgb(255, 255, 255, 130), opacity);
    c.fillCircle(r.x + r.w * 0.14f, r.y + r.h * 0.18f, 2.2f, sp);
    c.fillCircle(r.x + r.w * 0.87f, r.y + r.h * 0.30f, 1.8f, sp);
    c.fillCircle(r.x + r.w * 0.70f, r.y + r.h * 0.12f, 1.4f, sp);
}

void App::drawCardCover(Canvas &c, const Card &card, const LibraryItem *it, const RectF &r, float radius, float opacity,
                        bool compact) {
    std::string style = "auto";
    auto st = config_.items.find(card.itemId);
    if (st != config_.items.end() && isValidCoverStyle(st->second.cover)) style = st->second.cover;

    if (pal_.chrome == ThemeChrome::Vita) {
        // PS Vita: full-bleed glossy artwork tile (no tiny inset bubble). The
        // artwork owns the whole tile; title sits on a bottom scrim. Explicit
        // cover styles (light/dark/accent) restyle the artwork instead of
        // falling back to the generic circular-glyph cover.
        const bool useIcon = style == "auto" && it && it->icon.valid() && it->iconState == 2;
        const bool hb = it ? it->type == ObjType::Homebrew : card.snapshotType == ObjType::Homebrew;
        drawVitaArtwork(c, r, radius, opacity, hashStr(card.itemId), hb,
                        useIcon ? &it->icon : nullptr, WidgetKind::Clock, false, style);
        return;
    }
    if (style == "auto" && it && it->icon.valid() && it->iconState == 2) {
        uint8_t alpha = static_cast<uint8_t>(std::clamp(255.0f * opacity, 0.0f, 255.0f));
        c.fillRoundRect(r.x, r.y, r.w, r.h, radius, rgba255(12, 15, 28, alpha));
        c.drawImageCover(it->icon, r.x, r.y, r.w, r.h, radius, opacity);
        return;
    }
    if (style == "auto") {
        drawFallbackCover(c, card, r, radius, opacity, compact);
        return;
    }

    const bool light = style == "light";
    const bool accent = style == "accent";
    RGBA top, bot;
    if (light) {
        top = rgb(246, 248, 253);
        bot = rgb(222, 228, 243);
    } else if (accent) {
        top = pal_.accent;
        bot = pal_.accent2;
    } else {
        top = rgb(34, 39, 58);
        bot = rgb(13, 16, 28);
    }
    uint8_t alpha = static_cast<uint8_t>(std::clamp(255.0f * opacity, 0.0f, 255.0f));
    top.a = bot.a = alpha;
    c.fillRoundRect(r.x, r.y, r.w, r.h, radius, rgba255(top.r, top.g, top.b, alpha));
    ui::roundVGrad(c, r.x, r.y, r.w, r.h, radius, top, bot);
    float big = std::max(r.w, r.h);
    if (accent) {
        ui::roundGlow(c, r.x, r.y, r.w, r.h, radius, r.x + r.w * 0.85f, r.y + r.h * 0.12f, big * 0.58f,
                      rgba255(255, 255, 255, static_cast<uint8_t>(50.0f * opacity)));
    } else if (light) {
        ui::roundGlow(c, r.x, r.y, r.w, r.h, radius, r.x + r.w * 0.85f, r.y + r.h * 0.10f, big * 0.60f,
                      alphaMul(pal_.accent, 0.20f * opacity));
    } else {
        ui::roundGlow(c, r.x, r.y, r.w, r.h, radius, r.x + r.w * 0.82f, r.y + r.h * 0.14f, big * 0.60f,
                      alphaMul(pal_.accent, 0.18f * opacity));
    }

    bool hb = it ? it->type == ObjType::Homebrew : card.snapshotType == ObjType::Homebrew;
    RGBA ink = accent ? RGBA{pal_.onAccent.r, pal_.onAccent.g, pal_.onAccent.b, alpha}
                      : (light ? rgba255(20, 26, 44, alpha) : rgba255(255, 255, 255, alpha));
    RGBA circFill = (light || accent) ? rgba255(255, 255, 255, static_cast<uint8_t>((light ? 160 : 66) * opacity))
                                      : rgba255(255, 255, 255, static_cast<uint8_t>(28 * opacity));
    RGBA circStroke = (light || accent) ? rgba255(20, 26, 44, static_cast<uint8_t>((light ? 30 : 0) * opacity))
                                        : rgba255(255, 255, 255, static_cast<uint8_t>(58 * opacity));

    float glyph = std::clamp(std::min(r.w, r.h) * 0.30f, 26.0f, 70.0f);
    if (compact) glyph = std::clamp(r.h * 0.36f, 24.0f, 46.0f);
    float gcx = r.x + r.w * 0.5f, gcy = r.y + r.h * 0.40f;
    float circR = glyph * 0.98f;
    c.fillCircle(gcx, gcy, circR, circFill);
    if (circStroke.a > 0) c.strokeCircle(gcx, gcy, circR, 1.4f, circStroke);
    if (hb) {
        TextStyle ts{FontWeight::Bold, glyph * 0.44f, ink};
        textVC(c, gcx, gcy - glyph * 0.60f, glyph * 1.20f, ts, "NRO");
    } else {
        drawIcon(c, Icon::Gamepad, gcx, gcy, glyph * 0.82f, ink);
    }
    // Decorative dots.
    RGBA dot = ink;
    dot.a = static_cast<uint8_t>(dot.a * 0.35f);
    c.fillCircle(r.x + r.w * 0.13f, r.y + r.h * 0.20f, 2.2f, dot);
    c.fillCircle(r.x + r.w * 0.88f, r.y + r.h * 0.30f, 1.8f, dot);
}

// ---------------------------------------------------------------------------
// Widgets
// ---------------------------------------------------------------------------

void App::drawWidget(Canvas &c, const LibraryItem *it, const Card &card, const RectF &r, float opacity) {
    (void)opacity;
    WidgetKind kind = WidgetKind::Clock;
    if (it) kind = it->widget;
    else if (startsWith(card.itemId, "widget:")) widgetFromKey(card.itemId.substr(7), kind);

    std::string style = "auto";
    auto st = config_.items.find(card.itemId);
    if (st != config_.items.end() && isValidCoverStyle(st->second.cover)) style = st->second.cover;
    const bool isWin98 = pal_.chrome == ThemeChrome::Win98;
    const bool accent = style == "accent";
    // In Win98 every non-accent widget uses the classic gray window body, so the
    // text must stay dark there. On dark faces (including macOS "dark" style) the
    // ink is always white - never black-on-dark.
    const bool light = style == "light" || (isWin98 && !accent);
    const bool dark = style == "dark";
    const bool darkFaceInk = !light && (pal_.dark || dark);

    RGBA ink, dim, track, fillCol, accentCol, chipFill, chipStroke;
    if (accent) {
        ink = pal_.onAccent;
        dim = alphaOf(pal_.onAccent, 172);
        track = alphaOf(pal_.onAccent, 46);
        fillCol = alphaOf(pal_.onAccent, 225);
        accentCol = alphaOf(pal_.onAccent, 235);
        chipFill = rgba255(255, 255, 255, 74);
        chipStroke = rgba255(255, 255, 255, 128);
    } else if (light) {
        ink = ui::inkDark();
        dim = ui::inkDarkDim();
        track = rgba255(20, 26, 44, 28);
        fillCol = pal_.accent;
        accentCol = pal_.accent;
        chipFill = rgba255(255, 255, 255, 196);
        chipStroke = rgba255(20, 26, 44, 30);
    } else {
        ink = darkFaceInk ? rgb(255, 255, 255) : pal_.text;
        dim = darkFaceInk ? rgba255(255, 255, 255, 186) : pal_.textDim;
        track = alphaOf(ink, 40);
        fillCol = pal_.accent;
        accentCol = pal_.accent;
        chipFill = dark ? rgba255(255, 255, 255, 34) : pal_.chip;
        chipStroke = pal_.strokeStrong;
    }

    const float radius = 20.0f;
    RGBA top, bot;
    if (accent) {
        top = pal_.accent;
        bot = pal_.accent2;
    } else if (dark) {
        top = rgb(34, 39, 62);
        bot = rgb(10, 13, 26);
    } else if (light) {
        top = rgb(247, 249, 253);
        bot = rgb(221, 227, 243);
    } else {
        top = pal_.widgetTop;
        bot = pal_.widgetBot;
    }
    top.a = bot.a = 255;
    if (pal_.chrome == ThemeChrome::Socoma) {
        // SOCOMA (Apple-style): light/dark/accent widget faces adapt to the chosen style,
        // matching the ink colour calculated above (no black text on a dark face).
        RGBA fill = accent ? top : (light ? rgb(242, 242, 247) : (dark ? rgb(10, 10, 12) : pal_.widgetTop));
        c.fillRoundRect(r.x, r.y, r.w, r.h, radius, fill);
        c.strokeRoundRect(r.x + 0.5f, r.y + 0.5f, r.w - 1.0f, r.h - 1.0f, radius - 0.5f, 1.0f,
                          accent ? rgba255(255, 255, 255, 82) : (light ? rgba255(0, 0, 0, 34) : rgba255(255, 255, 255, 30)));
    } else if (pal_.retroBevel) {
        // Win98: classic gray rounded plate with a beveled frame (raw rounding so the
        // theme's square cornerScale does not flatten it).
        const RGBA face = accent ? pal_.accent : rgb(212, 208, 200);
        ui::roundRectRaw(c, r.x, r.y, r.w, r.h, 10.0f, face);
        ui::roundStrokeRaw(c, r.x + 0.5f, r.y + 0.5f, r.w - 1.0f, r.h - 1.0f, 10.0f, 1.6f, rgb(128, 128, 128));
    } else if (pal_.chrome == ThemeChrome::SwitchHome) {
        // Nintendo Switch HOME widget: flat charcoal tile with a thin light frame.
        const RGBA face = accent ? pal_.accent : (light ? rgb(244, 244, 246) : (dark ? rgb(24, 24, 26) : pal_.widgetTop));
        c.fillRoundRect(r.x, r.y, r.w, r.h, radius, face);
        c.strokeRoundRect(r.x + 0.5f, r.y + 0.5f, r.w - 1.0f, r.h - 1.0f, std::max(0.0f, radius - 0.5f), 1.3f,
                          accent ? rgba255(255, 255, 255, 96) : (light ? rgba255(0, 0, 0, 40) : rgba255(255, 255, 255, 56)));
    } else if (pal_.chrome == ThemeChrome::PSP) {
        // PSP XMB widget: flat dark translucent panel with a thin blue frame, no gloss/reflections.
        RGBA face;
        if (accent) face = pal_.accent;
        else if (light) face = rgb(232, 240, 252);
        else if (dark) face = rgb(4, 10, 24);
        else face = pal_.widgetTop;
        c.fillRoundRect(r.x, r.y, r.w, r.h, radius, face);
        c.strokeRoundRect(r.x + 0.5f, r.y + 0.5f, r.w - 1.0f, r.h - 1.0f, std::max(0.0f, radius - 0.5f), 1.2f,
                          light ? rgba255(0, 0, 0, 46) : rgba255(120, 195, 255, 110));
    } else {
        c.fillRoundRect(r.x, r.y, r.w, r.h, radius, rgba255(top.r, top.g, top.b, 255));
        ui::roundVGrad(c, r.x, r.y, r.w, r.h, radius, top, bot);
        float big = std::max(r.w, r.h);
        if (accent) {
            ui::roundGlow(c, r.x, r.y, r.w, r.h, radius, r.x + r.w * 0.84f, r.y + r.h * 0.10f, big * 0.58f,
                          rgba255(255, 255, 255, 54));
        } else if (light) {
            ui::roundGlow(c, r.x, r.y, r.w, r.h, radius, r.x + r.w * 0.84f, r.y + r.h * 0.10f, big * 0.62f,
                          alphaMul(pal_.accent, 0.20f));
        } else {
            float ga = dark ? 0.16f : 0.30f;
            ui::roundGlow(c, r.x, r.y, r.w, r.h, radius, r.x + r.w * 0.82f, r.y + r.h * 0.12f, big * 0.62f,
                          alphaMul(pal_.accent, ga));
            ui::roundGlow(c, r.x, r.y, r.w, r.h, radius, r.x + r.w * 0.10f, r.y + r.h * 0.96f, big * 0.52f,
                          alphaMul(pal_.accent2, 0.18f));
        }
        c.strokeRoundRect(r.x + 0.5f, r.y + 0.5f, r.w - 1.0f, r.h - 1.0f, radius - 0.5f, 1.2f,
                          (light || accent) ? rgba255(255, 255, 255, 96) : rgba255(255, 255, 255, 42));
    }

    // Widget name plate (top-left).
    const bool compactW = r.w < 220.0f;
    const std::string wname = widgetName(kind);
    float cTop = 0.0f;
    if (isWin98) {
        // Authentic Windows title-bar plate for Win98 widgets: rounded blue bar
        // with a window icon, bold white title and beveled window control buttons.
        const float barX = r.x + 5.0f, barY = r.y + 5.0f;
        const float barW = std::max(40.0f, r.w - 10.0f);
        const float barH = compactW ? 24.0f : 27.0f;
        const float barR = 6.0f;
        ui::roundRectRaw(c, barX, barY, barW, barH, barR, pal_.accent);
        ui::roundStrokeRaw(c, barX + 0.5f, barY + 0.5f, barW - 1.0f, barH - 1.0f, barR, 1.0f,
                           rgba255(255, 255, 255, accent ? 90 : 140));
        const float btnW = compactW ? 13.0f : 15.0f, btnH = compactW ? 14.0f : 16.0f, btnGap = 2.0f;
        const int btnCount = compactW ? 1 : (barW >= 150.0f ? 3 : 1);
        float bx = barX + barW - 4.0f - btnW;
        const float by = barY + (barH - btnH) * 0.5f;
        for (int b = 0; b < btnCount; ++b) {
            c.fillRoundRect(bx, by, btnW, btnH, 2.0f, rgb(212, 208, 200));
            c.strokeRoundRect(bx + 0.5f, by + 0.5f, btnW - 1.0f, btnH - 1.0f, 2.0f, 1.0f, rgb(255, 255, 255));
            const RGBA gcol = rgb(0, 0, 0);
            if (b == 0) {
                c.line(bx + 3.5f, by + 3.5f, bx + btnW - 3.5f, by + btnH - 3.5f, 1.4f, gcol);
                c.line(bx + btnW - 3.5f, by + 3.5f, bx + 3.5f, by + btnH - 3.5f, 1.4f, gcol);
            } else if (b == 1) {
                c.strokeRoundRect(bx + 3.5f, by + 3.5f, btnW - 7.0f, btnH - 7.0f, 0.0f, 1.2f, gcol);
            } else {
                c.fillRect(bx + 3.5f, by + btnH - 5.0f, btnW - 7.0f, 1.6f, gcol);
            }
            bx -= btnW + btnGap;
        }
        const float btnLeft = btnCount > 0 ? bx + btnW + btnGap : barX + barW;
        const float titleX = barX + 22.0f;
        drawWidgetGlyph(c, kind, barX + 12.0f, barY + barH * 0.5f, 13.0f, pal_.onAccent);
        TextStyle wts{FontWeight::Bold, compactW ? 11.0f : 12.5f, pal_.onAccent};
        const float titleMaxW = std::max(20.0f, btnLeft - titleX - 4.0f);
        textVL(c, titleX, barY, barH, wts, text_.ellipsize(titleMaxW, wts, wname));
        cTop = barY + barH + 8.0f;
    } else {
        const float chipH = compactW ? 24.0f : 26.0f;
        TextStyle cts{FontWeight::SemiBold, compactW ? 11.5f : 12.5f, ink};
        float ctw = text_.width(cts, wname);
        float chipW = 10.0f + 14.0f + 6.0f + ctw + 12.0f;
        float chipX = r.x + 14.0f, chipY = r.y + 14.0f;
        c.fillRoundRect(chipX, chipY, chipW, chipH, chipH * 0.5f, chipFill);
        c.strokeRoundRect(chipX + 0.5f, chipY + 0.5f, chipW - 1.0f, chipH - 1.0f, chipH * 0.5f, 1.0f, chipStroke);
        drawWidgetGlyph(c, kind, chipX + 17.0f, chipY + chipH * 0.5f, 14.0f, ink);
        textVL(c, chipX + 30.0f, chipY, chipH, cts, wname);
        cTop = chipY + chipH + 10.0f;
    }
    const float cBot = r.y + r.h - 16.0f;
    const float cH = cBot - cTop;
    const float leftX = r.x + 20.0f, rightX = r.x + r.w - 20.0f, innerW = r.w - 40.0f;


    auto ell = [&](const std::string &text, const TextStyle &tst, float maxW) { return text_.ellipsize(maxW, tst, text); };

    auto segmentBar = [&](float x, float y, float w, float h, int level, int maxLevel, bool charging, RGBA trk, RGBA fill) {
        if (maxLevel <= 0 || w <= 0.0f || h <= 0.0f) return;
        const float gap = std::min(3.0f, w * 0.06f);
        const float sw = (w - gap * static_cast<float>(maxLevel - 1)) / static_cast<float>(maxLevel);
        if (sw <= 0.0f) return;
        const float sr = std::min(h * 0.5f, sw * 0.5f);
        for (int i = 0; i < maxLevel; ++i) {
            RGBA col = (i < level) ? (charging ? pal_.success : fill) : trk;
            c.fillRoundRect(x + static_cast<float>(i) * (sw + gap), y, sw, h, sr, col);
        }
    };

    auto joyconRow = [&](bool isLeft, float x, float y, float w, float h, float labelSize, bool withState) {
        const JoyConPower &j = isLeft ? sysInfo_.joyconLeft : sysInfo_.joyconRight;
        TextStyle lt{FontWeight::Bold, labelSize, j.connected ? ink : dim};
        const float lw = text_.width(lt, isLeft ? "L" : "R");
        textVL(c, x, y, h, lt, isLeft ? "L" : "R");
        const float sx = x + lw + 8.0f;
        const float stateW = withState ? std::min(104.0f, std::max(54.0f, labelSize * 6.5f)) : 0.0f;
        const float sw = std::max(18.0f, w - (sx - x) - stateW);
        segmentBar(sx, y + h * 0.5f - std::min(5.0f, h * 0.25f), sw, std::min(9.0f, h * 0.45f),
                   j.connected ? std::clamp(j.batteryLevel, 0, 4) : 0, 4, j.connected && j.charging, track, accentCol);
        if (withState) {
            std::string st = !j.connected ? tr("нет", "off")
                                          : (j.charging ? tr("зарядка", "charging") : tr("подключён", "connected"));
            TextStyle sts{FontWeight::Regular, std::max(10.0f, labelSize - 1.0f), j.connected ? dim : pal_.textFaint};
            textVR(c, x + w, y, h, sts, ell(st, sts, stateW));
        }
    };

    auto signalBars = [&](float x, float cy, int strength, RGBA col, RGBA trk, float scale) {
        const float bw = 4.0f * scale;
        const float gap = 3.0f * scale;
        const float baseH = 15.0f * scale;
        for (int i = 0; i < 3; ++i) {
            const float bh = baseH * (0.40f + 0.30f * static_cast<float>(i));
            const float bx = x + static_cast<float>(i) * (bw + gap);
            c.fillRoundRect(bx, cy - bh * 0.5f, bw, bh, bw * 0.5f, i < strength ? col : trk);
        }
    };

    auto infoRow = [&](float x, float y, float w, float h, const std::string &label, const std::string &value,
                       const TextStyle &lts, const TextStyle &vts) {
        textVL(c, x, y, h, lts, label);
        textVR(c, x + w, y, h, vts, ell(value, vts, w * 0.55f));
    };

    switch (kind) {
    case WidgetKind::Clock: {
        const std::string timeStr = formatTime(now_, false);
        const std::string dateS = now_.valid ? formatDateShort(now_) : "—";
        const std::string wd = now_.valid ? weekdayName(now_.wday, ru()) : "";
        const std::string yr = now_.valid ? std::to_string(now_.year) : "";
        // Month grid. stretchRows lets tall cards fill their height with evenly
        // spaced rows instead of leaving a large empty area below a small calendar.
        auto drawMonthCalendar = [&](float x, float y, float w, float h, float titleSize, float cellSize,
                                     bool stretchRows) {
            if (!now_.valid || now_.month < 1 || now_.month > 12) {
                TextStyle ts{FontWeight::Medium, 14.0f, dim};
                textVC(c, x + w * 0.5f, y + h * 0.5f - 12.0f, 24.0f, ts, tr("Календарь недоступен", "Calendar unavailable"));
                return;
            }
            static const char *ruMonths[12] = {"Январь", "Февраль", "Март", "Апрель", "Май", "Июнь",
                                               "Июль", "Август", "Сентябрь", "Октябрь", "Ноябрь", "Декабрь"};
            static const char *enMonths[12] = {"January", "February", "March", "April", "May", "June",
                                               "July", "August", "September", "October", "November", "December"};
            static const char *ruWd[7] = {"Пн", "Вт", "Ср", "Чт", "Пт", "Сб", "Вс"};
            static const char *enWd[7] = {"Mo", "Tu", "We", "Th", "Fr", "Sa", "Su"};
            const int month = now_.month;
            const int year = now_.year;
            const std::string title = std::string(ru() ? ruMonths[month - 1] : enMonths[month - 1]) + " " + std::to_string(year);
            const float colW = w / 7.0f;
            const float titleBox = titleSize * 1.30f;
            TextStyle mts{FontWeight::SemiBold, titleSize, ink};
            textVL(c, x, y, titleBox, mts, text_.ellipsize(w, mts, title));
            const float wdFont = std::clamp(std::min(cellSize * 0.56f, colW * 0.46f), 8.2f, 14.0f);
            const float headH = std::max(10.0f, wdFont * 1.25f);
            const float headY = y + titleBox;
            TextStyle wdTs{FontWeight::Medium, wdFont, dim};
            for (int i = 0; i < 7; ++i)
                textVC(c, x + colW * (static_cast<float>(i) + 0.5f), headY, headH, wdTs, ru() ? ruWd[i] : enWd[i]);
            int days = 31;
            if (month == 4 || month == 6 || month == 9 || month == 11) days = 30;
            else if (month == 2) {
                const bool leap = (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
                days = leap ? 29 : 28;
            }
            const int todayMon = (now_.wday + 6) % 7;
            const int firstMon = ((todayMon - ((now_.day - 1) % 7)) % 7 + 7) % 7;
            int rows = (firstMon + days + 6) / 7;
            if (rows < 5) rows = 5;
            const float gridY = headY + headH + std::max(2.0f, cellSize * 0.16f);
            const float availH = std::max(cellSize * static_cast<float>(rows), y + h - gridY);
            float rowH = availH / static_cast<float>(rows);
            if (!stretchRows) {
                const float capH = cellSize * 1.62f;
                if (rowH > capH) rowH = capH;
            }
            const float minRowH = cellSize * 1.02f;
            if (rowH < minRowH) rowH = minRowH;
            const float dayFont = std::clamp(std::min(cellSize * 0.68f, colW * 0.62f), 9.2f, 22.0f);
            TextStyle dayTs{FontWeight::Medium, dayFont, ink};
            TextStyle dayDim{FontWeight::Regular, dayFont, dim};
            TextStyle todayTs{FontWeight::Bold, dayFont, pal_.onAccent};
            const float markW = std::min(colW * 0.84f, cellSize * 1.72f);
            float markH = std::min(rowH * 0.78f, cellSize * 1.45f);
            // Keep the "today" highlight close to a rounded square even when tall
            // cards stretch calendar rows vertically.
            markH = std::min(markH, markW * 1.28f);
            for (int d = 1; d <= days; ++d) {
                const int slot = firstMon + d - 1;
                const int col = slot % 7;
                const int row = slot / 7;
                const float cx = x + colW * (static_cast<float>(col) + 0.5f);
                const float cy = gridY + static_cast<float>(row) * rowH + rowH * 0.5f;
                if (d == now_.day) {
                    c.fillRoundRect(cx - markW * 0.5f, cy - markH * 0.5f, markW, markH, std::min(markW, markH) * 0.42f,
                                    alphaOf(pal_.accent, 240));
                    textVC(c, cx, cy - rowH * 0.5f, rowH, todayTs, std::to_string(d));
                } else if (col >= 5) {
                    textVC(c, cx, cy - rowH * 0.5f, rowH, dayDim, std::to_string(d));
                } else {
                    textVC(c, cx, cy - rowH * 0.5f, rowH, dayTs, std::to_string(d));
                }
            }
        };
        // On Win98 the widget title is a full-width window bar, so the calendar
        // starts below it instead of overlapping the bar; other themes only have
        // a small chip on the left and the calendar can start at the top right.
        const float calTop = isWin98 ? (cTop - 4.0f) : (r.y + 10.0f);
        if (card.w == 1 && card.h == 1) {
            TextStyle bigTs{FontWeight::Bold, 27.0f, ink};
            textVC(c, r.cx(), cTop + 2.0f, 36.0f, bigTs, timeStr);
            TextStyle dts{FontWeight::Medium, 12.0f, dim};
            textVC(c, r.cx(), cTop + 38.0f, 18.0f, dts, dateS);
            TextStyle wts{FontWeight::Regular, 10.5f, dim};
            textVC(c, r.cx(), cTop + 58.0f, 16.0f, wts, ell(wd, wts, innerW));
        } else if (card.h == 1) {
            // 2x1 and 3x1: clock on the left, month calendar on the right
            // (calendar is available starting from the 2x1 size).
            const bool wide3 = card.w >= 3;
            const float calW = wide3 ? std::min(306.0f, innerW - 214.0f) : 170.0f;
            const float calX = rightX - calW;
            const float calY = calTop;
            const float calH = cBot - calY;
            drawMonthCalendar(calX, calY, calW, calH, wide3 ? 15.5f : 13.0f, wide3 ? 18.5f : 14.8f, true);
            const float leftW = std::max(80.0f, calX - leftX - 14.0f);
            TextStyle bigTs{FontWeight::Bold, wide3 ? 44.0f : 40.0f, ink};
            textVL(c, leftX, cTop - (wide3 ? 6.0f : 4.0f), wide3 ? 50.0f : 48.0f, bigTs, ell(timeStr, bigTs, leftW));
            TextStyle dts{FontWeight::Medium, wide3 ? 13.5f : 13.0f, dim};
            textVL(c, leftX + 1.0f, cTop + (wide3 ? 40.0f : 42.0f), 18.0f, dts, ell(dateS, dts, leftW));
            TextStyle wts{FontWeight::Regular, wide3 ? 12.5f : 12.0f, dim};
            textVL(c, leftX + 1.0f, cTop + (wide3 ? 59.0f : 61.0f), 17.0f, wts, ell(wd, wts, leftW));
            if (wide3) {
                TextStyle yts{FontWeight::Regular, 12.0f, dim};
                textVL(c, leftX + 1.0f, cTop + 77.0f, 17.0f, yts, yr);
            }
        } else if (card.w == 2 && card.h == 2) {
            // 2x2: clock column + analog clock on the left, full-height calendar on the right.
            const float calW = 168.0f;
            const float calX = rightX - calW;
            const float calY = calTop;
            drawMonthCalendar(calX, calY, calW, cBot - calY, 15.8f, 20.5f, true);
            const float leftW = std::max(90.0f, calX - leftX - 14.0f);
            TextStyle bigTs{FontWeight::Bold, 42.0f, ink};
            textVL(c, leftX, cTop - 4.0f, 50.0f, bigTs, ell(timeStr, bigTs, leftW));
            TextStyle dts{FontWeight::Medium, 13.5f, dim};
            textVL(c, leftX + 1.0f, cTop + 44.0f, 20.0f, dts, ell(dateS, dts, leftW));
            TextStyle wts{FontWeight::Regular, 12.5f, dim};
            textVL(c, leftX + 1.0f, cTop + 66.0f, 18.0f, wts, ell(wd, wts, leftW));
            TextStyle yts{FontWeight::Regular, 12.0f, dim};
            textVL(c, leftX + 1.0f, cTop + 86.0f, 18.0f, yts, yr);
            const float rad = std::clamp(std::min(leftW * 0.34f, 46.0f), 34.0f, 46.0f);
            const float ccx = leftX + leftW * 0.5f;
            const float ccy = cBot - rad - 6.0f;
            drawAnalogClock(c, ccx, ccy, rad, now_, ink, accentCol, track);
        } else if (card.w == 3 && card.h == 2) {
            // 3x2: large clock + analog clock on the left, spacious month calendar on the right.
            const float calW = 312.0f;
            const float calX = rightX - calW;
            const float calY = cTop - 2.0f;
            drawMonthCalendar(calX, calY, calW, cBot - calY + 2.0f, 18.0f, 22.0f, true);
            const float leftW = std::max(120.0f, calX - leftX - 20.0f);
            TextStyle bigTs{FontWeight::Bold, 48.0f, ink};
            textVL(c, leftX, cTop - 2.0f, 60.0f, bigTs, ell(timeStr, bigTs, leftW));
            TextStyle dts{FontWeight::Medium, 14.5f, dim};
            textVL(c, leftX + 2.0f, cTop + 54.0f, 22.0f, dts, ell(dateS, dts, leftW));
            TextStyle wts{FontWeight::Regular, 13.0f, dim};
            textVL(c, leftX + 2.0f, cTop + 78.0f, 20.0f, wts, ell(wd, wts, leftW));
            TextStyle yts{FontWeight::Regular, 12.5f, dim};
            textVL(c, leftX + 2.0f, cTop + 100.0f, 20.0f, yts, yr);
            const float rad = std::clamp(std::min(leftW * 0.32f, 54.0f), 38.0f, 54.0f);
            drawAnalogClock(c, leftX + leftW * 0.5f, cBot - rad - 4.0f, rad, now_, ink, accentCol, track);
        } else {
            // 2x3 portrait: clock + analog clock on the left, tall calendar on the right.
            const float calW = 170.0f;
            const float calX = rightX - calW;
            const float calY = calTop;
            drawMonthCalendar(calX, calY, calW, cBot - calY, 17.0f, 22.0f, true);
            const float leftW = std::max(90.0f, calX - leftX - 14.0f);
            TextStyle bigTs{FontWeight::Bold, 44.0f, ink};
            textVL(c, leftX, cTop - 2.0f, 54.0f, bigTs, ell(timeStr, bigTs, leftW));
            TextStyle dts{FontWeight::Medium, 14.0f, dim};
            textVL(c, leftX + 1.0f, cTop + 50.0f, 20.0f, dts, ell(dateS, dts, leftW));
            TextStyle wts{FontWeight::Regular, 12.8f, dim};
            textVL(c, leftX + 1.0f, cTop + 74.0f, 18.0f, wts, ell(wd, wts, leftW));
            TextStyle yts{FontWeight::Regular, 12.0f, dim};
            textVL(c, leftX + 1.0f, cTop + 96.0f, 18.0f, yts, yr);
            const float rad = std::clamp(leftW * 0.38f, 40.0f, 56.0f);
            const float ccx = leftX + leftW * 0.5f;
            const float ccy = (cTop + 132.0f + cBot) * 0.5f;
            drawAnalogClock(c, ccx, ccy, rad, now_, ink, accentCol, track);
        }
        break;
    }
    case WidgetKind::Battery: {
        const bool known = sysInfo_.batteryKnown;
        const int pct = std::clamp(sysInfo_.batteryPercent, 0, 100);
        const float t = known ? static_cast<float>(pct) / 100.0f : 0.0f;
        RGBA ringFill = (light || accent) ? accentCol
                                          : (sysInfo_.charging ? pal_.success : (pct <= 15 ? pal_.danger : accentCol));
        if (!known) ringFill = accentCol;
        const std::string pctText = known ? std::to_string(pct) + "%" : "—";
        const std::string status = !known ? tr("Недоступно", "Unavailable")
                                          : (sysInfo_.charging ? tr("Зарядка", "Charging")
                                                               : (pct >= 100 ? tr("Полностью заряжено", "Fully charged")
                                                                             : tr("От батареи", "On battery")));
        const bool haveJoy = sysInfo_.joyconLeft.connected || sysInfo_.joyconRight.connected;
        const std::string powerSrc = !known ? std::string() : (sysInfo_.charging ? tr("Питание: сеть", "Power: adapter")
                                                                                 : tr("Питание: батарея", "Power: battery"));
        auto drawJoyList = [&](float x, float y, float w, float rowH, float labelSize, bool withState, float gap) {
            if (haveJoy) {
                joyconRow(true, x, y, w, rowH, labelSize, withState);
                joyconRow(false, x, y + rowH + gap, w, rowH, labelSize, withState);
            } else {
                TextStyle jts{FontWeight::Regular, std::max(10.0f, labelSize - 0.5f), dim};
                textVL(c, x, y, rowH + gap + rowH, jts, tr("Joy-Con не подключены", "No Joy-Con attached"));
            }
        };
        const int cw = card.w, chh = card.h;
        if (chh == 1) {
            if (cw == 1) {
                drawRing(c, r.cx(), cTop + 25.0f, 24.0f, t, 6.0f, track, ringFill);
                TextStyle pts{FontWeight::SemiBold, 15.5f, ink};
                textVC(c, r.cx(), cTop + 14.0f, 22.0f, pts, pctText);
                TextStyle sts{FontWeight::Regular, 10.2f, dim};
                textVC(c, r.cx(), cTop + 51.0f, 14.0f, sts, ell(status, sts, innerW));
                if (haveJoy) {
                    joyconRow(true, leftX, cTop + 68.0f, innerW, 13.0f, 9.5f, false);
                    joyconRow(false, leftX, cTop + 83.0f, innerW, 13.0f, 9.5f, false);
                } else {
                    TextStyle jts{FontWeight::Regular, 10.0f, dim};
                    textVC(c, r.cx(), cTop + 74.0f, 16.0f, jts, tr("Joy-Con: —", "Joy-Con: —"));
                }
            } else if (cw == 2) {
                const float rad = 32.0f, cx = leftX + rad, cy = cTop + cH * 0.5f;
                drawRing(c, cx, cy, rad, t, 8.0f, track, ringFill);
                TextStyle pts{FontWeight::SemiBold, 15.0f, ink};
                textVC(c, cx, cy - 10.0f, 20.0f, pts, pctText);
                const float tx = cx + rad + 16.0f;
                TextStyle bigTs{FontWeight::Bold, 28.0f, ink};
                textVL(c, tx, cTop + 2.0f, 36.0f, bigTs, pctText);
                TextStyle sts{FontWeight::Regular, 12.0f, dim};
                textVL(c, tx, cTop + 42.0f, 20.0f, sts, ell(status, sts, 118.0f));
                const float jx = rightX - 136.0f;
                if (haveJoy) {
                    joyconRow(true, jx, cTop + 25.0f, 136.0f, 20.0f, 10.5f, false);
                    joyconRow(false, jx, cTop + 53.0f, 136.0f, 20.0f, 10.5f, false);
                } else {
                    TextStyle jts{FontWeight::Regular, 11.0f, dim};
                    textVR(c, rightX, cTop + 38.0f, 22.0f, jts, tr("Joy-Con не подключены", "No Joy-Con attached"));
                }
            } else {
                const float rad = 34.0f, cx = leftX + rad, cy = cTop + cH * 0.5f;
                drawRing(c, cx, cy, rad, t, 9.0f, track, ringFill);
                TextStyle pts{FontWeight::SemiBold, 15.5f, ink};
                textVC(c, cx, cy - 10.0f, 21.0f, pts, pctText);
                const float tx = cx + rad + 18.0f;
                TextStyle bigTs{FontWeight::Bold, 32.0f, ink};
                textVL(c, tx, cTop + 1.0f, 40.0f, bigTs, pctText);
                TextStyle sts{FontWeight::Regular, 12.8f, dim};
                textVL(c, tx, cTop + 44.0f, 20.0f, sts, ell(status, sts, 154.0f));
                const float jx = rightX - 196.0f;
                if (haveJoy) {
                    joyconRow(true, jx, cTop + 24.0f, 196.0f, 22.0f, 11.5f, true);
                    joyconRow(false, jx, cTop + 54.0f, 196.0f, 22.0f, 11.5f, true);
                } else {
                    TextStyle jts{FontWeight::Regular, 11.5f, dim};
                    textVR(c, rightX, cTop + 40.0f, 22.0f, jts, tr("Joy-Con не подключены", "No Joy-Con attached"));
                }
            }
        } else if (chh == 2 && cw == 2) {
            const float rad = 70.0f, cx = r.cx(), cy = cTop + 86.0f;
            drawRing(c, cx, cy, rad, t, 13.0f, track, ringFill);
            TextStyle pts{FontWeight::Bold, 32.0f, ink};
            textVC(c, cx, cy - 24.0f, 44.0f, pts, pctText);
            TextStyle sts{FontWeight::Medium, 14.0f, dim};
            textVC(c, cx, cy + rad + 12.0f, 22.0f, sts, ell(status, sts, innerW));
            const float jy = cBot - 76.0f;
            TextStyle jh{FontWeight::SemiBold, 12.0f, dim};
            textVL(c, leftX, jy, 18.0f, jh, "Joy-Con");
            drawJoyList(leftX, jy + 26.0f, innerW, 20.0f, 12.0f, true, 4.0f);
        } else if (chh == 2 && cw == 3) {
            const float rad = 76.0f, cx = leftX + rad, cy = cTop + cH * 0.43f;
            drawRing(c, cx, cy, rad, t, 14.0f, track, ringFill);
            TextStyle pts{FontWeight::Bold, 34.0f, ink};
            textVC(c, cx, cy - 25.0f, 46.0f, pts, pctText);
            TextStyle sts{FontWeight::Medium, 14.5f, dim};
            textVC(c, cx, cy + rad + 12.0f, 22.0f, sts, ell(status, sts, rad * 2.0f + 30.0f));
            const float px = r.x + r.w * 0.43f, pw = rightX - px;
            TextStyle cap{FontWeight::SemiBold, 12.5f, dim};
            textVL(c, px, cTop + 4.0f, 20.0f, cap, tr("Батарея консоли", "Console battery"));
            drawBar(c, px, cTop + 28.0f, pw, 10.0f, t, track, fillCol);
            TextStyle vts{FontWeight::Medium, 13.0f, dim};
            textVL(c, px, cTop + 44.0f, 20.0f, vts, known ? pctText + " · " + status : tr("Данные недоступны", "Data unavailable"));
            TextStyle jh{FontWeight::SemiBold, 12.5f, dim};
            textVL(c, px, cTop + 88.0f, 20.0f, jh, "Joy-Con");
            drawJoyList(px, cTop + 114.0f, pw, 22.0f, 13.0f, true, 8.0f);
            if (!powerSrc.empty()) {
                TextStyle nts{FontWeight::Regular, 12.0f, dim};
                textVL(c, px, cTop + 184.0f, 20.0f, nts, powerSrc);
            }
        } else {
            // 2x3 portrait: large ring, console bar and Joy-Con details.
            const float rad = 92.0f, cx = r.cx(), cy = cTop + 102.0f;
            drawRing(c, cx, cy, rad, t, 16.0f, track, ringFill);
            TextStyle pts{FontWeight::Bold, 42.0f, ink};
            textVC(c, cx, cy - 30.0f, 58.0f, pts, pctText);
            TextStyle sts{FontWeight::Medium, 16.0f, dim};
            textVC(c, cx, cy + rad + 14.0f, 24.0f, sts, status);
            const float sy = cTop + cH * 0.55f;
            TextStyle cap{FontWeight::SemiBold, 12.5f, dim};
            textVL(c, leftX, sy, 20.0f, cap, tr("Батарея консоли", "Console battery"));
            drawBar(c, leftX, sy + 24.0f, innerW, 11.0f, t, track, fillCol);
            TextStyle vts{FontWeight::Medium, 13.0f, dim};
            textVL(c, leftX, sy + 42.0f, 20.0f, vts, known ? pctText + " · " + status : tr("Данные недоступны", "Data unavailable"));
            TextStyle jh{FontWeight::SemiBold, 12.5f, dim};
            textVL(c, leftX, sy + 84.0f, 20.0f, jh, "Joy-Con");
            drawJoyList(leftX, sy + 110.0f, innerW, 24.0f, 12.5f, true, 6.0f);
            if (!powerSrc.empty()) {
                TextStyle nts{FontWeight::Regular, 12.0f, dim};
                textVL(c, leftX, sy + 178.0f, 20.0f, nts, powerSrc);
            }
        }
        break;
    }
    case WidgetKind::Memory: {
        const bool known = sysInfo_.memoryKnown && sysInfo_.memTotal > 0;
        const float t = known ? std::clamp(static_cast<float>(static_cast<double>(sysInfo_.memUsed) /
                                                                static_cast<double>(sysInfo_.memTotal)),
                                           0.0f, 1.0f)
                              : 0.0f;
        const int pct = known ? static_cast<int>(std::lround(t * 100.0)) : 0;
        const std::string pctText = known ? std::to_string(pct) + "%" : "—";
        const std::string usedText = known ? formatSize(sysInfo_.memUsed) : tr("Недоступно", "Unavailable");
        const std::string freeText = known ? formatSize(sysInfo_.memTotal > sysInfo_.memUsed ? sysInfo_.memTotal - sysInfo_.memUsed : 0) : "—";
        const std::string totalText = known ? formatSize(sysInfo_.memTotal) : "—";
        const std::string detail = known ? usedText + " " + tr("из", "of") + " " + totalText : tr("Данные недоступны", "Data unavailable");
        const int cw = card.w, chh = card.h;
        if (chh == 1) {
            if (cw == 1) {
                TextStyle bigTs{FontWeight::Bold, 23.0f, ink};
                textVC(c, r.cx(), cTop + 2.0f, 30.0f, bigTs, pctText);
                drawBar(c, leftX, cTop + 36.0f, innerW, 8.0f, t, track, fillCol);
                TextStyle dts{FontWeight::Regular, 10.6f, dim};
                textVC(c, r.cx(), cTop + 51.0f, 17.0f, dts, ell(detail, dts, innerW));
                TextStyle fts{FontWeight::Regular, 10.2f, dim};
                textVC(c, r.cx(), cTop + 68.0f, 16.0f, fts, ell(tr("Свободно: ", "Free: ") + freeText, fts, innerW));
            } else if (cw == 2) {
                TextStyle bigTs{FontWeight::Bold, 30.0f, ink};
                textVL(c, leftX, cTop + 1.0f, 38.0f, bigTs, pctText);
                TextStyle dts{FontWeight::Regular, 13.0f, dim};
                textVR(c, rightX, cTop + 8.0f, 22.0f, dts, ell(detail, dts, innerW - 104.0f));
                drawBar(c, leftX, cTop + 44.0f, innerW, 10.0f, t, track, fillCol);
                TextStyle fts{FontWeight::Regular, 12.5f, dim};
                textVL(c, leftX, cTop + 62.0f, 20.0f, fts, ell(tr("Свободно: ", "Free: ") + freeText, fts, innerW));
            } else {
                TextStyle bigTs{FontWeight::Bold, 38.0f, ink};
                textVL(c, leftX, cTop - 2.0f, 50.0f, bigTs, pctText);
                const float mx = leftX + 128.0f;
                drawBar(c, mx, cTop + 13.0f, 212.0f, 11.0f, t, track, fillCol);
                TextStyle dts{FontWeight::Medium, 13.0f, dim};
                textVL(c, mx, cTop + 34.0f, 22.0f, dts, ell(detail, dts, 212.0f));
                TextStyle fts{FontWeight::Regular, 12.5f, dim};
                textVL(c, mx, cTop + 62.0f, 20.0f, fts, ell(tr("Свободно: ", "Free: ") + freeText, fts, 212.0f));
                TextStyle lts{FontWeight::Regular, 12.5f, dim};
                const float lx = rightX - 128.0f;
                textVR(c, rightX, cTop + 16.0f, 20.0f, lts, tr("Занято: ", "Used: ") + usedText);
                textVR(c, rightX, cTop + 44.0f, 20.0f, lts, tr("Лимит: ", "Limit: ") + totalText);
                (void)lx;
            }
        } else if (chh == 2 && cw == 2) {
            TextStyle bigTs{FontWeight::Bold, 56.0f, ink};
            textVL(c, leftX, cTop + 4.0f, 68.0f, bigTs, pctText);
            drawBar(c, leftX, cTop + 86.0f, innerW, 14.0f, t, track, fillCol);
            TextStyle dts{FontWeight::Medium, 14.0f, dim};
            textVL(c, leftX, cTop + 108.0f, 22.0f, dts, ell(detail, dts, innerW));
            const float rowY = cTop + 154.0f;
            TextStyle lts{FontWeight::Regular, 13.0f, dim};
            TextStyle vts{FontWeight::Medium, 13.0f, ink};
            infoRow(leftX, rowY, innerW, 22.0f, tr("Занято", "Used"), usedText, lts, vts);
            infoRow(leftX, rowY + 28.0f, innerW, 22.0f, tr("Свободно", "Free"), freeText, lts, vts);
            infoRow(leftX, rowY + 56.0f, innerW, 22.0f, tr("Лимит процесса", "Process limit"), totalText, lts, vts);
        } else if (chh == 2 && cw == 3) {
            TextStyle bigTs{FontWeight::Bold, 60.0f, ink};
            textVL(c, leftX, cTop + 2.0f, 72.0f, bigTs, pctText);
            drawBar(c, leftX, cTop + 82.0f, innerW, 16.0f, t, track, fillCol);
            TextStyle dts{FontWeight::Medium, 14.5f, dim};
            textVL(c, leftX, cTop + 106.0f, 22.0f, dts, ell(detail, dts, innerW));
            const float rowY = cTop + 144.0f;
            TextStyle lts{FontWeight::Regular, 13.5f, dim};
            TextStyle vts{FontWeight::Medium, 13.5f, ink};
            infoRow(leftX, rowY, innerW, 22.0f, tr("Занято", "Used"), usedText, lts, vts);
            infoRow(leftX, rowY + 28.0f, innerW, 22.0f, tr("Свободно", "Free"), freeText, lts, vts);
            infoRow(leftX, rowY + 56.0f, innerW, 22.0f, tr("Лимит процесса", "Process limit"), totalText, lts, vts);
        } else {
            // 2x3 portrait: ring gauge, usage bar and detailed rows.
            const float rad = 72.0f, cx = r.cx(), cy = cTop + 86.0f;
            drawRing(c, cx, cy, rad, t, 14.0f, track, fillCol);
            TextStyle pts{FontWeight::Bold, 34.0f, ink};
            textVC(c, cx, cy - 24.0f, 46.0f, pts, pctText);
            TextStyle dts{FontWeight::Medium, 14.0f, dim};
            textVC(c, cx, cy + rad + 14.0f, 22.0f, dts, ell(detail, dts, innerW));
            drawBar(c, leftX, cTop + 214.0f, innerW, 14.0f, t, track, fillCol);
            const float rowY = cTop + 258.0f;
            TextStyle lts{FontWeight::Regular, 13.5f, dim};
            TextStyle vts{FontWeight::Medium, 13.5f, ink};
            infoRow(leftX, rowY, innerW, 22.0f, tr("Занято", "Used"), usedText, lts, vts);
            infoRow(leftX, rowY + 32.0f, innerW, 22.0f, tr("Свободно", "Free"), freeText, lts, vts);
            infoRow(leftX, rowY + 64.0f, innerW, 22.0f, tr("Лимит процесса", "Process limit"), totalText, lts, vts);
            TextStyle note{FontWeight::Regular, 12.0f, dim};
            textVL(c, leftX, cBot - 26.0f, 18.0f, note,
                   tr("Фактически выделено процессу (malloc)", "Actually allocated to the process (malloc)"));
        }
        break;
    }
    case WidgetKind::Storage: {
        const bool known = sysInfo_.storageKnown && sysInfo_.sdTotal > 0;
        const float usedT = known ? 1.0f - std::clamp(static_cast<float>(static_cast<double>(sysInfo_.sdFree) /
                                                                        static_cast<double>(sysInfo_.sdTotal)),
                                                      0.0f, 1.0f)
                                  : 0.0f;
        const uint64_t usedBytes = known && sysInfo_.sdTotal >= sysInfo_.sdFree ? sysInfo_.sdTotal - sysInfo_.sdFree : 0;
        const int usedPct = known ? static_cast<int>(std::lround(usedT * 100.0)) : 0;
        const int freePct = known ? 100 - usedPct : 0;
        const std::string bigText = known ? formatSize(sysInfo_.sdFree) : "—";
        const std::string detail = known ? (tr("Свободно из ", "Free of ") + formatSize(sysInfo_.sdTotal))
                                         : tr("SD-карта недоступна", "SD card unavailable");
        const bool lowSpace = known && sysInfo_.sdTotal > 0 && (sysInfo_.sdFree * 100u / sysInfo_.sdTotal) < 8u;
        const int cw = card.w, chh = card.h;
        if (chh == 1) {
            if (cw == 1) {
                TextStyle bigTs{FontWeight::Bold, 21.0f, ink};
                textVC(c, r.cx(), cTop + 2.0f, 28.0f, bigTs, ell(bigText, bigTs, innerW));
                drawBar(c, leftX, cTop + 34.0f, innerW, 8.0f, usedT, track, fillCol);
                TextStyle dts{FontWeight::Regular, 10.6f, dim};
                textVC(c, r.cx(), cTop + 49.0f, 17.0f, dts,
                       known ? ell(tr("Свободно ", "Free ") + std::to_string(freePct) + "%", dts, innerW)
                             : tr("Недоступно", "Unavailable"));
                TextStyle fts{FontWeight::Regular, 10.0f, dim};
                textVC(c, r.cx(), cTop + 67.0f, 16.0f, fts, known ? ell(detail, fts, innerW) : "");
            } else if (cw == 2) {
                TextStyle bigTs{FontWeight::Bold, 28.0f, ink};
                textVL(c, leftX, cTop + 1.0f, 38.0f, bigTs, ell(bigText, bigTs, 140.0f));
                TextStyle dts{FontWeight::Regular, 13.0f, dim};
                textVR(c, rightX, cTop + 8.0f, 22.0f, dts, ell(detail, dts, innerW - 152.0f));
                drawBar(c, leftX, cTop + 44.0f, innerW, 10.0f, usedT, track, fillCol);
                TextStyle fts{FontWeight::Regular, 12.5f, dim};
                textVL(c, leftX, cTop + 62.0f, 20.0f, fts, known ? tr("Свободно ", "Free ") + std::to_string(freePct) + "%" : "—");
                if (known) textVR(c, rightX, cTop + 62.0f, 20.0f, fts, tr("Занято ", "Used ") + std::to_string(usedPct) + "%");
            } else {
                TextStyle bigTs{FontWeight::Bold, 34.0f, ink};
                textVL(c, leftX, cTop - 1.0f, 44.0f, bigTs, ell(bigText, bigTs, 160.0f));
                TextStyle dts{FontWeight::Medium, 13.5f, dim};
                textVR(c, rightX, cTop + 6.0f, 22.0f, dts, ell(detail, dts, innerW - 176.0f));
                drawBar(c, leftX, cTop + 46.0f, innerW, 12.0f, usedT, track, fillCol);
                TextStyle fts{FontWeight::Regular, 12.5f, dim};
                textVL(c, leftX, cTop + 66.0f, 20.0f, fts, known ? tr("Свободно ", "Free ") + std::to_string(freePct) + "%" : "—");
                textVR(c, rightX, cTop + 66.0f, 20.0f, fts,
                       known ? tr("Занято ", "Used ") + formatSize(usedBytes) + " (" + std::to_string(usedPct) + "%)" : "—");
            }
        } else if (chh == 2 && cw == 2) {
            TextStyle bigTs{FontWeight::Bold, 48.0f, ink};
            textVL(c, leftX, cTop + 4.0f, 60.0f, bigTs, ell(bigText, bigTs, innerW));
            drawBar(c, leftX, cTop + 72.0f, innerW, 14.0f, usedT, track, fillCol);
            TextStyle dts{FontWeight::Medium, 14.0f, dim};
            textVL(c, leftX, cTop + 94.0f, 22.0f, dts, ell(detail, dts, innerW));
            const float rowY = cTop + 138.0f;
            TextStyle lts{FontWeight::Regular, 13.0f, dim};
            TextStyle vts{FontWeight::Medium, 13.0f, ink};
            infoRow(leftX, rowY, innerW, 22.0f, tr("Свободно", "Free"), known ? formatSize(sysInfo_.sdFree) + " (" + std::to_string(freePct) + "%)" : "—", lts, vts);
            infoRow(leftX, rowY + 28.0f, innerW, 22.0f, tr("Занято", "Used"), known ? formatSize(usedBytes) + " (" + std::to_string(usedPct) + "%)" : "—", lts, vts);
            infoRow(leftX, rowY + 56.0f, innerW, 22.0f, tr("Всего", "Total"), known ? formatSize(sysInfo_.sdTotal) : "—", lts, vts);
            if (lowSpace) {
                TextStyle wts{FontWeight::SemiBold, 12.5f, pal_.warning};
                textVL(c, leftX, cBot - 24.0f, 20.0f, wts, tr("Мало свободного места на SD-карте", "Low free space on the SD card"));
            }
        } else if (chh == 2 && cw == 3) {
            TextStyle bigTs{FontWeight::Bold, 54.0f, ink};
            textVL(c, leftX, cTop + 2.0f, 66.0f, bigTs, ell(bigText, bigTs, 260.0f));
            TextStyle dts{FontWeight::Medium, 14.0f, dim};
            textVR(c, rightX, cTop + 14.0f, 22.0f, dts, ell(detail, dts, innerW - 280.0f));
            drawBar(c, leftX, cTop + 76.0f, innerW, 16.0f, usedT, track, fillCol);
            const float rowY = cTop + 116.0f;
            TextStyle lts{FontWeight::Regular, 13.5f, dim};
            TextStyle vts{FontWeight::Medium, 13.5f, ink};
            const float colW = innerW * 0.5f - 12.0f;
            infoRow(leftX, rowY, colW, 22.0f, tr("Свободно", "Free"), known ? formatSize(sysInfo_.sdFree) : "—", lts, vts);
            infoRow(leftX, rowY + 30.0f, colW, 22.0f, tr("Занято", "Used"), known ? formatSize(usedBytes) : "—", lts, vts);
            infoRow(leftX, rowY + 60.0f, colW, 22.0f, tr("Всего", "Total"), known ? formatSize(sysInfo_.sdTotal) : "—", lts, vts);
            const float px = leftX + innerW * 0.54f, pw = rightX - px;
            TextStyle pcts{FontWeight::SemiBold, 12.5f, dim};
            textVL(c, px, rowY, 20.0f, pcts, tr("Свободно ", "Free ") + std::to_string(freePct) + "%");
            drawBar(c, px, rowY + 24.0f, pw, 10.0f, 1.0f - usedT, track, accentCol);
            textVL(c, px, rowY + 44.0f, 20.0f, pcts, tr("Занято ", "Used ") + std::to_string(usedPct) + "%");
            drawBar(c, px, rowY + 68.0f, pw, 10.0f, usedT, track, fillCol);
            if (lowSpace) {
                TextStyle wts{FontWeight::SemiBold, 12.5f, pal_.warning};
                textVL(c, leftX, cBot - 24.0f, 20.0f, wts, tr("Мало свободного места на SD-карте", "Low free space on the SD card"));
            }
        } else {
            // 2x3 portrait storage overview.
            TextStyle bigTs{FontWeight::Bold, 56.0f, ink};
            textVL(c, leftX, cTop + 6.0f, 68.0f, bigTs, ell(bigText, bigTs, innerW));
            TextStyle dts{FontWeight::Medium, 14.5f, dim};
            textVL(c, leftX, cTop + 78.0f, 22.0f, dts, ell(detail, dts, innerW));
            drawBar(c, leftX, cTop + 114.0f, innerW, 16.0f, usedT, track, fillCol);
            const float rowY = cTop + 160.0f;
            TextStyle lts{FontWeight::Regular, 13.5f, dim};
            TextStyle vts{FontWeight::Medium, 13.5f, ink};
            infoRow(leftX, rowY, innerW, 22.0f, tr("Свободно", "Free"), known ? formatSize(sysInfo_.sdFree) + " (" + std::to_string(freePct) + "%)" : "—", lts, vts);
            infoRow(leftX, rowY + 32.0f, innerW, 22.0f, tr("Занято", "Used"), known ? formatSize(usedBytes) + " (" + std::to_string(usedPct) + "%)" : "—", lts, vts);
            infoRow(leftX, rowY + 64.0f, innerW, 22.0f, tr("Всего", "Total"), known ? formatSize(sysInfo_.sdTotal) : "—", lts, vts);
            const float by = rowY + 116.0f;
            TextStyle pcts{FontWeight::SemiBold, 13.0f, dim};
            textVL(c, leftX, by, 20.0f, pcts, tr("Свободно ", "Free ") + std::to_string(freePct) + "%");
            drawBar(c, leftX, by + 26.0f, innerW, 11.0f, 1.0f - usedT, track, accentCol);
            textVL(c, leftX, by + 48.0f, 20.0f, pcts, tr("Занято ", "Used ") + std::to_string(usedPct) + "%");
            drawBar(c, leftX, by + 74.0f, innerW, 11.0f, usedT, track, fillCol);
            if (lowSpace) {
                TextStyle wts{FontWeight::SemiBold, 13.0f, pal_.warning};
                textVL(c, leftX, cBot - 26.0f, 20.0f, wts, tr("Мало свободного места на SD-карте", "Low free space on the SD card"));
            }
        }
        break;
    }
    case WidgetKind::Network: {
        const bool known = sysInfo_.netKnown;
        const bool online = known && sysInfo_.netConnected;
        RGBA iconCol = online ? accentCol : (light || accent ? dim : pal_.textFaint);
        std::string state = !known ? tr("Недоступно", "Unavailable") : (online ? tr("В сети", "Online") : tr("Нет сети", "Offline"));
        std::string sub = online ? (sysInfo_.ip.empty() ? tr("Подключено", "Connected") : sysInfo_.ip)
                                 : (!known ? tr("Состояние сети неизвестно", "Network state unknown")
                                           : tr("Проверьте подключение Wi-Fi", "Check the Wi-Fi connection"));
        const std::string connType = sysInfo_.netType == 1 ? "Wi-Fi" : (sysInfo_.netType == 2 ? tr("Ethernet", "Ethernet") : tr("Неизвестно", "Unknown"));
        const int strength = online ? std::clamp(sysInfo_.wifiStrength, 0, 3) : 0;
        const bool btKnown = sysInfo_.btKnown;
        const bool btOn = btKnown && sysInfo_.btEnabled;
        const std::string btState = !btKnown ? tr("Недоступно", "Unavailable")
                                             : (btOn ? tr("включён", "on") : tr("выключен", "off"));
        const bool btCtrlKnown = sysInfo_.btControllersKnown;
        const int btCtrl = std::max(0, sysInfo_.btControllerCount);
        const std::string btCtrlShort = !btCtrlKnown ? std::string("—")
                                                     : (btCtrl > 0 ? std::to_string(btCtrl) : std::string(tr("нет", "none")));
        const std::string btLine = std::string("Bluetooth: ") + btState;
        const std::string btCtrlLine = tr("BT-контроллеры: ", "BT controllers: ") + btCtrlShort;
        const std::string btCompact = !btKnown ? std::string(tr("BT: —", "BT: —"))
                                               : (std::string("BT: ") + (btOn ? tr("вкл", "on") : tr("выкл", "off")) +
                                                  (btCtrlKnown ? " · " + btCtrlShort : std::string()));
        const RGBA btIconCol = btOn ? accentCol : (light || accent ? dim : pal_.textFaint);
        auto drawWifi = [&](float cx, float cy, float size) {
            drawIcon(c, Icon::Wifi, cx, cy, size, iconCol);
            if (known && !online) c.line(cx - size * 0.42f, cy + size * 0.42f, cx + size * 0.42f, cy - size * 0.42f, 2.2f, pal_.danger);
        };
        const int cw = card.w, chh = card.h;
        if (chh == 1) {
            if (cw == 1) {
                drawWifi(r.cx(), cTop + 15.0f, 27.0f);
                TextStyle sts{FontWeight::SemiBold, 12.2f, online ? ink : dim};
                textVC(c, r.cx(), cTop + 30.0f, 19.0f, sts, ell(state, sts, innerW));
                if (online && !sysInfo_.ip.empty()) {
                    TextStyle ipTs{FontWeight::Regular, 10.4f, dim};
                    textVC(c, r.cx(), cTop + 49.0f, 16.0f, ipTs, ell(sub, ipTs, innerW));
                }
                TextStyle bts{FontWeight::Medium, 10.2f, btKnown ? dim : pal_.textFaint};
                textVC(c, r.cx(), cTop + 66.0f, 17.0f, bts, ell(btCompact, bts, innerW));
            } else if (cw == 2) {
                drawWifi(leftX + 20.0f, cTop + cH * 0.5f - 4.0f, 36.0f);
                const float tx = leftX + 54.0f;
                TextStyle bigTs{FontWeight::SemiBold, 20.0f, online ? ink : dim};
                textVL(c, tx, cTop + 6.0f, 28.0f, bigTs, ell(state, bigTs, 170.0f));
                TextStyle sts{FontWeight::Regular, 12.5f, dim};
                textVL(c, tx, cTop + 36.0f, 22.0f, sts, ell(sub, sts, 170.0f));
                const float bx = rightX - 112.0f;
                signalBars(bx, cTop + 34.0f, strength, iconCol, track, 1.0f);
                TextStyle nts{FontWeight::Regular, 11.5f, dim};
                textVR(c, rightX, cTop + 12.0f, 20.0f, nts, online ? connType : "");
                const float rowY = cTop + 68.0f;
                drawIcon(c, Icon::Bluetooth, leftX + 7.0f, rowY + 9.0f, 13.0f, btIconCol);
                TextStyle bts{FontWeight::Regular, 11.4f, dim};
                textVL(c, leftX + 21.0f, rowY, 18.0f, bts, ell(btLine, bts, innerW - 138.0f));
                textVR(c, rightX, rowY, 18.0f, bts, ell(btCtrlLine, bts, 128.0f));
            } else {
                drawWifi(leftX + 20.0f, cTop + cH * 0.5f, 40.0f);
                const float tx = leftX + 58.0f;
                const float midX = leftX + 218.0f;
                const float btX = rightX - 168.0f;
                TextStyle bigTs{FontWeight::SemiBold, 21.0f, online ? ink : dim};
                textVL(c, tx, cTop + 6.0f, 30.0f, bigTs, ell(state, bigTs, midX - tx - 10.0f));
                TextStyle sts{FontWeight::Regular, 12.8f, dim};
                textVL(c, tx, cTop + 40.0f, 22.0f, sts, ell(sub, sts, midX - tx - 10.0f));
                signalBars(midX, cTop + 24.0f, strength, iconCol, track, 1.2f);
                TextStyle nts{FontWeight::Regular, 12.0f, dim};
                const float midTW = std::max(40.0f, btX - (midX + 30.0f) - 10.0f);
                textVL(c, midX + 30.0f, cTop + 12.0f, 20.0f, nts,
                       ell(online ? connType + " · " + std::to_string(strength) + "/3" : connType, nts, midTW));
                TextStyle nts2{FontWeight::Regular, 11.5f, dim};
                textVL(c, midX + 30.0f, cTop + 44.0f, 20.0f, nts2,
                       ell(std::string("Wi-Fi: ") + (sysInfo_.wirelessEnabled ? tr("вкл", "on") : tr("выкл", "off")), nts2, midTW));
                drawIcon(c, Icon::Bluetooth, btX + 7.0f, cTop + 23.0f, 15.0f, btIconCol);
                TextStyle bts{FontWeight::Medium, 12.0f, dim};
                const float btTW = rightX - (btX + 21.0f);
                textVL(c, btX + 21.0f, cTop + 12.0f, 20.0f, bts, ell(btLine, bts, btTW));
                textVL(c, btX + 21.0f, cTop + 44.0f, 20.0f, nts2, ell(btCtrlLine, nts2, btTW));
            }
        } else if (chh == 2 && cw == 2) {
            const float circleR = 42.0f, cx = r.cx(), cy = cTop + 50.0f;
            c.fillCircle(cx, cy, circleR, alphaOf(ink, light || accent ? 18 : 24));
            c.strokeCircle(cx, cy, circleR, 1.4f, track);
            drawWifi(cx, cy, circleR * 1.02f);
            TextStyle sts{FontWeight::SemiBold, 21.0f, online ? ink : dim};
            textVC(c, cx, cTop + 100.0f, 28.0f, sts, ell(state, sts, innerW));
            TextStyle subTs{FontWeight::Regular, 13.0f, dim};
            textVC(c, cx, cTop + 128.0f, 21.0f, subTs, ell(sub, subTs, innerW));
            const float rowY = cTop + 156.0f;
            TextStyle lts{FontWeight::Regular, 12.6f, dim};
            TextStyle vts{FontWeight::Medium, 12.6f, ink};
            infoRow(leftX, rowY, innerW, 19.0f, tr("Подключение", "Connection"), online ? connType : "—", lts, vts);
            infoRow(leftX, rowY + 22.0f, innerW, 19.0f, tr("Сигнал", "Signal"), online ? std::to_string(strength) + "/3" : "—", lts, vts);
            infoRow(leftX, rowY + 44.0f, innerW, 19.0f, "Wi-Fi", sysInfo_.wirelessEnabled ? tr("включён", "enabled") : tr("выключен", "disabled"), lts, vts);
            infoRow(leftX, rowY + 66.0f, innerW, 19.0f, "Bluetooth", btState, lts, vts);
            infoRow(leftX, rowY + 88.0f, innerW, 19.0f, tr("BT-контроллеры", "BT controllers"), btCtrlShort, lts, vts);
        } else if (chh == 2 && cw == 3) {
            const float circleR = 54.0f, cx = leftX + circleR + 2.0f, cy = cTop + 64.0f;
            c.fillCircle(cx, cy, circleR, alphaOf(ink, light || accent ? 18 : 24));
            c.strokeCircle(cx, cy, circleR, 1.4f, track);
            drawWifi(cx, cy, circleR * 1.03f);
            const float tx = cx + circleR + 22.0f;
            TextStyle sts{FontWeight::SemiBold, 24.0f, online ? ink : dim};
            textVL(c, tx, cTop + 4.0f, 32.0f, sts, ell(state, sts, rightX - tx));
            TextStyle subTs{FontWeight::Regular, 14.0f, dim};
            textVL(c, tx, cTop + 40.0f, 22.0f, subTs, ell(sub, subTs, rightX - tx));
            signalBars(tx, cTop + 90.0f, strength, iconCol, track, 1.3f);
            TextStyle nts{FontWeight::Medium, 12.8f, dim};
            textVL(c, tx + 36.0f, cTop + 78.0f, 22.0f, nts,
                   ell(tr("Сигнал: ", "Signal: ") + std::to_string(strength) + "/3 · " + connType, nts, rightX - (tx + 36.0f)));
            const float rowY = cTop + 148.0f;
            TextStyle lts{FontWeight::Regular, 12.6f, dim};
            TextStyle vts{FontWeight::Medium, 12.6f, ink};
            const float colW = innerW * 0.48f;
            const float rx = leftX + innerW * 0.52f, rw = rightX - rx;
            infoRow(leftX, rowY, colW, 20.0f, tr("IP-адрес", "IP address"), online && !sysInfo_.ip.empty() ? sysInfo_.ip : "—", lts, vts);
            infoRow(leftX, rowY + 27.0f, colW, 20.0f, tr("Подключение", "Connection"), online ? connType : "—", lts, vts);
            infoRow(leftX, rowY + 54.0f, colW, 20.0f, tr("Сигнал", "Signal"), online ? std::to_string(strength) + "/3" : "—", lts, vts);
            infoRow(rx, rowY, rw, 20.0f, "Wi-Fi", sysInfo_.wirelessEnabled ? tr("включён", "enabled") : tr("выключен", "disabled"), lts, vts);
            infoRow(rx, rowY + 27.0f, rw, 20.0f, "Bluetooth", btState, lts, vts);
            infoRow(rx, rowY + 54.0f, rw, 20.0f, tr("BT-контроллеры", "BT controllers"), btCtrlShort, lts, vts);
        } else {
            const float circleR = 60.0f, cx = r.cx(), cy = cTop + 68.0f;
            c.fillCircle(cx, cy, circleR, alphaOf(ink, light || accent ? 18 : 24));
            c.strokeCircle(cx, cy, circleR, 1.4f, track);
            drawWifi(cx, cy, circleR * 1.03f);
            TextStyle sts{FontWeight::SemiBold, 23.0f, online ? ink : dim};
            textVC(c, cx, cTop + 134.0f, 30.0f, sts, ell(state, sts, innerW));
            TextStyle subTs{FontWeight::Regular, 14.0f, dim};
            textVC(c, cx, cTop + 164.0f, 22.0f, subTs, ell(sub, subTs, innerW));
            const float rowY = cTop + 198.0f;
            TextStyle lts{FontWeight::Regular, 13.2f, dim};
            TextStyle vts{FontWeight::Medium, 13.2f, ink};
            infoRow(leftX, rowY, innerW, 21.0f, tr("IP-адрес", "IP address"), online && !sysInfo_.ip.empty() ? sysInfo_.ip : "—", lts, vts);
            infoRow(leftX, rowY + 31.0f, innerW, 21.0f, tr("Подключение", "Connection"), online ? connType : "—", lts, vts);
            infoRow(leftX, rowY + 62.0f, innerW, 21.0f, tr("Сигнал", "Signal"), online ? std::to_string(strength) + "/3" : "—", lts, vts);
            infoRow(leftX, rowY + 93.0f, innerW, 21.0f, "Wi-Fi", sysInfo_.wirelessEnabled ? tr("включён", "enabled") : tr("выключен", "disabled"), lts, vts);
            infoRow(leftX, rowY + 124.0f, innerW, 21.0f, "Bluetooth", btState, lts, vts);
            infoRow(leftX, rowY + 155.0f, innerW, 21.0f, tr("BT-контроллеры", "BT controllers"), btCtrlShort, lts, vts);
            TextStyle note{FontWeight::Regular, 12.0f, dim};
            textVL(c, leftX, cBot - 24.0f, 18.0f, note, tr("Состояние сетевого сервиса консоли", "Console network service state"));
        }
        break;
    }
    case WidgetKind::Controllers: {
        const bool known = sysInfo_.controllersKnown;
        const int count = std::max(0, sysInfo_.controllerCount);
        const std::string num = known ? std::to_string(count) : "—";
        const std::string label = !known ? tr("Недоступно", "Unavailable")
                                         : (count == 0 ? tr("Нет контроллеров", "No controllers")
                                                       : (ru() ? ruControllersLabel(count) : "controllers connected"));
        const bool haveJoy = sysInfo_.joyconLeft.connected || sysInfo_.joyconRight.connected;
        const std::string shortLabel = known ? (count == 0 ? tr("нет", "none") : tr("подключено", "connected")) : tr("Недоступно", "Unavailable");
        // Joy-Con charge is reported separately by joyconLeft/joyconRight. The
        // platform list also contains Joy-Con entries; filter them here so the
        // widget never shows the same Joy-Con batteries twice.
        std::vector<const ControllerPower *> extra;
        extra.reserve(sysInfo_.controllerPower.size());
        for (const auto &cp : sysInfo_.controllerPower) {
            if (cp.name.find("Joy-Con") != std::string::npos) continue;
            extra.push_back(&cp);
        }
        auto powerRow = [&](const ControllerPower &cp, float x, float y, float w, float h, float ts) {
            TextStyle nts{FontWeight::Medium, ts, ink};
            const float nameW = w * 0.56f;
            textVL(c, x, y, h, nts, ell(cp.name, nts, nameW));
            const float bx = x + nameW + 8.0f;
            const float bw = std::max(24.0f, w - nameW - 12.0f);
            if (cp.batteryLevel >= 0 && cp.batteryLevel <= 4) {
                segmentBar(bx, y + h * 0.5f - 4.0f, bw, 8.0f, cp.batteryLevel, 4, cp.charging, track, accentCol);
            } else {
                TextStyle nt{FontWeight::Regular, ts - 1.0f, dim};
                textVR(c, x + w, y, h, nt, "—");
            }
        };
        auto extraText = [&](float x, float y, float w, float h, float ts) {
            TextStyle nts{FontWeight::Regular, ts, dim};
            std::string msg;
            if (!known) msg = tr("Недоступно", "Unavailable");
            else if (!extra.empty()) msg = "";
            else if (!haveJoy && !sysInfo_.controllerNames.empty()) msg = sysInfo_.controllerNames;
            else if (haveJoy) msg = tr("Дополнительные контроллеры не подключены", "No extra controllers");
            else msg = tr("Нет данных", "No data");
            if (!msg.empty()) textVL(c, x, y, h, nts, ell(msg, nts, w));
        };
        const int cw = card.w, chh = card.h;
        if (chh == 1) {
            if (cw == 1) {
                TextStyle bigTs{FontWeight::Bold, 27.0f, ink};
                textVC(c, r.cx(), cTop + 1.0f, 34.0f, bigTs, num);
                TextStyle lts{FontWeight::Regular, 10.5f, dim};
                textVC(c, r.cx(), cTop + 35.0f, 16.0f, lts,
                       known ? (count == 0 ? tr("нет", "none") : tr("подключено", "connected")) : tr("Недоступно", "Unavailable"));
                if (haveJoy) {
                    joyconRow(true, leftX, cTop + 58.0f, innerW, 14.0f, 9.5f, false);
                    joyconRow(false, leftX, cTop + 74.0f, innerW, 14.0f, 9.5f, false);
                } else if (known && !sysInfo_.controllerNames.empty()) {
                    TextStyle nts{FontWeight::Regular, 10.5f, dim};
                    textVC(c, r.cx(), cTop + 64.0f, 18.0f, nts, ell(sysInfo_.controllerNames, nts, innerW));
                }
            } else if (cw == 2) {
                TextStyle bigTs{FontWeight::Bold, 32.0f, ink};
                textVL(c, leftX, cTop + 1.0f, 40.0f, bigTs, num);
                TextStyle lts{FontWeight::Medium, 11.5f, dim};
                textVL(c, leftX, cTop + 42.0f, 18.0f, lts, ell(shortLabel, lts, 108.0f));
                const float px = leftX + 116.0f, pw = rightX - px;
                if (known && !extra.empty()) {
                    const int rows = std::min<int>(2, static_cast<int>(extra.size()));
                    for (int i = 0; i < rows; ++i)
                        powerRow(*extra[static_cast<size_t>(i)], px, cTop + 16.0f + static_cast<float>(i) * 28.0f, pw, 22.0f, 11.5f);
                    if (static_cast<int>(extra.size()) > rows) {
                        TextStyle mts{FontWeight::Regular, 11.0f, dim};
                        textVR(c, rightX, cTop + 66.0f, 18.0f, mts, "+" + std::to_string(static_cast<int>(extra.size()) - rows));
                    }
                } else if (haveJoy) {
                    joyconRow(true, px, cTop + 22.0f, pw, 24.0f, 12.0f, false);
                    joyconRow(false, px, cTop + 52.0f, pw, 24.0f, 12.0f, false);
                } else {
                    extraText(px, cTop + 30.0f, pw, 22.0f, 12.5f);
                }
            } else {
                TextStyle bigTs{FontWeight::Bold, 36.0f, ink};
                textVL(c, leftX, cTop + 1.0f, 44.0f, bigTs, num);
                TextStyle lts{FontWeight::Medium, 12.5f, dim};
                textVL(c, leftX, cTop + 46.0f, 20.0f, lts, ell(shortLabel, lts, 148.0f));
                const float px = leftX + 120.0f, pw = rightX - px;
                if (known && !extra.empty()) {
                    const float midRight = haveJoy ? rightX - 190.0f : rightX;
                    const float rowW = std::max(80.0f, midRight - px);
                    const int rows = std::min<int>(3, static_cast<int>(extra.size()));
                    for (int i = 0; i < rows; ++i)
                        powerRow(*extra[static_cast<size_t>(i)], px, cTop + 6.0f + static_cast<float>(i) * 26.0f, rowW, 20.0f, 11.5f);
                    if (haveJoy) {
                        const float jx = rightX - 176.0f;
                        joyconRow(true, jx, cTop + 24.0f, 176.0f, 22.0f, 11.5f, true);
                        joyconRow(false, jx, cTop + 54.0f, 176.0f, 22.0f, 11.5f, true);
                    }
                } else if (haveJoy) {
                    joyconRow(true, px, cTop + 24.0f, pw, 22.0f, 12.5f, true);
                    joyconRow(false, px, cTop + 54.0f, pw, 22.0f, 12.5f, true);
                } else {
                    extraText(px, cTop + 30.0f, pw, 22.0f, 12.5f);
                }
            }
        } else if (chh == 2 && cw == 2) {
            TextStyle bigTs{FontWeight::Bold, 54.0f, ink};
            textVL(c, leftX, cTop + 2.0f, 66.0f, bigTs, num);
            TextStyle lts{FontWeight::Medium, 13.5f, dim};
            textVL(c, leftX, cTop + 68.0f, 22.0f, lts, ell(label, lts, innerW));
            if (known && !extra.empty()) {
                const int rows = std::min<int>(3, static_cast<int>(extra.size()));
                for (int i = 0; i < rows; ++i)
                    powerRow(*extra[static_cast<size_t>(i)], leftX, cTop + 104.0f + static_cast<float>(i) * 28.0f, innerW, 22.0f, 12.5f);
            } else if (!haveJoy) {
                extraText(leftX, cTop + 110.0f, innerW, 22.0f, 13.0f);
            }
            if (haveJoy) {
                const bool single = extra.empty();
                const float jy = single ? cTop + 128.0f : cBot - 72.0f;
                const float rh = single ? 26.0f : 18.0f;
                const float step = single ? 36.0f : 20.0f;
                const float jfs = single ? 14.0f : 12.0f;
                TextStyle jh{FontWeight::SemiBold, 12.0f, dim};
                textVL(c, leftX, jy, 18.0f, jh, "Joy-Con");
                joyconRow(true, leftX, jy + 28.0f, innerW, rh, jfs, true);
                joyconRow(false, leftX, jy + 28.0f + step, innerW, rh, jfs, true);
            } else {
                const float jy = cBot - 72.0f;
                TextStyle jh{FontWeight::SemiBold, 12.0f, dim};
                textVL(c, leftX, jy, 18.0f, jh, "Joy-Con");
                TextStyle jts{FontWeight::Regular, 11.5f, dim};
                textVL(c, leftX, jy + 28.0f, 20.0f, jts, tr("Не подключены", "Not connected"));
            }
        } else if (chh == 2 && cw == 3) {
            TextStyle bigTs{FontWeight::Bold, 58.0f, ink};
            textVL(c, leftX, cTop + 2.0f, 72.0f, bigTs, num);
            TextStyle lts{FontWeight::Medium, 14.0f, dim};
            textVL(c, leftX, cTop + 74.0f, 22.0f, lts, ell(label, lts, 190.0f));
            const float jh = cTop + 116.0f;
            TextStyle jhts{FontWeight::SemiBold, 12.5f, dim};
            textVL(c, leftX, jh, 20.0f, jhts, "Joy-Con");
            if (haveJoy) {
                joyconRow(true, leftX, jh + 28.0f, 190.0f, 24.0f, 13.0f, true);
                joyconRow(false, leftX, jh + 58.0f, 190.0f, 24.0f, 13.0f, true);
            } else {
                TextStyle jts{FontWeight::Regular, 12.0f, dim};
                textVL(c, leftX, jh + 30.0f, 22.0f, jts, tr("Не подключены", "Not connected"));
            }
            const float px = r.x + r.w * 0.43f, pw = rightX - px;
            TextStyle cap{FontWeight::SemiBold, 12.5f, dim};
            textVL(c, px, cTop + 4.0f, 20.0f, cap, tr("Контроллеры и заряд", "Controllers and charge"));
            if (known && !extra.empty()) {
                const int rows = std::min<int>(4, static_cast<int>(extra.size()));
                for (int i = 0; i < rows; ++i)
                    powerRow(*extra[static_cast<size_t>(i)], px, cTop + 32.0f + static_cast<float>(i) * 32.0f, pw, 24.0f, 13.0f);
            } else if (!haveJoy) {
                extraText(px, cTop + 38.0f, pw, 22.0f, 13.0f);
            }
        } else {
            TextStyle bigTs{FontWeight::Bold, 58.0f, ink};
            textVL(c, leftX, cTop + 4.0f, 72.0f, bigTs, num);
            TextStyle lts{FontWeight::Medium, 15.0f, dim};
            textVL(c, leftX, cTop + 76.0f, 22.0f, lts, ell(label, lts, innerW));
            if (haveJoy && extra.empty()) {
                // Only Joy-Con attached: one large charge section uses the tall card
                // instead of repeating the same batteries in two lists.
                TextStyle jh{FontWeight::SemiBold, 14.5f, dim};
                textVL(c, leftX, cTop + 150.0f, 24.0f, jh, "Joy-Con");
                joyconRow(true, leftX, cTop + 200.0f, innerW, 32.0f, 16.0f, true);
                joyconRow(false, leftX, cTop + 270.0f, innerW, 32.0f, 16.0f, true);
                TextStyle note{FontWeight::Regular, 12.5f, dim};
                textVL(c, leftX, cTop + 342.0f, 22.0f, note,
                       tr("Заряд левого и правого Joy-Con", "Left and right Joy-Con charge"));
            } else {
                TextStyle cap{FontWeight::SemiBold, 12.5f, dim};
                textVL(c, leftX, cTop + 116.0f, 20.0f, cap, tr("Контроллеры", "Controllers"));
                if (known && !extra.empty()) {
                    const int rows = std::min<int>(4, static_cast<int>(extra.size()));
                    for (int i = 0; i < rows; ++i)
                        powerRow(*extra[static_cast<size_t>(i)], leftX, cTop + 144.0f + static_cast<float>(i) * 36.0f, innerW, 26.0f, 14.0f);
                } else {
                    extraText(leftX, cTop + 148.0f, innerW, 24.0f, 13.5f);
                }
                const float jy = cBot - 86.0f;
                TextStyle jh{FontWeight::SemiBold, 12.5f, dim};
                textVL(c, leftX, jy, 20.0f, jh, "Joy-Con");
                if (haveJoy) {
                    joyconRow(true, leftX, jy + 28.0f, innerW, 22.0f, 13.0f, true);
                    joyconRow(false, leftX, jy + 56.0f, innerW, 22.0f, 13.0f, true);
                } else {
                    TextStyle jts{FontWeight::Regular, 12.5f, dim};
                    textVL(c, leftX, jy + 30.0f, 22.0f, jts, tr("Не подключены", "Not connected"));
                }
            }
        }
        break;
    }

    default:
        break;
    }
}

// ---------------------------------------------------------------------------
// Card
// ---------------------------------------------------------------------------

std::string App::widgetSpriteKey(const Card &card, const LibraryItem *it, const RectF &r, bool focused) const {
    WidgetKind kind = WidgetKind::Clock;
    if (it) kind = it->widget;
    else if (startsWith(card.itemId, "widget:")) widgetFromKey(card.itemId.substr(7), kind);
    std::string style = "auto";
    auto st = config_.items.find(card.itemId);
    if (st != config_.items.end() && isValidCoverStyle(st->second.cover)) style = st->second.cover;
    const bool fav = st != config_.items.end() && st->second.favorite;
    std::string k;
    k.reserve(256);
    k += card.itemId;
    k += '|';
    k += std::to_string(static_cast<int>(kind));
    k += '|';
    k += std::to_string(static_cast<int>(std::lround(r.w * 4.0f)));
    k += 'x';
    k += std::to_string(static_cast<int>(std::lround(r.h * 4.0f)));
    k += '|';
    k += style;
    k += focused ? "|1" : "|0";
    k += fav ? "|f1" : "|f0";
    k += '|';
    k += config_.theme;
    k += '|';
    k += config_.accent;
    k += '|';
    k += config_.language;
    k += '|';
    k += std::to_string(static_cast<int>(pal_.accent.r)) + "." + std::to_string(static_cast<int>(pal_.accent.g)) + "." +
         std::to_string(static_cast<int>(pal_.accent.b));
    k += '|';
    k += std::to_string(static_cast<int>(pal_.accent2.r)) + "." + std::to_string(static_cast<int>(pal_.accent2.g)) + "." +
         std::to_string(static_cast<int>(pal_.accent2.b));
    if (kind == WidgetKind::Clock) {
        k += config_.clock24 ? "|c24" : "|c12";
        k += now_.valid ? "|t" : "|t0";
        k += std::to_string(now_.year) + "." + std::to_string(now_.month) + "." + std::to_string(now_.day) + "." +
             std::to_string(now_.wday) + "." + std::to_string(now_.hour) + "." + std::to_string(now_.minute);
    } else if (kind == WidgetKind::Battery) {
        k += sysInfo_.batteryKnown ? "|b1" : "|b0";
        k += std::to_string(sysInfo_.batteryPercent);
        k += sysInfo_.charging ? "|ch1" : "|ch0";
        auto joy = [&](const JoyConPower &j) {
            k += j.connected ? "|j1" : "|j0";
            k += std::to_string(j.batteryLevel);
            k += j.charging ? "|jc1" : "|jc0";
        };
        joy(sysInfo_.joyconLeft);
        joy(sysInfo_.joyconRight);
    } else if (kind == WidgetKind::Memory) {
        k += sysInfo_.memoryKnown ? "|m1" : "|m0";
        k += std::to_string(sysInfo_.memUsed) + "." + std::to_string(sysInfo_.memTotal);
    } else if (kind == WidgetKind::Storage) {
        k += sysInfo_.storageKnown ? "|s1" : "|s0";
        k += std::to_string(sysInfo_.sdFree) + "." + std::to_string(sysInfo_.sdTotal);
    } else if (kind == WidgetKind::Network) {
        k += sysInfo_.netKnown ? "|n1" : "|n0";
        k += sysInfo_.netConnected ? "|nc1" : "|nc0";
        k += sysInfo_.wirelessEnabled ? "|w1" : "|w0";
        k += std::to_string(sysInfo_.wifiStrength) + "." + std::to_string(sysInfo_.netType) + "|" + sysInfo_.ip;
    } else if (kind == WidgetKind::Controllers) {
        k += sysInfo_.controllersKnown ? "|k1" : "|k0";
        k += std::to_string(sysInfo_.controllerCount) + "|" + sysInfo_.controllerNames;
        auto joy = [&](const JoyConPower &j) {
            k += j.connected ? "|j1" : "|j0";
            k += std::to_string(j.batteryLevel);
            k += j.charging ? "|jc1" : "|jc0";
        };
        joy(sysInfo_.joyconLeft);
        joy(sysInfo_.joyconRight);
        for (const auto &cp : sysInfo_.controllerPower) {
            k += "|p";
            k += cp.name;
            k += ':';
            k += std::to_string(cp.batteryLevel);
            k += cp.charging ? "+" : "-";
        }
    }
    return k;
}

void App::drawWidgetCardVisual(Canvas &c, const Card &card, const LibraryItem *it, const RectF &r, float opacity, bool focused,
                               bool held, bool invalid) {
    const float radius = 20.0f;
    c.softShadow(r.x, r.y + (held ? 10.0f : 5.0f), r.w, r.h, radius, focused ? 18.0f : 14.0f, held ? 5.0f : 2.0f, pal_.shadow);
    drawWidget(c, it, card, r, opacity);
    auto st = config_.items.find(card.itemId);
    bool fav = st != config_.items.end() && st->second.favorite;
    if (fav) {
        float fx = r.x + r.w - 26.0f, fy = r.y + 26.0f;
        c.fillCircle(fx, fy, 13.0f, rgba255(8, 11, 22, 160));
        c.strokeCircle(fx, fy, 13.0f, 1.0f, rgba255(255, 255, 255, 54));
        drawIcon(c, Icon::StarFilled, fx, fy, 14.0f, pal_.warning);
    }
    if (focused) {
        const RGBA ca = invalid ? pal_.danger : pal_.accent;
        const RGBA cb = invalid ? pal_.danger : pal_.accent2;
        drawSelectionGlow(c, r, radius, ca, cb, held ? 1.0f : std::max(0.25f, focusPhase()), 14.0f);
    }
}

void App::drawDesktopCard(Canvas &c, int index, const Card &card, const RectF &r, float opacity, bool focused, bool held,
                          bool invalid) {
    (void)index;
    LibraryItem *it = item(card.itemId);
    const bool isWidget = (it && it->type == ObjType::Widget) || card.snapshotType == ObjType::Widget;
    const float radius = 20.0f;
    const bool pending = it && it->pending;
    const bool unavailable = !it || (!pending && !it->available);

    if (isWidget) {
        // The whole desktop scene is cached, so per-widget sprites would only duplicate memory.
        const bool cacheable = false;
        if (cacheable) {
            const std::string key = widgetSpriteKey(card, it, r, focused);
            auto kit = widgetSprites_.find(key);
            constexpr int kPad = 30;
            if (kit == widgetSprites_.end()) {
                if (widgetSprites_.size() >= 12) widgetSprites_.clear();
                const float fx = r.x - std::floor(r.x);
                const float fy = r.y - std::floor(r.y);
                const int sw = static_cast<int>(std::ceil(r.w)) + kPad * 2 + 3;
                const int sh = static_cast<int>(std::ceil(r.h)) + kPad * 2 + 3;
                Canvas sprite(sw, sh);
                sprite.clear(RGBA{0, 0, 0, 0});
                RectF local{static_cast<float>(kPad) + fx, static_cast<float>(kPad) + fy, r.w, r.h};
                drawWidgetCardVisual(sprite, card, it, local, 1.0f, focused, false, false);
                kit = widgetSprites_.emplace(key, std::move(sprite)).first;
            }
            c.blit(kit->second, std::floor(r.x) - static_cast<float>(kPad),
                   std::floor(r.y) - static_cast<float>(kPad), 1.0f);
            return;
        }
        drawWidgetCardVisual(c, card, it, r, opacity, focused, held, invalid);
        return;
    }

    c.softShadow(r.x, r.y + (held ? 10.0f : 5.0f), r.w, r.h, radius, focused ? 18.0f : 14.0f, held ? 5.0f : 2.0f, pal_.shadow);

    drawCardCover(c, card, it, r, radius, opacity, r.h <= 166.0f);
    if (pal_.chrome == ThemeChrome::SwitchHome) {
        // HOS tile frame: crisp thin light border around every game/homebrew tile.
        c.strokeRoundRect(r.x + 0.5f, r.y + 0.5f, r.w - 1.0f, r.h - 1.0f, std::max(0.0f, radius - 0.5f), 1.5f,
                          rgba255(255, 255, 255, 86));
    }

    std::string style = "auto";
    auto st = config_.items.find(card.itemId);
    if (st != config_.items.end() && isValidCoverStyle(st->second.cover)) style = st->second.cover;
    // Win98 auto/dark tiles get a classic blue Windows title plate with white text
    // (never dark ink on a dark cover); explicit "light" style keeps a light caption.
    const bool winTile = pal_.chrome == ThemeChrome::Win98;
    const bool winClassic = winTile && (style == "auto" || style == "dark");
    const bool light = style == "light";
    const bool lightInk = light;
    const bool compact = r.h <= 166.0f;
    RGBA ink = winClassic ? rgb(255, 255, 255) : (lightInk ? ui::inkDark() : rgb(255, 255, 255));
    RGBA inkDim = winClassic ? rgba255(255, 255, 255, 205) : (lightInk ? ui::inkDarkDim() : ui::whiteDim());

    // Legibility scrim at the bottom. Always a real gradient: a solid flat fill
    // here covered the whole tile and made Win98 game cards very dark.
    if (!winClassic) {
        if (light) {
            ui::roundVGradRaw(c, r.x, r.y, r.w, r.h, radius, rgba255(244, 244, 240, 0), rgba255(232, 232, 226, 242),
                              compact ? 0.46f : 0.50f, 1.0f);
        } else {
            ui::roundVGradRaw(c, r.x, r.y, r.w, r.h, radius, rgba255(4, 7, 16, 0), rgba255(4, 7, 16, 214),
                              compact ? 0.30f : 0.42f, 1.0f);
        }
    }

    // Type badge (Homebrew only; widgets have their name chip).
    if ((it && it->type == ObjType::Homebrew) || card.snapshotType == ObjType::Homebrew) {
        std::string label = (compact && r.w < 220.0f) ? "NRO" : "Homebrew";
        TextStyle bts{FontWeight::SemiBold, 12.0f, rgb(255, 255, 255)};
        float bw = text_.width(bts, label) + 20.0f;
        float bx = r.x + 12.0f, by = r.y + 12.0f, bh = 24.0f;
        c.fillRoundRect(bx, by, bw, bh, 12.0f, rgba255(8, 11, 22, 160));
        c.strokeRoundRect(bx + 0.5f, by + 0.5f, bw - 1.0f, bh - 1.0f, 11.5f, 1.0f, rgba255(255, 255, 255, 48));
        textVC(c, bx + bw * 0.5f, by, bh, bts, label);
    }

    // Favorite chip.
    bool fav = st != config_.items.end() && st->second.favorite;
    if (fav) {
        float fx = r.x + r.w - 25.0f, fy = r.y + 25.0f;
        c.fillCircle(fx, fy, 13.0f, rgba255(8, 11, 22, 160));
        c.strokeCircle(fx, fy, 13.0f, 1.0f, rgba255(255, 255, 255, 54));
        drawIcon(c, Icon::StarFilled, fx, fy, 14.0f, pal_.warning);
    }

    // Title + subtitle.
    const float pad = compact ? 14.0f : 18.0f;
    const float maxW = r.w - pad * 2.0f;
    if (winClassic) {
        // Authentic Windows title-bar plate across the bottom of the tile: rounded
        // blue bar, bold white title and light subtitle (matches the widget plates).
        const float plateX = r.x + 5.0f, plateW = std::max(40.0f, r.w - 10.0f);
        const float textX = plateX + 10.0f;
        const float textMaxW = std::max(20.0f, plateW - 20.0f);
        if (compact) {
            const float plateH = 28.0f;
            const float plateY = r.y + r.h - 5.0f - plateH;
            ui::roundRectRaw(c, plateX, plateY, plateW, plateH, 6.0f, pal_.accent);
            ui::roundStrokeRaw(c, plateX + 0.5f, plateY + 0.5f, plateW - 1.0f, plateH - 1.0f, 6.0f, 1.0f,
                               rgba255(255, 255, 255, 120));
            TextStyle ts{FontWeight::Bold, r.w < 220.0f ? 13.5f : 16.0f, ink};
            textVL(c, textX, plateY, plateH, ts, text_.ellipsize(textMaxW, ts, cardTitle(card)));
        } else {
            const float titleSize = r.h >= 480.0f ? 21.0f : (r.w >= 500.0f ? 22.0f : 20.0f);
            TextStyle ts{FontWeight::Bold, titleSize, ink};
            TextStyle ss{FontWeight::Medium, 13.0f, inkDim};
            const float tlh = text_.lineHeight(ts.weight, ts.size);
            const float slh = text_.lineHeight(ss.weight, ss.size);
            auto lines = text_.wrap(textMaxW, ts, cardTitle(card), 2);
            if (lines.empty()) lines.push_back("");
            const float plateH = static_cast<float>(lines.size()) * tlh + slh + 14.0f;
            const float plateY = r.y + r.h - 5.0f - plateH;
            ui::roundRectRaw(c, plateX, plateY, plateW, plateH, 7.0f, pal_.accent);
            ui::roundStrokeRaw(c, plateX + 0.5f, plateY + 0.5f, plateW - 1.0f, plateH - 1.0f, 7.0f, 1.0f,
                               rgba255(255, 255, 255, 120));
            float ly = plateY + 6.0f;
            for (size_t i = 0; i < lines.size(); ++i) {
                text_.draw(c, textX, ly, ts, lines[i]);
                ly += tlh;
            }
            std::string sub = cardSubtitle(it, card, ru());
            text_.drawEllipsized(c, textX, ly + 1.0f, textMaxW, ss, sub);
        }
    } else if (compact) {
        TextStyle ts{FontWeight::SemiBold, r.w < 220.0f ? 14.0f : 17.0f, ink};
        float lh = text_.lineHeight(ts.weight, ts.size);
        float ty = r.y + r.h - pad - lh;
        text_.drawEllipsized(c, r.x + pad, ty, maxW, ts, cardTitle(card));
    } else {
        float titleSize = r.h >= 480.0f ? 21.0f : (r.w >= 500.0f ? 22.0f : 20.0f);
        TextStyle ts{FontWeight::SemiBold, titleSize, ink};
        TextStyle ss{FontWeight::Medium, 13.0f, inkDim};
        float tlh = text_.lineHeight(ts.weight, ts.size);
        float slh = text_.lineHeight(ss.weight, ss.size);
        float subY = r.y + r.h - pad - slh;
        auto lines = text_.wrap(maxW, ts, cardTitle(card), 2);
        if (lines.empty()) lines.push_back("");
        float firstLineY = subY - 3.0f - static_cast<float>(lines.size()) * tlh;
        for (size_t i = 0; i < lines.size(); ++i) text_.draw(c, r.x + pad, firstLineY + static_cast<float>(i) * tlh, ts, lines[i]);
        std::string sub = cardSubtitle(it, card, ru());
        text_.drawEllipsized(c, r.x + pad, subY, maxW, ss, sub);
    }

    // Unavailable / pending overlay.
    if (pending || unavailable) {
        c.fillRoundRect(r.x, r.y, r.w, r.h, radius, rgba255(6, 8, 15, pending ? 118 : 164));
        if (unavailable) {
            std::string label = tr("Недоступно", "Unavailable");
            TextStyle cts{FontWeight::SemiBold, 13.0f, rgb(255, 255, 255)};
            float tw = text_.width(cts, label);
            float cw = (compact && r.w < 220.0f ? 34.0f : 42.0f) + tw + 16.0f;
            float ch = compact ? 30.0f : 34.0f;
            float cx0 = r.x + (r.w - cw) * 0.5f, cy0 = r.y + r.h * 0.40f - ch * 0.5f;
            c.fillRoundRect(cx0, cy0, cw, ch, ch * 0.5f, rgba255(10, 13, 24, 225));
            c.strokeRoundRect(cx0 + 0.5f, cy0 + 0.5f, cw - 1.0f, ch - 1.0f, ch * 0.5f - 0.5f, 1.2f, alphaOf(pal_.warning, 130));
            drawIcon(c, Icon::Warning, cx0 + 18.0f, cy0 + ch * 0.5f, 16.0f, pal_.warning);
            textVL(c, cx0 + 32.0f, cy0, ch, cts, label);
        } else {
            std::string label = tr("Проверка…", "Checking…");
            TextStyle cts{FontWeight::Medium, 12.5f, rgb(255, 255, 255)};
            float tw = text_.width(cts, label);
            float cw = tw + 34.0f, ch = 28.0f;
            float cx0 = r.x + (r.w - cw) * 0.5f, cy0 = r.y + r.h * 0.40f - ch * 0.5f;
            c.fillRoundRect(cx0, cy0, cw, ch, ch * 0.5f, rgba255(10, 13, 24, 210));
            drawSpinner(c, cx0 + 15.0f, cy0 + ch * 0.5f, 5.5f, 3.0f, animTime_ * 5.0f, rgba255(255, 255, 255, 205));
            textVL(c, cx0 + 26.0f, cy0, ch, cts, label);
        }
    }

    // Selection glow: smooth accent -> accent2 halo instead of a thick hard outline.
    if (focused) {
        const RGBA ca = invalid ? pal_.danger : pal_.accent;
        const RGBA cb = invalid ? pal_.danger : pal_.accent2;
        drawSelectionGlow(c, r, radius, ca, cb, held ? 1.0f : std::max(0.25f, focusPhase()), 14.0f);
    }
}

// ---------------------------------------------------------------------------
// Edit guide
// ---------------------------------------------------------------------------

void App::drawEditGuide(Canvas &c) {
    if (config_.desktops.empty()) return;
    const Desktop &d = config_.desktops[static_cast<size_t>(std::clamp(config_.activeDesktop, 0,
                                                                      static_cast<int>(config_.desktops.size()) - 1))];
    for (int row = 0; row < kGridRows; ++row) {
        for (int col = 0; col < kGridCols; ++col) {
            RectF cr = cellRect(col, row, 1, 1);
            c.fillRoundRect(cr.x, cr.y, cr.w, cr.h, 20.0f, rgba255(255, 255, 255, 10));
            c.strokeRoundRect(cr.x + 0.5f, cr.y + 0.5f, cr.w - 1.0f, cr.h - 1.0f, 19.5f, 1.2f, rgba255(255, 255, 255, 36));
        }
    }
    if (heldCard_ >= 0) {
        const bool sameDesk = (heldOrigDesktop_ < 0 || heldOrigDesktop_ == static_cast<int>(config_.activeDesktop));
        const Card &card = (sameDesk && heldCard_ < static_cast<int>(d.cards.size())) ? d.cards[static_cast<size_t>(heldCard_)] : heldSnapshot_;
        if (sameDesk) {
            RectF orig = cellRect(heldOrigCol_, heldOrigRow_, card.w, card.h);
            c.fillRoundRect(orig.x, orig.y, orig.w, orig.h, 20.0f, alphaOf(pal_.text, pal_.dark ? 26 : 40));
            c.strokeRoundRect(orig.x + 1.0f, orig.y + 1.0f, orig.w - 2.0f, orig.h - 2.0f, 19.0f, 2.0f,
                              alphaOf(pal_.text, 120));
        }
        const int ignoreIdx = sameDesk ? heldCard_ : -1;
        const bool dup = !sameDesk && findCardIndex(d, card.itemId) >= 0;
        RectF cur = cellRect(editCursorCol_, editCursorRow_, card.w, card.h);
        bool fits = cardFits(d, editCursorCol_, editCursorRow_, card.w, card.h, ignoreIdx) && !dup;
        RGBA col = fits ? pal_.accent : pal_.danger;
        c.fillRoundRect(cur.x, cur.y, cur.w, cur.h, 20.0f, alphaOf(col, 46));
        c.strokeRoundRect(cur.x + 1.0f, cur.y + 1.0f, cur.w - 2.0f, cur.h - 2.0f, 19.0f, 2.5f, col);
        drawDesktopCard(c, 0, card, cur, 1.0f, true, true, !fits);
    } else {
        RectF cur = cellRect(editCursorCol_, editCursorRow_, 1, 1);
        c.fillRoundRect(cur.x, cur.y, cur.w, cur.h, 20.0f, alphaOf(pal_.accent, 36));
        c.strokeRoundRect(cur.x + 1.0f, cur.y + 1.0f, cur.w - 2.0f, cur.h - 2.0f, 19.0f, 2.6f, pal_.accent);
    }
}

// ---------------------------------------------------------------------------
// Desktop screen
// ---------------------------------------------------------------------------

void App::renderDesktopVisuals(Canvas &c) {
    if (config_.desktops.empty()) return;
    const int di = std::clamp(config_.activeDesktop, 0, static_cast<int>(config_.desktops.size()) - 1);
    const Desktop &d = config_.desktops[static_cast<size_t>(di)];

    if (d.cards.empty()) {
        if (editMode_) {
            drawEditGuide(c);
        } else {
            const float pw = 580.0f, ph = 270.0f;
            const float px = 640.0f - pw * 0.5f, py = 356.0f - ph * 0.5f;
            drawGlass(c, px, py, pw, ph, 26.0f, false, true);
            c.fillCircle(640.0f, py + 62.0f, 32.0f, alphaOf(pal_.accent, 38));
            c.strokeCircle(640.0f, py + 62.0f, 32.0f, 1.4f, alphaOf(pal_.accent, 100));
            drawIcon(c, Icon::Home, 640.0f, py + 62.0f, 28.0f, pal_.accent);
            TextStyle ts{FontWeight::SemiBold, 22.0f, pal_.text};
            textVC(c, 640.0f, py + 102.0f, 32.0f, ts, tr("Стол пуст", "This desktop is empty"));
            TextStyle sub{FontWeight::Regular, 14.0f, pal_.textDim};
            auto lines = text_.wrap(pw - 88.0f, sub,
                                    tr("Откройте библиотеку и добавьте игры, Homebrew или виджеты. Раскладку можно менять в "
                                       "режиме редактирования (ZL).",
                                       "Open the library to add games, homebrew or widgets. Rearrange tiles in edit mode (ZL)."),
                                    2);
            float ly = py + 140.0f;
            for (const auto &l : lines) {
                textVC(c, 640.0f, ly, 20.0f, sub, l);
                ly += 21.0f;
            }
            const float bw = 224.0f, bh = 44.0f, bx = 640.0f - bw * 0.5f, by = py + ph - 22.0f - bh;
            ui::roundVGrad(c, bx, by, bw, bh, 22.0f, pal_.accent, pal_.accent2);
            c.strokeRoundRect(bx + 0.5f, by + 0.5f, bw - 1.0f, bh - 1.0f, 21.5f, 1.0f, rgba255(255, 255, 255, 80));
            TextStyle bs{FontWeight::SemiBold, 15.0f, pal_.onAccent};
            textVC(c, 640.0f, by, bh, bs, tr("Открыть библиотеку", "Open library"));
            addHit("dock:library", bx, by, bw, bh);
        }
    } else {
        const int focus = deskFocusIndex_;
        for (int i = 0; i < static_cast<int>(d.cards.size()); ++i) {
            if (editMode_ && heldCard_ >= 0 && i == heldCard_ && di == heldOrigDesktop_) continue;
            const Card &card = d.cards[static_cast<size_t>(i)];
            if (renderTrace_) {
                LOG_INFO("render: desktop card %d begin id=%s type=%d col=%d row=%d %dx%d", i, card.itemId.c_str(),
                         static_cast<int>(card.snapshotType), card.col, card.row, card.w, card.h);
            }
            bool focused = (i == focus) && !editMode_;
            float grow = 0.0f;
            if (focused) {
                grow = 3.2f * (config_.animations ? ui::easeOutCubic(ui::clamp01(focusAnim_)) : 1.0f);
                if (config_.reduceMotion) grow *= 0.5f;
            }
            RectF r = morphRectFor(card.itemId, cardScreenRect(card, grow));
            drawDesktopCard(c, i, card, r, 1.0f, focused, false, false);
            if (renderTrace_) LOG_INFO("render: desktop card %d done", i);
        }
        if (editMode_) drawEditGuide(c);
    }
}

void App::renderDesktopHitsAndHints(Canvas &c, const Desktop &d) {
    // Hit regions.
    if (editMode_) {
        for (int row = 0; row < kGridRows; ++row) {
            for (int col = 0; col < kGridCols; ++col) {
                RectF r = cellRect(col, row, 1, 1);
                addHit("edit:cell:" + std::to_string(col) + ":" + std::to_string(row), r.x, r.y, r.w, r.h);
            }
        }
    } else if (overlay_ == Overlay::None) {
        for (int i = 0; i < static_cast<int>(d.cards.size()); ++i) {
            const Card &card = d.cards[static_cast<size_t>(i)];
            RectF r = cardScreenRect(card);
            addHit("card:" + std::to_string(i), r.x, r.y, r.w, r.h);
            addHit("card:more:" + std::to_string(i), r.x + r.w - 46.0f, r.y, 46.0f, 46.0f);
        }
    }

    // Hints.
    if (editMode_) {
        std::vector<HintItem> left, right;
        bool holding = heldCard_ >= 0;
        left.push_back({"A", holding ? tr("Положить", "Drop") : tr("Взять", "Pick up")});
        left.push_back({"X", tr("Действия", "Actions")});
        left.push_back({"Y", tr("Избранное", "Favorite")});
        left.push_back({"B", holding ? tr("Отмена", "Cancel") : tr("Готово", "Done")});
        right.push_back({"D-Pad", holding ? tr("Двигать", "Move") : tr("Курсор", "Cursor")});
        right.push_back({"ZL", tr("Выйти", "Exit")});
        drawHints(c, left, right);
    } else {
        std::vector<HintItem> left, right;
        left.push_back({"A", tr("Открыть", "Open")});
        left.push_back({"X", tr("Меню", "Menu")});
        left.push_back({"Y", tr("В избранное", "Favorite")});
        right.push_back({"ZL", tr("Редактировать", "Edit")});
        right.push_back({"−", tr("Настройки", "Settings")});
        drawHints(c, left, right);
    }
}

std::string App::desktopSceneCacheKey(int di) const {
    std::string k;
    k.reserve(1024);
    auto add = [&](const std::string &v) { k += std::to_string(v.size()); k += ':'; k += v; };
    add(config_.theme);
    add(config_.accent);
    add(config_.language);
    add(config_.wallpaperEffects ? "fx1" : "fx0");
    add(std::to_string(di));
    if (config_.desktops.empty()) return k;
    const Desktop &d = config_.desktops[static_cast<size_t>(std::clamp(di, 0, static_cast<int>(config_.desktops.size()) - 1))];
    add(config_.font);
    add(std::to_string(config_.uiScale));
    // Only visible widgets can invalidate this transparent layer. In particular
    // an allocation on another page must not evict a page of games.
    auto has = [&](const char *id) {
        return std::any_of(d.cards.begin(), d.cards.end(), [id](const Card &c) { return c.itemId == id; });
    };
    if (has("widget:clock")) {
        add(now_.valid ? "t1" : "t0");
        add(std::to_string(now_.year) + "." + std::to_string(now_.month) + "." + std::to_string(now_.day) + "." +
            std::to_string(now_.wday) + "." + std::to_string(now_.hour) + "." + std::to_string(now_.minute));
        add(config_.clock24 ? "c24" : "c12");
    }
    const bool battery = has("widget:battery"), controllers = has("widget:controllers");
    if (battery) {
        add(sysInfo_.batteryKnown ? "b1" : "b0");
        add(std::to_string(sysInfo_.batteryPercent));
        add(sysInfo_.charging ? "ch1" : "ch0");
    }
    auto addJoy = [&](const JoyConPower &j) {
        add(j.connected ? "j1" : "j0");
        add(std::to_string(j.batteryLevel));
        add(j.charging ? "jc1" : "jc0");
    };
    if (battery || controllers) {
        addJoy(sysInfo_.joyconLeft);
        addJoy(sysInfo_.joyconRight);
    }
    if (has("widget:memory")) {
        add(sysInfo_.memoryKnown ? "m1" : "m0");
        add(formatSize(sysInfo_.memUsed) + "." + formatSize(sysInfo_.memTotal));
    }
    if (has("widget:storage")) {
        add(sysInfo_.storageKnown ? "s1" : "s0");
        add(formatSize(sysInfo_.sdFree) + "." + formatSize(sysInfo_.sdTotal));
    }
    if (has("widget:network")) {
        add(sysInfo_.netKnown ? "n1" : "n0");
        add(sysInfo_.netConnected ? "nc1" : "nc0");
        add(sysInfo_.wirelessEnabled ? "w1" : "w0");
        add(std::to_string(sysInfo_.wifiStrength) + "." + std::to_string(sysInfo_.netType) + "|" + sysInfo_.ip);
        add(sysInfo_.btKnown ? "bt1" : "bt0");
        add(sysInfo_.btEnabled ? "bte1" : "bte0");
        add(sysInfo_.btControllersKnown ? "btc1" : "btc0");
        add(std::to_string(sysInfo_.btControllerCount));
    }
    if (controllers) {
        add(sysInfo_.controllersKnown ? "k1" : "k0");
        add(std::to_string(sysInfo_.controllerCount) + "|" + sysInfo_.controllerNames);
        for (const auto &cp : sysInfo_.controllerPower) {
            add(cp.name + ":" + std::to_string(cp.batteryLevel) + (cp.charging ? "+" : "-"));
        }
    }
    add(std::to_string(d.cards.size()));
    for (const Card &card : d.cards) {
        add(card.itemId);
        add(std::to_string(card.col) + "," + std::to_string(card.row) + "," + std::to_string(card.w) + "," +
            std::to_string(card.h));
        add(card.snapshotTitle);
        add(std::to_string(static_cast<int>(card.snapshotType)));
        auto st = config_.items.find(card.itemId);
        if (st != config_.items.end()) {
            add(st->second.favorite ? "f1" : "f0");
            add(st->second.cover);
            add(st->second.customTitle);
        } else {
            add("f0"); add("auto"); add("");
        }
        const LibraryItem *it = nullptr;
        auto iit = items_.find(card.itemId);
        if (iit != items_.end()) it = &iit->second;
        if (it) {
            add(it->title);
            add(it->author);
            add(it->version);
            add(std::to_string(static_cast<int>(it->type)));
            add(it->available ? "a1" : "a0");
            add(it->pending ? "p1" : "p0");
            add(it->unavailableReason);
            add(std::to_string(it->iconState));
            add(it->icon.valid() ? "i1" : "i0");
        } else {
            add("noitem");
        }
    }
    return k;
}

void App::drawDesktopFocusHighlight(Canvas &c, const Desktop &d) const {
    if (editMode_ || deskFocusIndex_ < 0 || deskFocusIndex_ >= static_cast<int>(d.cards.size())) return;
    const Card &card = d.cards[static_cast<size_t>(deskFocusIndex_)];
    const RectF r = cardScreenRect(card);
    const float ph = focusPhase();
    drawSelectionGlow(c, r, 20.0f, pal_.accent, pal_.accent2, std::max(0.20f, ph), 15.0f);
    if (pal_.chrome == ThemeChrome::SwitchHome) {
        // HOS HOME shows the selected game's title in neon cyan above the tile row.
        auto iit = items_.find(card.itemId);
        const bool isWidget =
            card.snapshotType == ObjType::Widget || (iit != items_.end() && iit->second.type == ObjType::Widget);
        if (!isWidget) {
            const std::string title = cardTitle(card);
            if (!title.empty()) {
                const uint8_t aTitle = static_cast<uint8_t>(std::clamp(238.0f * ph, 0.0f, 255.0f));
                c.fillRoundRect(65.0f, 76.0f, 11.0f, 11.0f, 2.0f, alphaOf(pal_.accent, aTitle));
                TextStyle tts{FontWeight::SemiBold, 15.0f, alphaOf(pal_.accent, aTitle)};
                text_.drawEllipsized(c, 84.0f, 67.0f, 560.0f, tts, title);
            }
        }
    }
}

void App::drawDesktopSuspendedGlow(Canvas &c, const Desktop &d) const {
    const std::string suspendedId = platform_.suspendedHomeAppId();
    if (suspendedId.empty()) return;
    for (const Card &card : d.cards) {
        if (card.itemId != suspendedId) continue;
        drawSuspendedGlow(c, cardScreenRect(card), 20.0f);
        break;
    }
}

void App::renderDesktop(Canvas &c) {
    if (config_.desktops.empty()) return;
    using Clock = std::chrono::steady_clock;
    const auto sceneStart = Clock::now();
    pageSceneHit_ = pageBgHit_ = false;
    pageSceneMs_ = pageBgMs_ = 0;
    const int di = std::clamp(config_.activeDesktop, 0, static_cast<int>(config_.desktops.size()) - 1);
    const Desktop &d = config_.desktops[static_cast<size_t>(di)];
    const bool cacheAllowed = cardMorphs_.empty() && !d.cards.empty();
    if (cacheAllowed) {
        // Cache only the desktop foreground (cards/widgets) on a transparent
        // canvas; the wallpaper is drawn separately so its gyroscope parallax can
        // shift without rebuilding the expensive card layer.
        const std::string key = desktopSceneCacheKey(di);
        const bool compatible = desktopSceneValid_ && desktopSceneCache_.w == c.w && desktopSceneCache_.h == c.h;
        pageSceneHit_ = compatible && desktopSceneKey_ == key;
        if (compatible && !pageSceneHit_ && sceneDesktop_ != di) {
            trimPageHistory();
            pageSceneHit_ = sceneHistory_.exchange(desktopSceneCache_, desktopSceneKey_, key,
                platform_.canCachePages(desktopSceneCache_.px.size() * sizeof(RGBA)));
            if (pageSceneHit_) {
                desktopSceneKey_ = key;
                ++pageReuseCount_;
            }
        }
        sceneDesktop_ = di;
        if (!pageSceneHit_) {
            if (desktopSceneCache_.w != c.w || desktopSceneCache_.h != c.h) desktopSceneCache_.resize(c.w, c.h);
            desktopSceneCache_.clear(RGBA{0, 0, 0, 0});
            const int savedFocus = deskFocusIndex_;
            const bool savedEdit = editMode_;
            deskFocusIndex_ = -1;
            editMode_ = false;
            renderDesktopVisuals(desktopSceneCache_);
            deskFocusIndex_ = savedFocus;
            editMode_ = savedEdit;
            desktopSceneKey_ = key;
            desktopSceneValid_ = true;
        }
        const auto bgStart = Clock::now();
        pageSceneMs_ = std::chrono::duration<float, std::milli>(bgStart - sceneStart).count();
        drawBackground(c);
        pageBgMs_ = std::chrono::duration<float, std::milli>(Clock::now() - bgStart).count();
        c.blit(desktopSceneCache_, 0, 0, 1.0f);
        if (editMode_) {
            drawEditGuide(c);
        } else if (overlay_ == Overlay::None) {
            drawDesktopFocusHighlight(c, d);
            drawDesktopSuspendedGlow(c, d);
        }
        renderDesktopHitsAndHints(c, d);
        return;
    }
    drawBackground(c);
    const auto visualsStart = Clock::now();
    pageBgMs_ = std::chrono::duration<float, std::milli>(visualsStart - sceneStart).count();
    renderDesktopVisuals(c);
    pageSceneMs_ = std::chrono::duration<float, std::milli>(Clock::now() - visualsStart).count();
    if (!editMode_ && overlay_ == Overlay::None) drawDesktopSuspendedGlow(c, d);
    renderDesktopHitsAndHints(c, d);
}

