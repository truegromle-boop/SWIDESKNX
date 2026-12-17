#include "app.h"
#include "icons.h"
#include "log.h"
#include "ui_draw.h"

#include <algorithm>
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

void App::drawFallbackCover(Canvas &c, const Card &card, const RectF &r, float radius, float opacity, bool compact) {
    const uint32_t hsh = hashStr(card.itemId);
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
    RGBA ink = (light || accent) ? rgba255(20, 26, 44, alpha) : rgba255(255, 255, 255, alpha);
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
    const bool light = style == "light", accent = style == "accent", dark = style == "dark";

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
        ink = pal_.text;
        dim = pal_.textDim;
        track = alphaOf(pal_.text, 40);
        fillCol = pal_.accent;
        accentCol = pal_.accent;
        chipFill = pal_.chip;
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
    if (pal_.retroBevel) {
        c.fillRect(r.x, r.y, r.w, r.h, top);
        c.fillRect(r.x, r.y, r.w, 2.0f, rgb(255, 255, 255));
        c.fillRect(r.x, r.y, 2.0f, r.h, rgb(255, 255, 255));
        c.fillRect(r.x, r.y + r.h - 2.0f, r.w, 2.0f, rgb(64, 64, 64));
        c.fillRect(r.x + r.w - 2.0f, r.y, 2.0f, r.h, rgb(64, 64, 64));
        c.fillRect(r.x + 2.0f, r.y + 2.0f, r.w - 4.0f, 1.0f, rgb(223, 223, 223));
        c.fillRect(r.x + 2.0f, r.y + 2.0f, 1.0f, r.h - 4.0f, rgb(223, 223, 223));
        c.fillRect(r.x + 2.0f, r.y + r.h - 3.0f, r.w - 4.0f, 1.0f, rgb(128, 128, 128));
        c.fillRect(r.x + r.w - 3.0f, r.y + 2.0f, 1.0f, r.h - 4.0f, rgb(128, 128, 128));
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

    // Widget name chip (top-left).
    const bool compactW = r.w < 220.0f;
    const float chipH = compactW ? 24.0f : 26.0f;
    const std::string wname = widgetName(kind);
    TextStyle cts{accent ? FontWeight::SemiBold : FontWeight::SemiBold, compactW ? 11.5f : 12.5f, ink};
    float ctw = text_.width(cts, wname);
    float chipW = 10.0f + 14.0f + 6.0f + ctw + 12.0f;
    float chipX = r.x + 14.0f, chipY = r.y + 14.0f;
    c.fillRoundRect(chipX, chipY, chipW, chipH, chipH * 0.5f, chipFill);
    c.strokeRoundRect(chipX + 0.5f, chipY + 0.5f, chipW - 1.0f, chipH - 1.0f, chipH * 0.5f, 1.0f, chipStroke);
    drawWidgetGlyph(c, kind, chipX + 17.0f, chipY + chipH * 0.5f, 14.0f, ink);
    textVL(c, chipX + 30.0f, chipY, chipH, cts, wname);

    const float cTop = chipY + chipH + 10.0f;
    const float cBot = r.y + r.h - 16.0f;
    const float cH = cBot - cTop;
    const float leftX = r.x + 20.0f, rightX = r.x + r.w - 20.0f, innerW = r.w - 40.0f;
    const bool wide = (r.w >= 300.0f && r.h <= 166.0f);
    const bool tall = r.h >= 480.0f;
    const bool largeW = r.w >= 500.0f;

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
        const std::string timeSec = formatTime(now_, true);
        const std::string dateS = now_.valid ? formatDateShort(now_) : "—";
        const std::string wd = now_.valid ? weekdayName(now_.wday, ru()) : "";
        const std::string yr = now_.valid ? std::to_string(now_.year) : "";
        const std::string secOnly = timeSec.size() >= 8 ? timeSec.substr(6) : "";
        auto drawMonthCalendar = [&](float x, float y, float w, float h, float titleSize, float cellSize) {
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
            TextStyle mts{FontWeight::SemiBold, titleSize, ink};
            textVL(c, x, y, titleSize * 1.35f, mts, title);
            const float colW = w / 7.0f;
            const float headY = y + titleSize * 1.30f + 2.0f;
            TextStyle wdTs{FontWeight::Medium, cellSize * 0.66f, dim};
            for (int i = 0; i < 7; ++i) {
                textVC(c, x + colW * (static_cast<float>(i) + 0.5f), headY, cellSize * 1.1f, wdTs, ru() ? ruWd[i] : enWd[i]);
            }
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
            const float gridY = headY + cellSize * 1.22f;
            const float availH = y + h - gridY;
            float rowH = availH / static_cast<float>(rows);
            const float capH = cellSize * 1.55f;
            if (rowH > capH) rowH = capH;
            if (rowH < cellSize * 1.05f) rowH = cellSize * 1.05f;
            TextStyle dayTs{FontWeight::Medium, cellSize * 0.66f, ink};
            TextStyle dayDim{FontWeight::Regular, cellSize * 0.66f, dim};
            TextStyle todayTs{FontWeight::Bold, cellSize * 0.66f, pal_.onAccent};
            for (int d = 1; d <= days; ++d) {
                const int slot = firstMon + d - 1;
                const int col = slot % 7;
                const int row = slot / 7;
                const float cx = x + colW * (static_cast<float>(col) + 0.5f);
                const float cy = gridY + static_cast<float>(row) * rowH + rowH * 0.5f;
                const float textH = cellSize * 1.25f;
                if (d == now_.day) {
                    const float rr = std::min(rowH, colW) * 0.42f;
                    c.fillCircle(cx, cy, rr, alphaOf(pal_.accent, 240));
                    textVC(c, cx, cy - textH * 0.5f, textH, todayTs, std::to_string(d));
                } else if (col >= 5) {
                    textVC(c, cx, cy - textH * 0.5f, textH, dayDim, std::to_string(d));
                } else {
                    textVC(c, cx, cy - textH * 0.5f, textH, dayTs, std::to_string(d));
                }
            }
        };
        if (compactW) {
            TextStyle bigTs{FontWeight::Bold, 27.0f, ink};
            textVC(c, r.cx(), cTop + 2.0f, 36.0f, bigTs, timeStr);
            TextStyle dts{FontWeight::Medium, 12.0f, dim};
            textVC(c, r.cx(), cTop + 38.0f, 18.0f, dts, dateS);
            TextStyle wts{FontWeight::Regular, 10.5f, dim};
            textVC(c, r.cx(), cTop + 58.0f, 16.0f, wts, ell(wd, wts, innerW));
        } else if (wide) {
            const float bigSize = largeW ? 52.0f : 42.0f;
            TextStyle bigTs{FontWeight::Bold, bigSize, ink};
            textVL(c, leftX, cTop - 4.0f, cH + 8.0f, bigTs, timeStr);
            if (largeW) {
                TextStyle secTs{FontWeight::Medium, 14.0f, dim};
                textVL(c, leftX + text_.width(bigTs, timeStr) + 10.0f, cTop + cH * 0.5f + 6.0f, 22.0f, secTs, secOnly);
            }
            TextStyle dts{FontWeight::SemiBold, 15.0f, ink};
            dts.color.a = 228;
            textVR(c, rightX, cTop + 4.0f, 24.0f, dts, dateS);
            TextStyle wts{FontWeight::Regular, 13.0f, dim};
            textVR(c, rightX, cTop + 30.0f, 22.0f, wts, wd);
            if (largeW) {
                TextStyle yts{FontWeight::Regular, 12.0f, dim};
                textVR(c, rightX, cTop + 54.0f, 20.0f, yts, yr);
            } else if (now_.valid) {
                TextStyle sts{FontWeight::Regular, 11.5f, dim};
                textVR(c, rightX, cTop + 52.0f, 18.0f, sts, secOnly + tr(" сек", " sec"));
            }
        } else if (tall) {
            // Portrait widget: compact clock header + month calendar.
            TextStyle bigTs{FontWeight::Bold, 46.0f, ink};
            textVL(c, leftX, cTop - 2.0f, 56.0f, bigTs, timeStr);
            TextStyle dts{FontWeight::Medium, 14.5f, dim};
            textVL(c, leftX, cTop + 52.0f, 22.0f, dts, dateS);
            TextStyle wts{FontWeight::Regular, 13.0f, dim};
            textVR(c, rightX, cTop + 52.0f, 22.0f, wts, now_.valid ? wd + " · " + yr : "");
            const float calY = cTop + 86.0f;
            drawMonthCalendar(leftX, calY, innerW, std::max(120.0f, cBot - calY), 18.0f, 17.0f);
        } else if (largeW) {
            // Wide/large widget: clock column + month calendar.
            TextStyle bigTs{FontWeight::Bold, 48.0f, ink};
            textVL(c, leftX, cTop - 2.0f, 60.0f, bigTs, timeStr);
            TextStyle dts{FontWeight::Medium, 14.5f, dim};
            textVL(c, leftX + 2.0f, cTop + 56.0f, 22.0f, dts, dateS);
            TextStyle wts{FontWeight::Regular, 13.0f, dim};
            textVL(c, leftX + 2.0f, cTop + 80.0f, 20.0f, wts, wd);
            TextStyle yts{FontWeight::Regular, 12.5f, dim};
            textVL(c, leftX + 2.0f, cTop + 102.0f, 20.0f, yts, yr);
            if (now_.valid) {
                TextStyle secTs{FontWeight::SemiBold, 13.0f, dim};
                textVL(c, leftX + 2.0f, cTop + 126.0f, 20.0f, secTs, tr("секунды: ", "seconds: ") + secOnly);
            }
            const float calX = leftX + 188.0f;
            const float calW = rightX - calX;
            drawMonthCalendar(calX, cTop - 2.0f, calW, std::max(140.0f, cBot - cTop + 2.0f), 17.5f, 15.5f);
        } else {
            TextStyle bigTs{FontWeight::Bold, 48.0f, ink};
            textVL(c, leftX, cTop - 2.0f, 60.0f, bigTs, timeStr);
            TextStyle dts{FontWeight::Medium, 14.5f, dim};
            textVL(c, leftX + 2.0f, cTop + 58.0f, 22.0f, dts, dateS);
            TextStyle wts{FontWeight::Regular, 13.0f, dim};
            textVL(c, leftX + 2.0f, cTop + 82.0f, 20.0f, wts, wd);
            TextStyle yts{FontWeight::Regular, 12.0f, dim};
            textVL(c, leftX + 2.0f, cTop + 104.0f, 20.0f, yts, yr);
            float rad = 46.0f;
            float ccx = r.x + r.w - 22.0f - rad;
            float ccy = cTop + cH * 0.64f;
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
                                                               : (pct >= 100 ? tr("Заряжено", "Fully charged")
                                                                             : tr("От аккумулятора", "On battery")));
        auto drawJoyRows = [&](float x, float y, float w, float rowH, float labelSize, bool withState, float gap) {
            joyconRow(true, x, y, w, rowH, labelSize, withState);
            joyconRow(false, x, y + rowH + gap, w, rowH, labelSize, withState);
        };
        if (compactW) {
            float rad = 30.0f, th = 7.0f;
            float cx = r.cx(), cy = cTop + 32.0f;
            drawRing(c, cx, cy, rad, t, th, track, ringFill);
            TextStyle ts{FontWeight::SemiBold, 16.0f, ink};
            textVC(c, cx, cy - 11.0f, 22.0f, ts, pctText);
            const float rowY = cTop + 68.0f;
            if (sysInfo_.joyconLeft.connected || sysInfo_.joyconRight.connected) {
                joyconRow(true, leftX, rowY, innerW, 15.0f, 10.5f, false);
                joyconRow(false, leftX, rowY + 17.0f, innerW, 15.0f, 10.5f, false);
            } else {
                TextStyle jts{FontWeight::Regular, 10.5f, dim};
                textVC(c, cx, rowY + 4.0f, 16.0f, jts, tr("Joy-Con не подключены", "No Joy-Con attached"));
            }
        } else if (wide) {
            float rad = 38.0f, th = 9.0f;
            float cx = r.x + 20.0f + rad, cy = cTop + cH * 0.5f;
            drawRing(c, cx, cy, rad, t, th, track, ringFill);
            TextStyle pts{FontWeight::SemiBold, 16.0f, ink};
            textVC(c, cx, cy - 11.0f, 22.0f, pts, pctText);
            float tx = cx + rad + 22.0f;
            TextStyle bigTs{FontWeight::Bold, largeW ? 34.0f : 30.0f, ink};
            textVL(c, tx, cTop + 2.0f, 40.0f, bigTs, pctText);
            TextStyle sts{FontWeight::Regular, 13.0f, dim};
            textVL(c, tx, cTop + 42.0f, 22.0f, sts, ell(status, sts, largeW ? 170.0f : 120.0f));
            const float jx = largeW ? rightX - 170.0f : rightX - 105.0f;
            drawJoyRows(jx, cTop + 14.0f, largeW ? 170.0f : 105.0f, 22.0f, 11.5f, largeW, 10.0f);
            if (largeW) {
                TextStyle ets{FontWeight::Regular, 12.0f, dim};
                textVL(c, jx, cTop + 68.0f, 18.0f, ets,
                       known ? (sysInfo_.charging ? tr("Питание: адаптер", "Power: adapter")
                                                  : tr("Питание: батарея", "Power: battery"))
                             : "");
            }
        } else if (tall) {
            float rad = 90.0f, th = 16.0f;
            float cx = r.cx(), cy = cTop + cH * 0.30f;
            drawRing(c, cx, cy, rad, t, th, track, ringFill);
            TextStyle pts{FontWeight::Bold, 44.0f, ink};
            textVC(c, cx, cy - 30.0f, 60.0f, pts, pctText);
            TextStyle sts{FontWeight::Medium, 15.0f, dim};
            textVC(c, cx, cy + rad + 16.0f, 24.0f, sts, status);
            const float panelY = cy + rad + 54.0f;
            TextStyle cap{FontWeight::SemiBold, 12.0f, dim};
            textVL(c, leftX, panelY, 20.0f, cap, tr("Заряд консоли", "Console battery"));
            drawBar(c, leftX, panelY + 24.0f, innerW, 10.0f, t, track, fillCol);
            const float jy = panelY + 54.0f;
            TextStyle jh{FontWeight::SemiBold, 12.0f, dim};
            textVL(c, leftX, jy, 20.0f, jh, "Joy-Con");
            drawJoyRows(leftX, jy + 26.0f, innerW, 26.0f, 13.0f, true, 12.0f);
        } else if (largeW) {
            float rad = 82.0f, th = 15.0f;
            float cx = r.x + 28.0f + rad, cy = cTop + cH * 0.44f;
            drawRing(c, cx, cy, rad, t, th, track, ringFill);
            TextStyle pts{FontWeight::Bold, 42.0f, ink};
            textVC(c, cx, cy - 28.0f, 56.0f, pts, pctText);
            TextStyle sts{FontWeight::Medium, 15.0f, dim};
            textVC(c, cx, cy + rad + 16.0f, 24.0f, sts, ell(status, sts, rad * 2.0f + 40.0f));
            float px = r.x + r.w * 0.47f;
            float pw = rightX - px;
            TextStyle cap{FontWeight::SemiBold, 12.5f, dim};
            textVL(c, px, cTop + 6.0f, 20.0f, cap, tr("Аккумулятор консоли", "Console battery"));
            drawBar(c, px, cTop + 32.0f, pw, 10.0f, t, track, fillCol);
            TextStyle vts{FontWeight::Medium, 13.0f, dim};
            textVL(c, px, cTop + 48.0f, 20.0f, vts, known ? pctText + " · " + status : tr("Данные недоступны", "Data unavailable"));
            TextStyle jh{FontWeight::SemiBold, 12.5f, dim};
            textVL(c, px, cTop + 86.0f, 20.0f, jh, "Joy-Con");
            drawJoyRows(px, cTop + 112.0f, pw, 26.0f, 13.5f, true, 12.0f);
            TextStyle note{FontWeight::Regular, 12.0f, dim};
            textVL(c, px, cTop + 182.0f, 20.0f, note,
                   tr("Заряд Joy-Con показан по 4 сегментам", "Joy-Con charge shown in 4 segments"));
        } else {
            float rad = 72.0f, th = 14.0f;
            float cx = r.cx(), cy = cTop + cH * 0.36f;
            drawRing(c, cx, cy, rad, t, th, track, ringFill);
            TextStyle pts{FontWeight::Bold, 36.0f, ink};
            textVC(c, cx, cy - 24.0f, 48.0f, pts, pctText);
            TextStyle sts{FontWeight::Medium, 14.5f, dim};
            textVC(c, cx, cy + rad + 14.0f, 24.0f, sts, status);
            const float jy = cBot - 58.0f;
            TextStyle jh{FontWeight::SemiBold, 12.0f, dim};
            textVL(c, leftX, jy, 18.0f, jh, "Joy-Con");
            drawJoyRows(leftX, jy + 22.0f, innerW, 18.0f, 12.0f, true, 8.0f);
        }
        break;
    }
    case WidgetKind::Memory: {
        const bool known = sysInfo_.memoryKnown && sysInfo_.memTotal > 0;
        float t = known ? std::clamp(static_cast<float>(static_cast<double>(sysInfo_.memUsed) /
                                                        static_cast<double>(sysInfo_.memTotal)),
                                     0.0f, 1.0f)
                        : 0.0f;
        int pct = known ? static_cast<int>(std::lround(t * 100.0)) : 0;
        std::string pctText = known ? std::to_string(pct) + "%" : "—";
        std::string detail = known ? (formatSize(sysInfo_.memUsed) + " " + tr("из", "of") + " " + formatSize(sysInfo_.memTotal))
                                   : tr("Данные недоступны", "Data unavailable");
        std::string freeText = known ? formatSize(sysInfo_.memTotal > sysInfo_.memUsed ? sysInfo_.memTotal - sysInfo_.memUsed : 0)
                                     : "—";
        if (compactW) {
            TextStyle bigTs{FontWeight::Bold, 26.0f, ink};
            textVC(c, r.cx(), cTop + 4.0f, 34.0f, bigTs, pctText);
            drawBar(c, r.x + 18.0f, cTop + 44.0f, r.w - 36.0f, 8.0f, t, track, fillCol);
            TextStyle dts{FontWeight::Regular, 11.5f, dim};
            textVC(c, r.cx(), cTop + 58.0f, 20.0f, dts, ell(detail, dts, r.w - 32.0f));
        } else if (wide) {
            const float blockH = 92.0f;
            float off = std::max(0.0f, (cH - blockH) * 0.5f);
            TextStyle bigTs{FontWeight::Bold, largeW ? 38.0f : 34.0f, ink};
            textVL(c, leftX, cTop + off, 44.0f, bigTs, pctText);
            drawBar(c, leftX, cTop + off + 48.0f, innerW, 9.0f, t, track, fillCol);
            TextStyle dts{FontWeight::Medium, 13.5f, dim};
            std::string memLine = detail;
            if (largeW) memLine += std::string(" · ") + tr("свободно ", "free ") + freeText;
            textVL(c, leftX, cTop + off + 64.0f, 22.0f, dts, ell(memLine, dts, innerW));
        } else if (tall || largeW) {
            float pctSize = tall ? 62.0f : 64.0f;
            float pctH = pctSize * 1.24f;
            float barH = largeW ? 14.0f : 13.0f;
            TextStyle bigTs{FontWeight::Bold, pctSize, ink};
            textVL(c, leftX, cTop + 6.0f, pctH, bigTs, pctText);
            float barY = cTop + 8.0f + pctH + 8.0f;
            drawBar(c, leftX, barY, innerW, barH, t, track, fillCol);
            TextStyle dts{FontWeight::Medium, 14.5f, dim};
            textVL(c, leftX, barY + barH + 12.0f, 24.0f, dts, ell(detail, dts, innerW));
            const float rowY = barY + barH + 48.0f;
            TextStyle lts{FontWeight::Regular, 13.5f, dim};
            TextStyle vts{FontWeight::Medium, 13.5f, ink};
            infoRow(leftX, rowY, innerW, 22.0f, tr("Занято", "Used"), known ? formatSize(sysInfo_.memUsed) : "—", lts, vts);
            infoRow(leftX, rowY + 26.0f, innerW, 22.0f, tr("Свободно", "Free"), freeText, lts, vts);
            infoRow(leftX, rowY + 52.0f, innerW, 22.0f, tr("Всего", "Total"), known ? formatSize(sysInfo_.memTotal) : "—", lts, vts);
            if (tall) {
                // A second visual gauge gives the taller widget extra value.
                TextStyle cap{FontWeight::SemiBold, 12.0f, dim};
                textVL(c, leftX, cBot - 74.0f, 20.0f, cap, tr("Использование памяти", "Memory usage"));
                drawBar(c, leftX, cBot - 46.0f, innerW, 12.0f, t, track, fillCol);
            }
        } else {
            float pctSize = 50.0f;
            float pctH = pctSize * 1.24f;
            float barH = 12.0f;
            float blockH = pctH + 18.0f + barH + 12.0f + 24.0f;
            float off = std::max(0.0f, (cH - blockH) * 0.42f);
            TextStyle bigTs{FontWeight::Bold, pctSize, ink};
            textVL(c, leftX, cTop + off, pctH, bigTs, pctText);
            float barY = cTop + off + pctH + 14.0f;
            drawBar(c, leftX, barY, innerW, barH, t, track, fillCol);
            TextStyle dts{FontWeight::Medium, 14.0f, dim};
            textVL(c, leftX, barY + barH + 10.0f, 24.0f, dts, ell(detail, dts, innerW));
            TextStyle fts{FontWeight::Regular, 13.0f, dim};
            textVL(c, leftX, barY + barH + 38.0f, 22.0f, fts, ell(tr("Свободно: ", "Free: ") + freeText, fts, innerW));
        }
        break;
    }
    case WidgetKind::Storage: {
        const bool known = sysInfo_.storageKnown && sysInfo_.sdTotal > 0;
        float usedT = known ? 1.0f - std::clamp(static_cast<float>(static_cast<double>(sysInfo_.sdFree) /
                                                                  static_cast<double>(sysInfo_.sdTotal)),
                                                0.0f, 1.0f)
                            : 0.0f;
        const uint64_t usedBytes = known && sysInfo_.sdTotal >= sysInfo_.sdFree ? sysInfo_.sdTotal - sysInfo_.sdFree : 0;
        const int usedPct = known ? static_cast<int>(std::lround(usedT * 100.0)) : 0;
        const int freePct = known ? 100 - usedPct : 0;
        std::string bigText = known ? formatSize(sysInfo_.sdFree) : "—";
        std::string detail = known ? (tr("Свободно из ", "Free of ") + formatSize(sysInfo_.sdTotal))
                                   : tr("SD-карта недоступна", "SD card unavailable");
        const bool lowSpace = known && sysInfo_.sdTotal > 0 && (sysInfo_.sdFree * 100u / sysInfo_.sdTotal) < 8u;
        if (compactW) {
            TextStyle bigTs{FontWeight::Bold, 23.0f, ink};
            textVC(c, r.cx(), cTop + 6.0f, 34.0f, bigTs, ell(bigText, bigTs, r.w - 32.0f));
            drawBar(c, r.x + 18.0f, cTop + 46.0f, r.w - 36.0f, 8.0f, usedT, track, fillCol);
            TextStyle dts{FontWeight::Regular, 11.5f, dim};
            textVC(c, r.cx(), cTop + 60.0f, 20.0f, dts,
                   known ? ell(tr("свободно · ", "free · ") + std::to_string(freePct) + "%", dts, r.w - 28.0f)
                         : tr("Недоступно", "Unavailable"));
        } else if (wide) {
            const float blockH = 80.0f;
            float off = std::max(0.0f, (cH - blockH) * 0.5f);
            TextStyle bigTs{FontWeight::Bold, largeW ? 34.0f : 30.0f, ink};
            textVL(c, leftX, cTop + off, 40.0f, bigTs, ell(bigText, bigTs, innerW));
            drawBar(c, leftX, cTop + off + 42.0f, innerW, 9.0f, usedT, track, fillCol);
            TextStyle dts{FontWeight::Medium, 13.5f, dim};
            std::string d = detail;
            if (largeW && known) d += std::string(" · ") + tr("занято ", "used ") + formatSize(usedBytes) + " (" + std::to_string(usedPct) + "%)";
            textVL(c, leftX, cTop + off + 57.0f, 22.0f, dts, ell(d, dts, innerW));
        } else {
            float bigSize = tall ? 54.0f : (largeW ? 54.0f : 40.0f);
            float bigH = bigSize * 1.28f;
            float barH = tall || largeW ? 14.0f : 12.0f;
            float blockH = bigH + 16.0f + barH + 12.0f + 24.0f;
            float off = std::max(0.0f, (cH - blockH) * 0.34f);
            TextStyle bigTs{FontWeight::Bold, bigSize, ink};
            textVL(c, leftX, cTop + off, bigH, bigTs, ell(bigText, bigTs, innerW));
            float barY = cTop + off + bigH + 12.0f;
            drawBar(c, leftX, barY, innerW, barH, usedT, track, fillCol);
            TextStyle dts{FontWeight::Medium, 14.0f, dim};
            textVL(c, leftX, barY + barH + 10.0f, 24.0f, dts, ell(detail, dts, innerW));
            if (largeW || tall) {
                const float rowY = barY + barH + 44.0f;
                TextStyle lts{FontWeight::Regular, 13.5f, dim};
                TextStyle vts{FontWeight::Medium, 13.5f, ink};
                infoRow(leftX, rowY, innerW, 22.0f, tr("Свободно", "Free"), known ? formatSize(sysInfo_.sdFree) + " (" + std::to_string(freePct) + "%)" : "—", lts, vts);
                infoRow(leftX, rowY + 26.0f, innerW, 22.0f, tr("Занято", "Used"), known ? formatSize(usedBytes) + " (" + std::to_string(usedPct) + "%)" : "—", lts, vts);
                infoRow(leftX, rowY + 52.0f, innerW, 22.0f, tr("Всего", "Total"), known ? formatSize(sysInfo_.sdTotal) : "—", lts, vts);
                if (lowSpace) {
                    TextStyle wts{FontWeight::SemiBold, 13.0f, pal_.warning};
                    textVL(c, leftX, rowY + 82.0f, 22.0f, wts, tr("Мало свободного места на SD-карте", "Low free space on the SD card"));
                }
            } else if (known) {
                TextStyle fts{FontWeight::Regular, 13.0f, dim};
                textVL(c, leftX, barY + barH + 40.0f, 22.0f, fts, ell(tr("Занято: ", "Used: ") + formatSize(usedBytes) + " (" + std::to_string(usedPct) + "%)", fts, innerW));
            }
        }
        break;
    }
    case WidgetKind::Network: {
        const bool known = sysInfo_.netKnown;
        const bool online = known && sysInfo_.netConnected;
        RGBA iconCol = online ? accentCol : (light || accent ? dim : pal_.textFaint);
        std::string state = !known ? tr("Недоступно", "Unavailable")
                                   : (online ? tr("В сети", "Online") : tr("Нет подключения", "Offline"));
        std::string sub = online ? (sysInfo_.ip.empty() ? tr("Подключено", "Connected") : sysInfo_.ip)
                                 : (!known ? tr("Состояние сети неизвестно", "Network state unknown")
                                           : tr("Проверьте подключение Wi-Fi", "Check the Wi-Fi connection"));
        const std::string connType = sysInfo_.netType == 1 ? "Wi-Fi" : (sysInfo_.netType == 2 ? tr("Проводное", "Ethernet") : tr("Неизвестно", "Unknown"));
        const int strength = online ? std::clamp(sysInfo_.wifiStrength, 0, 3) : 0;
        auto drawWifi = [&](float cx, float cy, float size) {
            drawIcon(c, Icon::Wifi, cx, cy, size, iconCol);
            if (known && !online) c.line(cx - size * 0.42f, cy + size * 0.42f, cx + size * 0.42f, cy - size * 0.42f, 2.2f, pal_.danger);
        };
        if (compactW) {
            drawWifi(r.cx(), cTop + 20.0f, 32.0f);
            TextStyle sts{FontWeight::SemiBold, 12.5f, online ? ink : dim};
            textVC(c, r.cx(), cTop + 42.0f, 20.0f, sts, ell(state, sts, r.w - 24.0f));
            if (online && !sysInfo_.ip.empty()) {
                TextStyle ipTs{FontWeight::Regular, 10.5f, dim};
                textVC(c, r.cx(), cTop + 62.0f, 18.0f, ipTs, ell(sub, ipTs, r.w - 24.0f));
            }
        } else if (wide) {
            drawWifi(leftX + 22.0f, cTop + cH * 0.5f, 42.0f);
            float tx = leftX + 62.0f;
            TextStyle bigTs{FontWeight::SemiBold, 22.0f, online ? ink : dim};
            textVL(c, tx, cTop + 6.0f, 30.0f, bigTs, ell(state, bigTs, largeW ? 210.0f : (rightX - tx)));
            TextStyle sts{FontWeight::Regular, 13.5f, dim};
            textVL(c, tx, cTop + 42.0f, 22.0f, sts, ell(sub, sts, largeW ? 210.0f : (rightX - tx)));
            if (largeW) {
                const float bx = rightX - 124.0f;
                signalBars(bx, cTop + cH * 0.36f, strength, iconCol, track, 1.2f);
                TextStyle nts{FontWeight::Regular, 12.0f, dim};
                textVR(c, rightX, cTop + 18.0f, 20.0f, nts, connType + " · " + std::to_string(strength) + "/3");
                TextStyle its{FontWeight::Regular, 12.0f, dim};
                textVR(c, rightX, cTop + 48.0f, 20.0f, its, online ? tr("Сигнал: ", "Signal: ") + std::to_string(strength) + "/3" : "");
            }
        } else if (tall || largeW) {
            const float circleR = largeW ? 58.0f : 62.0f;
            const float cx = largeW ? r.x + 20.0f + circleR : r.cx();
            const float cy = largeW ? cTop + cH * 0.30f : cTop + std::min(cH * 0.30f, circleR + 28.0f);
            c.fillCircle(cx, cy, circleR, alphaOf(ink, light || accent ? 18 : 24));
            c.strokeCircle(cx, cy, circleR, 1.4f, track);
            drawWifi(cx, cy, circleR * 1.05f);
            if (largeW) {
                const float tx = cx + circleR + 24.0f;
                TextStyle sts{FontWeight::SemiBold, 24.0f, online ? ink : dim};
                textVL(c, tx, cTop + 8.0f, 32.0f, sts, ell(state, sts, rightX - tx));
                TextStyle subTs{FontWeight::Regular, 14.0f, dim};
                textVL(c, tx, cTop + 44.0f, 22.0f, subTs, ell(sub, subTs, rightX - tx));
                signalBars(tx, cTop + 92.0f, strength, iconCol, track, 1.4f);
                TextStyle nts{FontWeight::Medium, 13.0f, dim};
                textVL(c, tx + 36.0f, cTop + 80.0f, 22.0f, nts, tr("Сигнал: ", "Signal: ") + std::to_string(strength) + "/3 · " + connType);
                const float rowY = cTop + cH * 0.62f;
                TextStyle lts{FontWeight::Regular, 13.5f, dim};
                TextStyle vts{FontWeight::Medium, 13.5f, ink};
                infoRow(leftX, rowY, innerW, 22.0f, tr("IP-адрес", "IP address"), online && !sysInfo_.ip.empty() ? sysInfo_.ip : "—", lts, vts);
                infoRow(leftX, rowY + 26.0f, innerW, 22.0f, tr("Тип подключения", "Connection"), online ? connType : "—", lts, vts);
                infoRow(leftX, rowY + 52.0f, innerW, 22.0f, tr("Wi-Fi", "Wi-Fi"), sysInfo_.wirelessEnabled ? tr("включён", "enabled") : tr("выключен", "disabled"), lts, vts);
            } else {
                TextStyle sts{FontWeight::SemiBold, 23.0f, online ? ink : dim};
                textVC(c, cx, cy + circleR + 14.0f, 32.0f, sts, ell(state, sts, innerW));
                TextStyle subTs{FontWeight::Regular, 14.0f, dim};
                textVC(c, cx, cy + circleR + 44.0f, 22.0f, subTs, ell(sub, subTs, innerW));
                const float rowY = cy + circleR + 88.0f;
                TextStyle lts{FontWeight::Regular, 13.5f, dim};
                TextStyle vts{FontWeight::Medium, 13.5f, ink};
                infoRow(leftX, rowY, innerW, 22.0f, tr("Тип подключения", "Connection"), online ? connType : "—", lts, vts);
                infoRow(leftX, rowY + 26.0f, innerW, 22.0f, tr("Сигнал", "Signal"), online ? std::to_string(strength) + "/3" : "—", lts, vts);
                signalBars(rightX - 34.0f, rowY + 37.0f, strength, iconCol, track, 0.9f);
            }
        } else {
            float circleR = 46.0f;
            float cx = r.cx(), cy = cTop + std::min(cH * 0.30f, circleR + 22.0f);
            c.fillCircle(cx, cy, circleR, alphaOf(ink, light || accent ? 18 : 24));
            c.strokeCircle(cx, cy, circleR, 1.4f, track);
            drawWifi(cx, cy, circleR * 1.05f);
            TextStyle sts{FontWeight::SemiBold, 21.0f, online ? ink : dim};
            textVC(c, cx, cy + circleR + 12.0f, 32.0f, sts, ell(state, sts, innerW));
            TextStyle subTs{FontWeight::Regular, 14.0f, dim};
            textVC(c, cx, cy + circleR + 40.0f, 22.0f, subTs, ell(sub, subTs, innerW));
            const float rowY = cy + circleR + 80.0f;
            TextStyle lts{FontWeight::Regular, 13.0f, dim};
            TextStyle vts{FontWeight::Medium, 13.0f, ink};
            infoRow(leftX, rowY, innerW, 20.0f, tr("Тип", "Type"), online ? connType : "—", lts, vts);
            infoRow(leftX, rowY + 24.0f, innerW, 20.0f, tr("Сигнал", "Signal"), online ? std::to_string(strength) + "/3" : "—", lts, vts);
            signalBars(rightX - 32.0f, rowY + 34.0f, strength, iconCol, track, 0.85f);
        }
        break;
    }
    case WidgetKind::Controllers: {
        const bool known = sysInfo_.controllersKnown;
        int count = std::max(0, sysInfo_.controllerCount);
        std::string num = known ? std::to_string(count) : "—";
        std::string label = !known ? tr("Недоступно", "Unavailable")
                                   : (count == 0 ? tr("Нет контроллеров", "No controllers")
                                                 : (ru() ? ruControllersLabel(count) : "controllers connected"));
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
        if (compactW) {
            TextStyle bigTs{FontWeight::Bold, 28.0f, ink};
            textVC(c, r.cx(), cTop + 4.0f, 36.0f, bigTs, num);
            TextStyle lts{FontWeight::Regular, 11.0f, dim};
            textVC(c, r.cx(), cTop + 42.0f, 18.0f, lts,
                   known ? (count == 0 ? tr("нет", "none") : tr("подключено", "connected")) : tr("Недоступно", "Unavailable"));
            if (known && !sysInfo_.controllerNames.empty()) {
                TextStyle nts{FontWeight::Regular, 11.0f, dim};
                textVC(c, r.cx(), cTop + 64.0f, 18.0f, nts, ell(sysInfo_.controllerNames, nts, r.w - 28.0f));
            }
        } else if (wide) {
            float numSize = largeW ? 40.0f : 34.0f;
            float numH = numSize * 1.24f;
            bool hasNames = known && !sysInfo_.controllerNames.empty();
            float blockH = numH + 4.0f + 22.0f + (hasNames ? 22.0f : 0.0f);
            float off = std::max(0.0f, (cH - blockH) * 0.5f);
            TextStyle bigTs{FontWeight::Bold, numSize, ink};
            textVL(c, leftX, cTop + off, numH, bigTs, num);
            TextStyle lts{FontWeight::Medium, 14.0f, dim};
            textVL(c, leftX, cTop + off + numH + 2.0f, 22.0f, lts, ell(label, lts, largeW ? 250.0f : innerW));
            if (hasNames) {
                TextStyle nts{FontWeight::Regular, 13.0f, dim};
                textVL(c, leftX, cTop + off + numH + 26.0f, 22.0f, nts, ell(sysInfo_.controllerNames, nts, largeW ? 250.0f : innerW));
            }
            if (largeW && known && !sysInfo_.controllerPower.empty()) {
                const float px = rightX - 190.0f;
                powerRow(sysInfo_.controllerPower[0], px, cTop + 16.0f, 190.0f, 22.0f, 12.0f);
                if (sysInfo_.controllerPower.size() > 1)
                    powerRow(sysInfo_.controllerPower[1], px, cTop + 44.0f, 190.0f, 22.0f, 12.0f);
            }
        } else if (tall || largeW) {
            float numSize = tall ? 54.0f : 48.0f;
            float numH = numSize * 1.24f;
            TextStyle bigTs{FontWeight::Bold, numSize, ink};
            textVL(c, leftX, cTop + 4.0f, numH, bigTs, num);
            TextStyle lts{FontWeight::Medium, 14.5f, dim};
            textVL(c, leftX, cTop + 8.0f + numH, 22.0f, lts, ell(label, lts, innerW));
            const float listY = cTop + 8.0f + numH + 36.0f;
            if (known && !sysInfo_.controllerPower.empty()) {
                float ry = listY;
                const size_t maxRows = tall ? 4 : 3;
                for (size_t i = 0; i < sysInfo_.controllerPower.size() && i < maxRows; ++i) {
                    powerRow(sysInfo_.controllerPower[i], leftX, ry, innerW, 26.0f, 13.5f);
                    ry += 32.0f;
                }
            } else if (known && !sysInfo_.controllerNames.empty()) {
                TextStyle nts{FontWeight::Regular, 13.5f, dim};
                textVL(c, leftX, listY, 22.0f, nts, ell(sysInfo_.controllerNames, nts, innerW));
            }
            if (tall) {
                const float jy = cBot - 92.0f;
                TextStyle jh{FontWeight::SemiBold, 12.0f, dim};
                textVL(c, leftX, jy, 20.0f, jh, "Joy-Con");
                joyconRow(true, leftX, jy + 24.0f, innerW, 22.0f, 12.5f, true);
                joyconRow(false, leftX, jy + 52.0f, innerW, 22.0f, 12.5f, true);
            }
        } else {
            float numSize = 48.0f;
            float numH = numSize * 1.24f;
            TextStyle bigTs{FontWeight::Bold, numSize, ink};
            textVL(c, leftX, cTop + 4.0f, numH, bigTs, num);
            TextStyle lts{FontWeight::Medium, 14.0f, dim};
            textVL(c, leftX, cTop + 8.0f + numH, 22.0f, lts, ell(label, lts, innerW));
            const float jy = cTop + 8.0f + numH + 42.0f;
            TextStyle jh{FontWeight::SemiBold, 12.0f, dim};
            textVL(c, leftX, jy, 18.0f, jh, "Joy-Con");
            joyconRow(true, leftX, jy + 24.0f, innerW, 20.0f, 12.0f, true);
            joyconRow(false, leftX, jy + 50.0f, innerW, 20.0f, 12.0f, true);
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
             std::to_string(now_.wday) + "." + std::to_string(now_.hour) + "." + std::to_string(now_.minute) + "." +
             std::to_string(now_.second);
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
    uint8_t glowA = static_cast<uint8_t>(std::clamp(100.0f * (held ? 1.0f : std::max(0.25f, focusPhase())), 0.0f, 255.0f));
    if (focused) {
        c.softShadow(r.x - 2.0f, r.y - 2.0f, r.w + 4.0f, r.h + 4.0f, radius + 2.0f, 18.0f, 4.0f,
                     alphaOf(invalid ? pal_.danger : pal_.accent, glowA));
    }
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
        RGBA ring = invalid ? pal_.danger : pal_.accent;
        c.strokeRoundRect(r.x + 1.5f, r.y + 1.5f, r.w - 3.0f, r.h - 3.0f, radius - 1.5f, 2.6f, ring);
        c.strokeRoundRect(r.x + 4.0f, r.y + 4.0f, r.w - 8.0f, r.h - 8.0f, radius - 4.0f, 1.0f, rgba255(255, 255, 255, 70));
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
        const bool cacheable = !held && !invalid && !editMode_ && !(focused && focusAnimActive_) &&
                               !cardMorphing(card.itemId);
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

    uint8_t glowA = static_cast<uint8_t>(std::clamp(100.0f * (held ? 1.0f : std::max(0.25f, focusPhase())), 0.0f, 255.0f));
    if (focused) {
        c.softShadow(r.x - 2.0f, r.y - 2.0f, r.w + 4.0f, r.h + 4.0f, radius + 2.0f, 18.0f, 4.0f,
                     alphaOf(invalid ? pal_.danger : pal_.accent, glowA));
    }
    c.softShadow(r.x, r.y + (held ? 10.0f : 5.0f), r.w, r.h, radius, focused ? 18.0f : 14.0f, held ? 5.0f : 2.0f, pal_.shadow);

    drawCardCover(c, card, it, r, radius, opacity, r.h <= 166.0f);

    std::string style = "auto";
    auto st = config_.items.find(card.itemId);
    if (st != config_.items.end() && isValidCoverStyle(st->second.cover)) style = st->second.cover;
    const bool light = style == "light";
    const bool compact = r.h <= 166.0f;
    RGBA ink = light ? ui::inkDark() : rgb(255, 255, 255);
    RGBA inkDim = light ? ui::inkDarkDim() : ui::whiteDim();

    // Legibility scrim at the bottom.
    if (light) {
        ui::roundVGrad(c, r.x, r.y, r.w, r.h, radius, rgba255(250, 251, 255, 0), rgba255(250, 251, 255, 240),
                       compact ? 0.46f : 0.50f, 1.0f);
    } else {
        ui::roundVGrad(c, r.x, r.y, r.w, r.h, radius, rgba255(4, 7, 16, 0), rgba255(4, 7, 16, 214),
                       compact ? 0.30f : 0.42f, 1.0f);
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
    if (compact) {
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
            drawSpinner(c, cx0 + 15.0f, cy0 + ch * 0.5f, 5.5f, 3.0f, animTime_ * 5.0f, pal_.textDim);
            textVL(c, cx0 + 26.0f, cy0, ch, cts, label);
        }
    }

    // Focus ring.
    if (focused) {
        RGBA ring = invalid ? pal_.danger : pal_.accent;
        c.strokeRoundRect(r.x + 1.5f, r.y + 1.5f, r.w - 3.0f, r.h - 3.0f, radius - 1.5f, 2.6f, ring);
        c.strokeRoundRect(r.x + 4.0f, r.y + 4.0f, r.w - 8.0f, r.h - 8.0f, radius - 4.0f, 1.0f, rgba255(255, 255, 255, 70));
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
    if (heldCard_ >= 0 && heldCard_ < static_cast<int>(d.cards.size())) {
        const Card &card = d.cards[static_cast<size_t>(heldCard_)];
        RectF orig = cellRect(heldOrigCol_, heldOrigRow_, card.w, card.h);
        c.fillRoundRect(orig.x, orig.y, orig.w, orig.h, 20.0f, rgba255(255, 255, 255, 26));
        c.strokeRoundRect(orig.x + 1.0f, orig.y + 1.0f, orig.w - 2.0f, orig.h - 2.0f, 19.0f, 2.0f, rgba255(255, 255, 255, 96));
        RectF cur = cellRect(editCursorCol_, editCursorRow_, card.w, card.h);
        bool fits = cardFits(d, editCursorCol_, editCursorRow_, card.w, card.h, heldCard_);
        RGBA col = fits ? pal_.accent : pal_.danger;
        c.fillRoundRect(cur.x, cur.y, cur.w, cur.h, 20.0f, alphaOf(col, 46));
        c.strokeRoundRect(cur.x + 1.0f, cur.y + 1.0f, cur.w - 2.0f, cur.h - 2.0f, 19.0f, 2.5f, col);
        drawDesktopCard(c, heldCard_, card, cur, 1.0f, true, true, !fits);
    } else {
        RectF cur = cellRect(editCursorCol_, editCursorRow_, 1, 1);
        c.fillRoundRect(cur.x, cur.y, cur.w, cur.h, 20.0f, alphaOf(pal_.accent, 36));
        c.strokeRoundRect(cur.x + 1.0f, cur.y + 1.0f, cur.w - 2.0f, cur.h - 2.0f, 19.0f, 2.6f, pal_.accent);
    }
}

// ---------------------------------------------------------------------------
// Desktop screen
// ---------------------------------------------------------------------------

void App::renderDesktop(Canvas &c) {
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
            if (editMode_ && i == heldCard_) continue;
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
        left.push_back({"X", tr("Размер", "Size")});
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
