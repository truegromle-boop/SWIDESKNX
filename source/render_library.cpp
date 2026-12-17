#include "app.h"
#include "icons.h"
#include "ui_draw.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace {
constexpr float kPi = 3.14159265358979323846f;
constexpr int kLibCols = ui_layout::kLibCols;
constexpr float kCardW = ui_layout::kLibCardW;
constexpr float kCardH = ui_layout::kLibCardH;
constexpr float kPitchX = ui_layout::kLibPitchX;
constexpr float kPitchY = ui_layout::kLibPitchY;

uint32_t hashId(const std::string &s) {
    uint32_t h = 2166136261u;
    for (unsigned char ch : s) {
        h ^= ch;
        h *= 16777619u;
    }
    return h;
}

std::string versionStr(const std::string &version) {
    if (version.empty()) return "";
    if (version[0] >= '0' && version[0] <= '9') return "v" + version;
    return version;
}

void strokeRoundRectClipped(Canvas &c, float x, float y, float w, float h, float r, float thickness, RGBA col,
                            float clipX0, float clipY0, float clipX1, float clipY1) {
    if (col.a == 0 || w <= 0.0f || h <= 0.0f || thickness <= 0.0f) return;
    r = std::clamp(r, 0.0f, std::min(w, h) * 0.5f);
    const float ht = thickness * 0.5f;
    const float ox = x - ht, oy = y - ht, ow = w + thickness, oh = h + thickness;
    const float orad = std::max(0.0f, r + ht);
    const float ix = x + ht, iy = y + ht, iw = w - thickness, ih = h - thickness;
    const float irad = std::max(0.0f, r - ht);
    const int yy0 = std::max(0, std::max(static_cast<int>(std::floor(clipY0)), static_cast<int>(std::floor(oy))));
    const int yy1 = std::min(c.h, std::min(static_cast<int>(std::ceil(clipY1)), static_cast<int>(std::ceil(oy + oh))));
    for (int yy = yy0; yy < yy1; ++yy) {
        const float fy = static_cast<float>(yy) + 0.5f;
        float xl = 0.0f, xr = 0.0f;
        if (!roundedRowExtent(ox, oy, ow, oh, orad, fy, xl, xr)) continue;
        auto span = [&](float a, float b) {
            a = std::max(a, clipX0);
            b = std::min(b, clipX1);
            if (b > a) c.fillSpanAA(a, b, yy, col);
        };
        float xli = 0.0f, xri = 0.0f;
        if (iw <= 0.0f || ih <= 0.0f || !roundedRowExtent(ix, iy, iw, ih, irad, fy, xli, xri)) {
            span(xl, xr);
            continue;
        }
        if (xli > xl) span(xl, xli);
        if (xr > xri) span(xri, xr);
    }
}
void strokeCircleClipped(Canvas &c, float cx, float cy, float r, float thickness, RGBA col,
                         float clipX0, float clipY0, float clipX1, float clipY1) {
    if (col.a == 0 || thickness <= 0.0f || r <= 0.0f) return;
    const float ht = thickness * 0.5f, pad = ht + 2.0f;
    const int x0 = std::max(0, std::max(static_cast<int>(std::floor(cx - r - pad)), static_cast<int>(std::floor(clipX0))));
    const int y0 = std::max(0, std::max(static_cast<int>(std::floor(cy - r - pad)), static_cast<int>(std::floor(clipY0))));
    const int x1 = std::min(c.w, std::min(static_cast<int>(std::ceil(cx + r + pad)), static_cast<int>(std::ceil(clipX1))));
    const int y1 = std::min(c.h, std::min(static_cast<int>(std::ceil(cy + r + pad)), static_cast<int>(std::ceil(clipY1))));
    if (x0 >= x1 || y0 >= y1) return;
    c.fillSDF(static_cast<float>(x0), static_cast<float>(y0), static_cast<float>(x1 - x0), static_cast<float>(y1 - y0),
              [=](float px, float py) {
                  const float dx = px - cx, dy = py - cy;
                  return std::fabs(std::sqrt(dx * dx + dy * dy) - r) - ht;
              },
              col);
}
void blitCanvasClipped(Canvas &dst, const Canvas &src, int dx, int dy, float cx0, float cy0, float cx1, float cy1) {
    const int ix0 = std::max(0, std::max(dx, static_cast<int>(std::ceil(cx0))));
    const int iy0 = std::max(0, std::max(dy, static_cast<int>(std::ceil(cy0))));
    const int ix1 = std::min(dst.w, std::min(dx + src.w, static_cast<int>(std::floor(cx1))));
    const int iy1 = std::min(dst.h, std::min(dy + src.h, static_cast<int>(std::floor(cy1))));
    if (ix0 >= ix1 || iy0 >= iy1) return;
    for (int yy = iy0; yy < iy1; ++yy) {
        const RGBA *srow = src.px.data() + static_cast<size_t>(yy - dy) * static_cast<size_t>(src.w) +
                           static_cast<size_t>(ix0 - dx);
        RGBA *drow = dst.px.data() + static_cast<size_t>(yy) * static_cast<size_t>(dst.w);
        for (int xx = ix0; xx < ix1; ++xx, ++srow) {
            const RGBA col = *srow;
            if (col.a == 0) continue;
            if (col.a == 255) drow[xx] = col;
            else dst.blendPixel(xx, yy, col);
        }
    }
}
} // namespace

// ---------------------------------------------------------------------------
// Empty state
// ---------------------------------------------------------------------------

void App::drawEmptyState(Canvas &c, const RectF &area) {
    const float pw = 550.0f, ph = 320.0f;
    const float px = area.x + (area.w - pw) * 0.5f;
    const float py = area.y + (area.h - ph) * 0.5f;
    const float cx = area.x + area.w * 0.5f;
    drawGlass(c, px, py, pw, ph, 26.0f, false, true);

    const bool scanningFirst = scan_.active && libSearch_.empty() && config_.filter == "all" && visible_.empty();
    Icon icon = Icon::Library;
    std::string title, subtitle;
    std::string button;
    std::string buttonAction;
    bool spinner = false;

    if (scanningFirst) {
        spinner = true;
        title = tr("Идёт сканирование…", "Scanning…");
        subtitle = scan_.total > 0 ? (std::to_string(scan_.done) + " " + tr("из", "of") + " " + std::to_string(scan_.total))
                                   : tr("Проверяем установленные игры и Homebrew на SD-карте.", "Checking installed games and homebrew on the SD card.");
    } else if (!libSearch_.empty()) {
        icon = Icon::Search;
        title = tr("Ничего не найдено", "Nothing found");
        subtitle = tr("По запросу «", "Nothing matches \"") + libSearch_ +
                   tr("» ничего нет. Измените запрос или сбросьте фильтры.", "\". Try another query or reset the filters.");
        button = tr("Сбросить фильтры", "Reset filters");
        buttonAction = "lib:empty:reset";
    } else if (config_.filter != "all") {
        icon = Icon::Library;
        title = tr("В этой категории пусто", "Nothing in this category");
        subtitle = (ru() ? "Среди «" : "There are no ") + filterName(config_.filter) +
                   (ru() ? "» пока нет объектов. Сбросьте фильтр или обновите библиотеку."
                         : " items yet. Reset the filter or refresh the library.");
        button = tr("Сбросить фильтры", "Reset filters");
        buttonAction = "lib:empty:reset";
    } else if (scan_.active) {
        spinner = true;
        title = tr("Идёт сканирование…", "Scanning…");
        subtitle = scan_.total > 0 ? (std::to_string(scan_.done) + " " + tr("из", "of") + " " + std::to_string(scan_.total))
                                   : tr("Объекты появятся по мере проверки.", "Items will appear as they are verified.");
    } else {
        icon = Icon::Library;
        title = tr("Библиотека пуста", "Library is empty");
        subtitle = tr("Установите игры или добавьте Homebrew-программы в папку /switch на SD-карте, затем обновите библиотеку.",
                      "Install games or put homebrew apps into the /switch folder on the SD card, then refresh the library.");
        button = tr("Обновить библиотеку", "Refresh library");
        buttonAction = "lib:rescan";
    }

    float topY = py + 46.0f;
    if (spinner) {
        drawSpinner(c, cx, topY + 30.0f, 28.0f, 6.0f, animTime_ * 5.2f, pal_.accent);
    } else {
        c.fillCircle(cx, topY + 30.0f, 34.0f, alphaOf(pal_.accent, 36));
        c.strokeCircle(cx, topY + 30.0f, 34.0f, 1.4f, alphaOf(pal_.accent, 96));
        drawIcon(c, icon, cx, topY + 30.0f, 30.0f, pal_.accent);
    }
    TextStyle ts{FontWeight::SemiBold, 21.0f, pal_.text};
    textVC(c, cx, topY + 78.0f, 30.0f, ts, title);
    TextStyle sub{FontWeight::Regular, 14.0f, pal_.textDim};
    auto lines = text_.wrap(pw - 96.0f, sub, subtitle, 4);
    float ly = topY + 114.0f;
    for (const auto &l : lines) {
        textVC(c, cx, ly, 21.0f, sub, l);
        ly += 22.0f;
    }
    if (!button.empty()) {
        const float bw = 236.0f, bh = 44.0f, bx = cx - bw * 0.5f, by = py + ph - 24.0f - bh;
        ui::roundVGrad(c, bx, by, bw, bh, 22.0f, pal_.accent, pal_.accent2);
        c.strokeRoundRect(bx + 0.5f, by + 0.5f, bw - 1.0f, bh - 1.0f, 21.5f, 1.0f, rgba255(255, 255, 255, 80));
        TextStyle bs{FontWeight::SemiBold, 14.5f, pal_.onAccent};
        textVC(c, cx, by, bh, bs, button);
        addHit(buttonAction, bx, by, bw, bh);
    }
}

// ---------------------------------------------------------------------------
// Library grid (drawn into an off-screen canvas so scrolling clips cleanly)
// ---------------------------------------------------------------------------

void App::drawLibraryGrid(Canvas &c, const RectF &area) {
    const int n = static_cast<int>(visible_.size());
    if (n <= 0) return;
    constexpr int kPad = 18;
    const int spriteW = static_cast<int>(kCardW) + kPad * 2;
    const int spriteH = static_cast<int>(kCardH) + kPad * 2;
    const float scrollRows = libScrollRow_;

    // Draw one library card into a small cached sprite (x/y are local coordinates
    // with kPad padding for shadows). Scrolling and focus changes only re-blit the
    // cached sprites - no SDF glows/shadows/covers are recomputed per frame.
    auto renderCardSprite = [&](Canvas &tmp, float x, float y, const std::string &id, const LibraryItem &it) {
        const bool pending = it.pending;
        const bool unavailable = !pending && !it.available;
        const float radius = 18.0f;

        if (pal_.chrome == ThemeChrome::Vita) {
            // PS Vita LiveArea grid: frosted glass card holding a glossy circular
            // "pebble" bubble (app icon or colourful gradient) with a centred title.
            tmp.softShadow(x, y + 5.0f, kCardW, kCardH, 24.0f, 14.0f, 2.0f, rgba255(0, 26, 70, 74));
            tmp.fillRoundRect(x, y, kCardW, kCardH, 16.0f, rgba255(250, 252, 255, 198));
            tmp.strokeRoundRect(x + 0.5f, y + 0.5f, kCardW - 1.0f, kCardH - 1.0f, 16.0f, 1.4f, rgba255(255, 255, 255, 244));
            tmp.strokeRoundRect(x + 1.5f, y + 1.5f, kCardW - 3.0f, kCardH - 3.0f, 15.5f, 1.0f, rgba255(10, 30, 80, 24));

            const float R = 39.0f;
            const float bcx = x + kCardW * 0.5f, bcy = y + 52.0f;
            tmp.softShadow(bcx - R, bcy - R + 4.0f, R * 2.0f, R * 2.0f, R, 10.0f, 1.0f, rgba255(0, 30, 84, 86));
            auto st = config_.items.find(id);
            std::string style = (st != config_.items.end() && isValidCoverStyle(st->second.cover)) ? st->second.cover : "auto";
            bool showIcon = (style == "auto" && it.icon.valid() && it.iconState == 2);
            RGBA bTop, bBot, glyphCol = rgb(255, 255, 255);
            if (style == "accent") {
                bTop = pal_.accent;
                bBot = pal_.accent2;
                glyphCol = pal_.onAccent;
            } else if (style == "light") {
                bTop = rgb(255, 255, 255);
                bBot = rgb(204, 228, 252);
                glyphCol = ui::inkDark();
            } else if (style == "dark") {
                bTop = rgb(62, 70, 106);
                bBot = rgb(16, 20, 42);
            } else {
                static const RGBA bTops[6] = {rgb(96, 192, 255), rgb(255, 148, 130), rgb(118, 216, 174),
                                              rgb(255, 200, 110), rgb(178, 146, 255), rgb(255, 142, 196)};
                static const RGBA bBots[6] = {rgb(28, 106, 232), rgb(222, 80, 106), rgb(32, 158, 150),
                                              rgb(226, 134, 56), rgb(110, 86, 224), rgb(212, 78, 160)};
                const uint32_t hsh = hashId(id);
                const int pi = static_cast<int>(hsh % 6u);
                bTop = bTops[pi];
                bBot = bBots[pi];
            }
            if (showIcon) {
                tmp.fillCircle(bcx, bcy, R, rgba255(24, 40, 90, 255));
                tmp.drawImageCover(it.icon, bcx - R, bcy - R, R * 2.0f, R * 2.0f, R, 1.0f);
            } else {
                ui::roundVGrad(tmp, bcx - R, bcy - R, R * 2.0f, R * 2.0f, R, bTop, bBot);
                if (it.type == ObjType::Widget) {
                    drawWidgetGlyph(tmp, it.widget, bcx, bcy, 32.0f, glyphCol);
                } else if (it.type == ObjType::Homebrew) {
                    TextStyle nts{FontWeight::Bold, 17.0f, glyphCol};
                    textVC(tmp, bcx, bcy - 11.0f, 22.0f, nts, "NRO");
                } else {
                    drawIcon(tmp, Icon::Gamepad, bcx, bcy, 30.0f, glyphCol);
                }
            }
            if (unavailable) {
                tmp.fillCircle(bcx, bcy, R, rgba255(8, 14, 30, 132));
                drawIcon(tmp, Icon::Warning, bcx, bcy, 24.0f, rgb(255, 255, 255));
            }
            // Glossy glass highlight and rim.
            ui::arc(tmp, bcx, bcy, R * 0.72f, R * 0.17f, -kPi * 0.92f, -kPi * 0.56f, rgba255(255, 255, 255, 142));
            tmp.fillCircle(bcx - R * 0.34f, bcy - R * 0.48f, R * 0.10f, rgba255(255, 255, 255, 190));
            tmp.strokeCircle(bcx, bcy, R, 2.2f, rgba255(255, 255, 255, 205));
            tmp.strokeCircle(bcx, bcy, R + 1.6f, 1.0f, rgba255(10, 30, 80, 34));

            // Centred title and subtitle under the bubble.
            TextStyle ts{FontWeight::SemiBold, 14.5f, unavailable ? rgba255(20, 24, 44, 150) : rgb(18, 24, 46)};
            const std::string titleShown = text_.ellipsize(kCardW - 30.0f, ts, displayTitle(it));
            const float titleW = text_.width(ts, titleShown);
            text_.draw(tmp, x + (kCardW - titleW) * 0.5f, y + 97.0f, ts, titleShown);
            std::string sub;
            if (unavailable) sub = tr("Недоступно", "Unavailable");
            else if (pending) sub = tr("Проверка…", "Checking…");
            else if (it.type == ObjType::Widget) sub = tr("Виджет", "Widget");
            else if (!it.author.empty()) sub = it.author + (it.version.empty() ? "" : " · " + versionStr(it.version));
            else if (!it.version.empty()) sub = versionStr(it.version);
            else sub = typeName(it.type);
            TextStyle ss{FontWeight::Regular, 11.5f, unavailable ? rgb(190, 92, 0) : rgba255(20, 26, 48, 158)};
            const std::string subShown = text_.ellipsize(kCardW - 28.0f, ss, sub);
            const float subW = text_.width(ss, subShown);
            text_.draw(tmp, x + (kCardW - subW) * 0.5f, y + 120.0f, ss, subShown);

            // Favorite and more glass buttons in the top-right corner.
            const bool fav = st != config_.items.end() && st->second.favorite;
            const float moreX = x + kCardW - 20.0f, moreY = y + 20.0f;
            if (fav) {
                const float starX = moreX - 26.0f;
                tmp.fillCircle(starX, moreY, 11.0f, rgba255(255, 255, 255, 214));
                tmp.strokeCircle(starX, moreY, 11.0f, 1.0f, rgba255(20, 24, 44, 42));
                drawIcon(tmp, Icon::StarFilled, starX, moreY, 13.0f, rgb(214, 140, 0));
            }
            tmp.fillCircle(moreX, moreY, 11.0f, rgba255(255, 255, 255, 214));
            tmp.strokeCircle(moreX, moreY, 11.0f, 1.0f, rgba255(20, 24, 44, 42));
            drawIcon(tmp, Icon::More, moreX, moreY, 13.0f, ui::inkDark());
            return;
        }

        tmp.softShadow(x, y + 4.0f, kCardW, kCardH, radius, 10.0f, 1.0f, pal_.shadow);

        // Card base (theme-aware; Win98 classic gray, SOCOMA/Switch flat dark, macOS frosted light).
        const bool win98Card = pal_.chrome == ThemeChrome::Win98;
        const bool lightCard = pal_.chrome == ThemeChrome::MacOS;
        RGBA top, bot;
        if (win98Card) {
            top = bot = rgb(192, 192, 192);
        } else if (pal_.chrome == ThemeChrome::Socoma) {
            top = bot = rgb(28, 28, 30);
        } else if (pal_.chrome == ThemeChrome::SwitchHome) {
            top = bot = rgb(52, 52, 54);
        } else if (lightCard) {
            top = rgb(252, 253, 255);
            bot = rgb(232, 240, 251);
        } else {
            top = rgba255(23, 28, 52, 244);
            bot = rgba255(11, 14, 28, 248);
        }
        tmp.fillRoundRect(x, y, kCardW, kCardH, radius, rgba255(bot.r, bot.g, bot.b, 255));
        ui::roundVGrad(tmp, x, y, kCardW, kCardH, radius, top, bot);
        tmp.strokeRoundRect(x + 0.5f, y + 0.5f, kCardW - 1.0f, kCardH - 1.0f, radius - 0.5f, lightCard ? 1.4f : 1.0f,
                            win98Card ? rgb(128, 128, 128)
                                      : (lightCard ? rgba255(255, 255, 255, 236)
                                                   : (pal_.chrome == ThemeChrome::SwitchHome ? rgba255(255, 255, 255, 62)
                                                                                            : pal_.stroke)));

        // Cover strip.
        const float cx0 = x + 6.0f, cy0 = y + 6.0f, cw = kCardW - 12.0f, ch = 78.0f, cr = 13.0f;
        if (it.type == ObjType::Widget) {
            RGBA wt, wb;
            if (win98Card) {
                wt = wb = rgb(0, 0, 128);
            } else if (pal_.chrome == ThemeChrome::Socoma) {
                wt = wb = rgb(44, 44, 46);
            } else if (lightCard) {
                wt = mixc(rgb(246, 249, 255), pal_.accent, 0.22f);
                wb = mixc(rgb(220, 233, 252), pal_.accent2, 0.24f);
            } else {
                wt = mixc(rgb(22, 29, 60), pal_.accent, 0.26f);
                wb = mixc(rgb(8, 11, 24), pal_.accent2, 0.22f);
            }
            wt.a = wb.a = 255;
            tmp.fillRoundRect(cx0, cy0, cw, ch, cr, rgba255(wb.r, wb.g, wb.b, 255));
            ui::roundVGrad(tmp, cx0, cy0, cw, ch, cr, wt, wb);
            ui::roundGlow(tmp, cx0, cy0, cw, ch, cr, cx0 + cw * 0.80f, cy0 + ch * 0.15f, cw * 0.5f, alphaMul(pal_.accent, 0.34f));
            tmp.fillCircle(cx0 + cw * 0.5f, cy0 + ch * 0.5f, 22.0f,
                           lightCard ? rgba255(255, 255, 255, 110) : rgba255(255, 255, 255, 28));
            tmp.strokeCircle(cx0 + cw * 0.5f, cy0 + ch * 0.5f, 22.0f, 1.2f,
                             lightCard ? rgba255(20, 26, 50, 40) : rgba255(255, 255, 255, 60));
            drawWidgetGlyph(tmp, it.widget, cx0 + cw * 0.5f, cy0 + ch * 0.5f, 24.0f,
                            lightCard ? pal_.accent : rgb(255, 255, 255, 240));
            if (unavailable) tmp.fillRoundRect(cx0, cy0, cw, ch, cr, rgba255(6, 8, 15, 150));
        } else {
            bool showIcon = false;
            {
                auto st = config_.items.find(id);
                std::string style = (st != config_.items.end() && isValidCoverStyle(st->second.cover)) ? st->second.cover : "auto";
                showIcon = (style == "auto" && it.icon.valid() && it.iconState == 2);
            }
            if (showIcon) {
                tmp.fillRoundRect(cx0, cy0, cw, ch, cr, rgba255(10, 13, 26, 255));
                tmp.drawImageCover(it.icon, cx0, cy0, cw, ch, cr, 1.0f);
            } else {
                uint32_t hsh = hashId(id);
                float m = 0.20f + 0.22f * static_cast<float>(hsh & 0xFF) / 255.0f;
                RGBA cA = (hsh & 0x100) ? pal_.accent : pal_.accent2;
                RGBA cB = (hsh & 0x100) ? pal_.accent2 : pal_.accent;
                RGBA ct = mixc(rgb(17, 23, 48), cA, m);
                RGBA cb = mixc(rgb(7, 10, 22), cB, m * 0.8f);
                ct.a = cb.a = 255;
                tmp.fillRoundRect(cx0, cy0, cw, ch, cr, rgba255(cb.r, cb.g, cb.b, 255));
                ui::roundVGrad(tmp, cx0, cy0, cw, ch, cr, ct, cb);
                ui::roundGlow(tmp, cx0, cy0, cw, ch, cr, cx0 + cw * 0.82f, cy0 + ch * 0.12f, cw * 0.5f, alphaMul(cA, 0.36f));
                ui::roundGlow(tmp, cx0, cy0, cw, ch, cr, cx0 + cw * 0.10f, cy0 + ch * 0.95f, cw * 0.45f, alphaMul(cB, 0.30f));
                float gcx = cx0 + cw * 0.5f, gcy = cy0 + ch * 0.5f;
                tmp.fillCircle(gcx, gcy, 25.0f, rgba255(255, 255, 255, 32));
                tmp.strokeCircle(gcx, gcy, 25.0f, 1.2f, rgba255(255, 255, 255, 64));
                if (it.type == ObjType::Homebrew) {
                    TextStyle nts{FontWeight::Bold, 17.0f, rgb(255, 255, 255)};
                    textVC(tmp, gcx, gcy - 11.0f, 22.0f, nts, "NRO");
                } else {
                    drawIcon(tmp, Icon::Gamepad, gcx, gcy, 22.0f, rgb(255, 255, 255, 240));
                }
            }
            if (unavailable) tmp.fillRoundRect(cx0, cy0, cw, ch, cr, rgba255(6, 8, 15, 150));
        }

        // Type chip on the cover.
        {
            std::string tl = (it.type == ObjType::Game) ? typeName(ObjType::Game)
                             : (it.type == ObjType::Homebrew) ? "Homebrew"
                                                              : typeName(ObjType::Widget);
            TextStyle cts{FontWeight::SemiBold, 11.0f, rgb(255, 255, 255)};
            float tw = text_.width(cts, tl);
            float chipW = 10.0f + 6.0f + 5.0f + tw + 10.0f, chipH = 22.0f;
            float bx = x + 14.0f, by = y + 13.0f;
            tmp.fillRoundRect(bx, by, chipW, chipH, 11.0f, rgba255(6, 9, 18, 178));
            tmp.strokeRoundRect(bx + 0.5f, by + 0.5f, chipW - 1.0f, chipH - 1.0f, 10.5f, 1.0f, rgba255(255, 255, 255, 48));
            RGBA dot = it.type == ObjType::Homebrew ? pal_.warning : (it.type == ObjType::Widget ? pal_.success : pal_.accent);
            tmp.fillCircle(bx + 13.0f, by + chipH * 0.5f, 3.0f, dot);
            textVL(tmp, bx + 21.0f, by, chipH, cts, tl);
        }

        // Favorite + more buttons on the cover right side.
        auto st = config_.items.find(id);
        bool fav = st != config_.items.end() && st->second.favorite;
        float moreX = x + kCardW - 26.0f, moreY = y + 26.0f;
        if (fav) {
            float starX = moreX - 30.0f;
            tmp.fillCircle(starX, moreY, 13.0f, rgba255(6, 9, 18, 178));
            tmp.strokeCircle(starX, moreY, 13.0f, 1.0f, rgba255(255, 255, 255, 48));
            drawIcon(tmp, Icon::StarFilled, starX, moreY, 14.0f, pal_.warning);
        }
        tmp.fillCircle(moreX, moreY, 13.0f, rgba255(6, 9, 18, 178));
        tmp.strokeCircle(moreX, moreY, 13.0f, 1.0f, rgba255(255, 255, 255, 48));
        drawIcon(tmp, Icon::More, moreX, moreY, 14.0f, rgb(255, 255, 255, 235));

        // Title, subtitle, size.
        RGBA titleInk;
        if (win98Card) titleInk = unavailable ? rgb(96, 96, 96) : rgb(0, 0, 0);
        else if (lightCard) titleInk = unavailable ? rgba255(20, 24, 44, 150) : rgb(18, 24, 44);
        else titleInk = unavailable ? rgba255(255, 255, 255, 175) : rgb(255, 255, 255);
        TextStyle ts{FontWeight::SemiBold, 15.0f, titleInk};
        text_.drawEllipsized(tmp, x + 14.0f, y + 91.0f, kCardW - 28.0f, ts, displayTitle(it));
        TextStyle ss{FontWeight::Regular, 12.0f,
                     lightCard ? (unavailable ? rgb(168, 88, 0) : rgba255(18, 24, 44, 158))
                               : (unavailable ? pal_.warning : pal_.textDim)};
        std::string sub;
        if (unavailable) sub = tr("Недоступно", "Unavailable");
        else if (pending) sub = tr("Проверка…", "Checking…");
        else if (it.type == ObjType::Widget) sub = tr("Виджет рабочего стола", "Desktop widget");
        else if (!it.author.empty()) sub = it.author + (it.version.empty() ? "" : " · " + versionStr(it.version));
        else if (!it.version.empty()) sub = versionStr(it.version);
        else sub = typeName(it.type);
        std::string sizeText = (it.sizeKnown && !unavailable) ? formatSize(it.sizeBytes) : "";
        TextStyle szs{FontWeight::Medium, 12.0f, lightCard ? rgba255(18, 24, 44, 150) : pal_.textDim};
        float sizeW = sizeText.empty() ? 0.0f : text_.width(szs, sizeText);
        if (!sizeText.empty()) text_.drawRight(tmp, x + kCardW - 14.0f, y + 117.0f, szs, sizeText);
        text_.drawEllipsized(tmp, x + 14.0f, y + 117.0f, kCardW - 28.0f - (sizeText.empty() ? 0.0f : sizeW + 10.0f), ss, sub);

        // Unavailable banner.
        if (unavailable && !pending) {
            std::string lbl = tr("Файл не найден", "File not found");
            if (it.type == ObjType::Homebrew) lbl = tr("Файл не найден", "File not found");
            else lbl = tr("Недоступно", "Unavailable");
            TextStyle wts{FontWeight::SemiBold, 11.5f, rgb(255, 255, 255)};
            float tw = text_.width(wts, lbl);
            float bw = 30.0f + tw + 12.0f, bh = 24.0f;
            float bx = cx0 + (cw - bw) * 0.5f, by = cy0 + (ch - bh) * 0.5f;
            tmp.fillRoundRect(bx, by, bw, bh, 12.0f, rgba255(10, 13, 24, 225));
            tmp.strokeRoundRect(bx + 0.5f, by + 0.5f, bw - 1.0f, bh - 1.0f, 11.5f, 1.2f, alphaOf(pal_.warning, 140));
            drawIcon(tmp, Icon::Warning, bx + 15.0f, by + bh * 0.5f, 13.0f, pal_.warning);
            textVL(tmp, bx + 25.0f, by, bh, wts, lbl);
        }
    };

    std::vector<std::string> activeIds;
    activeIds.reserve(16);
    for (int i = 0; i < n; ++i) {
        const int row = i / kLibCols, col = i % kLibCols;
        const float lx = static_cast<float>(col) * kPitchX;
        const float ly = static_cast<float>(row) * kPitchY - scrollRows * kPitchY;
        if (ly + kCardH <= 0.0f || ly >= area.h) continue;
        const std::string &id = visible_[static_cast<size_t>(i)];
        LibraryItem *itp = item(id);
        if (!itp) continue;
        const LibraryItem &it = *itp;

        std::string key;
        key.reserve(200);
        auto add = [&](const std::string &v) { key += v; key += '|'; };
        add(config_.theme);
        add(config_.accent);
        add(config_.language);
        add(id);
        add(it.title);
        add(it.author);
        add(it.version);
        add(std::to_string(static_cast<int>(it.type)));
        add(std::to_string(static_cast<int>(it.widget)));
        add(it.available ? "a1" : "a0");
        add(it.pending ? "p1" : "p0");
        add(it.unavailableReason);
        add(std::to_string(it.iconState));
        add(it.icon.valid() ? "i1" : "i0");
        auto stit = config_.items.find(id);
        if (stit != config_.items.end()) {
            add(stit->second.favorite ? "f1" : "f0");
            add(stit->second.cover);
            add(stit->second.customTitle);
        } else {
            add("f0auto");
        }
        auto kit = libCardSpriteKeys_.find(id);
        auto sit = libCardSprites_.find(id);
        if (kit == libCardSpriteKeys_.end() || kit->second != key || sit == libCardSprites_.end() ||
            sit->second.w != spriteW || sit->second.h != spriteH) {
            Canvas &sprite = libCardSprites_[id];
            sprite.resize(spriteW, spriteH);
            sprite.clear(RGBA{0, 0, 0, 0});
            renderCardSprite(sprite, static_cast<float>(kPad), static_cast<float>(kPad), id, it);
            libCardSpriteKeys_[id] = key;
        }
        blitCanvasClipped(c, libCardSprites_[id], area.x + static_cast<int>(std::lround(lx)) - kPad,
                          area.y + static_cast<int>(std::lround(ly)) - kPad, area.x, area.y, area.x + area.w,
                          area.y + area.h);
        activeIds.push_back(id);
    }
    // Keep memory bounded: drop sprites for rows that scrolled out of view.
    for (auto it = libCardSprites_.begin(); it != libCardSprites_.end();) {
        if (std::find(activeIds.begin(), activeIds.end(), it->first) == activeIds.end()) {
            libCardSpriteKeys_.erase(it->first);
            it = libCardSprites_.erase(it);
        } else {
            ++it;
        }
    }

    // Selection ring: drawn dynamically on top of the cached cards, clipped to the grid viewport.
    int selIdx = -1;
    for (int i = 0; i < n; ++i) {
        if (visible_[static_cast<size_t>(i)] == libSelectedId_) {
            selIdx = i;
            break;
        }
    }
    if (selIdx >= 0) {
        const float sx = area.x + static_cast<float>(selIdx % kLibCols) * kPitchX;
        const float sy = area.y + static_cast<float>(selIdx / kLibCols) * kPitchY - scrollRows * kPitchY;
        const float th = (libFocus_ == LibFocus::Grid) ? 2.6f : 2.0f;
        if (pal_.chrome == ThemeChrome::Vita) {
            // LiveArea selection: accent glow ring around the pebble bubble (clipped to the grid viewport).
            const float bcx = sx + kCardW * 0.5f, bcy = sy + 52.0f;
            if (bcy - 48.0f >= area.y && bcy + 48.0f <= area.y + area.h) {
                c.softShadow(bcx - 48.0f, bcy - 48.0f, 96.0f, 96.0f, 48.0f, 16.0f, 3.0f, alphaOf(pal_.accent, 120));
            }
            strokeCircleClipped(c, bcx, bcy, 44.5f, th + 0.4f, pal_.accent, area.x, area.y, area.x + area.w,
                                area.y + area.h);
        } else {
            strokeRoundRectClipped(c, sx + 1.5f, sy + 1.5f, kCardW - 3.0f, kCardH - 3.0f, 14.5f, th, pal_.accent,
                                   area.x, area.y, area.x + area.w, area.y + area.h);
        }
    }

    // Hit regions (screen coordinates, clamped to the grid area).
    for (int i = 0; i < n; ++i) {
        int row = i / kLibCols, col = i % kLibCols;
        float x = area.x + static_cast<float>(col) * kPitchX;
        float y = area.y + static_cast<float>(row) * kPitchY - scrollRows * kPitchY;
        float x0 = std::max(x, area.x), y0 = std::max(y, area.y);
        float x1 = std::min(x + kCardW, area.x + area.w), y1 = std::min(y + kCardH, area.y + area.h);
        if (x1 - x0 < 8.0f || y1 - y0 < 8.0f) continue;
        const std::string &id = visible_[static_cast<size_t>(i)];
        addHit("lib:item:" + id, x0, y0, x1 - x0, y1 - y0);
        float mx0 = std::max(x + kCardW - 44.0f, area.x), my0 = std::max(y + 4.0f, area.y);
        float mx1 = std::min(x + kCardW, area.x + area.w), my1 = std::min(y + 48.0f, area.y + area.h);
        if (mx1 > mx0 && my1 > my0) addHit("lib:more:" + id, mx0, my0, mx1 - mx0, my1 - my0);
    }
}

// ---------------------------------------------------------------------------
// Details pane
// ---------------------------------------------------------------------------

void App::drawLibraryDetails(Canvas &c, const RectF &panel) {
    // Swallow taps on the drawer background so they never leak to grid cards under it.
    addHit("lib:details:panel", panel.x, panel.y, panel.w, panel.h);
    drawGlass(c, panel.x, panel.y, panel.w, panel.h, 22.0f, true, true);
    if (libFocus_ == LibFocus::Details) {
        c.strokeRoundRect(panel.x + 1.0f, panel.y + 1.0f, panel.w - 2.0f, panel.h - 2.0f, 21.0f, 1.8f,
                          alphaOf(pal_.accent, 165));
    }
    const float pad = 14.0f;
    const float ix = panel.x + pad, iw = panel.w - pad * 2.0f;

    // Drawer header + close control.
    TextStyle hts{FontWeight::SemiBold, 15.0f, pal_.text};
    textVL(c, ix, panel.y + 10.0f, 26.0f, hts, tr("Сведения", "Details"));
    const float closeCx = panel.right() - 26.0f, closeCy = panel.y + 23.0f;
    c.fillCircle(closeCx, closeCy, 12.0f, alphaOf(pal_.text, pal_.dark ? 20 : 16));
    c.strokeCircle(closeCx, closeCy, 12.0f, 1.0f, pal_.stroke);
    drawIcon(c, Icon::Close, closeCx, closeCy, 11.0f, pal_.textDim);
    addHit("lib:details-close", closeCx - 18.0f, closeCy - 18.0f, 36.0f, 36.0f);

    const float contentY = panel.y + 42.0f;
    const LibraryItem *sel = selectedLibraryItem();
    if (!sel) {
        const float cx = panel.cx(), cy = panel.y + panel.h * 0.5f;
        c.fillCircle(cx, cy - 30.0f, 30.0f, alphaOf(pal_.text, 16));
        c.strokeCircle(cx, cy - 30.0f, 30.0f, 1.4f, pal_.stroke);
        drawIcon(c, Icon::Library, cx, cy - 30.0f, 26.0f, pal_.textFaint);
        TextStyle ts{FontWeight::SemiBold, 16.0f, pal_.textDim};
        textVC(c, cx, cy + 10.0f, 24.0f, ts, tr("Ничего не выбрано", "Nothing selected"));
        TextStyle sub{FontWeight::Regular, 12.8f, pal_.textFaint};
        auto lines = text_.wrap(iw - 40.0f, sub,
                                tr("Выберите объект в сетке, чтобы открыть его действие.", "Select an item in the grid to see details."), 2);
        float ly = cy + 38.0f;
        for (const auto &l : lines) {
            textVC(c, cx, ly, 20.0f, sub, l);
            ly += 20.0f;
        }
        return;
    }

    auto st = config_.items.find(sel->id);
    const bool fav = st != config_.items.end() && st->second.favorite;
    const bool pending = sel->pending;
    const bool unavailable = !pending && !sel->available;
    const bool isWidget = sel->type == ObjType::Widget;

    // Preview.
    RectF prev{ix, contentY, iw, 132.0f};
    if (isWidget) {
        Card tmpCard;
        tmpCard.itemId = sel->id;
        tmpCard.snapshotType = ObjType::Widget;
        drawWidget(c, sel, tmpCard, prev, 1.0f);
        c.strokeRoundRect(prev.x + 0.5f, prev.y + 0.5f, prev.w - 1.0f, prev.h - 1.0f, 19.5f, 1.0f, alphaOf(pal_.text, 50));
        if (fav) {
            float fx = prev.x + prev.w - 26.0f, fy = prev.y + 24.0f;
            c.fillCircle(fx, fy, 12.0f, rgba255(8, 11, 22, 170));
            c.strokeCircle(fx, fy, 12.0f, 1.0f, rgba255(255, 255, 255, 60));
            drawIcon(c, Icon::StarFilled, fx, fy, 13.0f, pal_.warning);
        }
    } else {
        Card tmpCard;
        tmpCard.itemId = sel->id;
        tmpCard.snapshotType = sel->type;
        tmpCard.snapshotTitle = sel->title;
        drawCardCover(c, tmpCard, sel, prev, 14.0f, 1.0f, false);
        c.strokeRoundRect(prev.x + 0.5f, prev.y + 0.5f, prev.w - 1.0f, prev.h - 1.0f, 13.5f, 1.0f, rgba255(255, 255, 255, 54));
        // Type chip bottom-left.
        std::string tl = typeName(sel->type);
        TextStyle cts{FontWeight::SemiBold, 11.2f, rgb(255, 255, 255)};
        float tw = text_.width(cts, tl);
        float bw = 10.0f + 6.0f + 5.0f + tw + 10.0f, bh = 22.0f;
        float bx = prev.x + 10.0f, by = prev.y + prev.h - 10.0f - bh;
        c.fillRoundRect(bx, by, bw, bh, 11.0f, rgba255(6, 9, 18, 190));
        c.strokeRoundRect(bx + 0.5f, by + 0.5f, bw - 1.0f, bh - 1.0f, 10.5f, 1.0f, rgba255(255, 255, 255, 54));
        RGBA dot = sel->type == ObjType::Homebrew ? pal_.warning : pal_.accent;
        c.fillCircle(bx + 12.0f, by + bh * 0.5f, 2.8f, dot);
        textVL(c, bx + 20.0f, by, bh, cts, tl);
        if (fav) {
            float fx = prev.x + prev.w - 24.0f, fy = prev.y + 22.0f;
            c.fillCircle(fx, fy, 12.0f, rgba255(6, 9, 18, 190));
            c.strokeCircle(fx, fy, 12.0f, 1.0f, rgba255(255, 255, 255, 54));
            drawIcon(c, Icon::StarFilled, fx, fy, 13.0f, pal_.warning);
        }
        if (unavailable || pending) {
            c.fillRoundRect(prev.x, prev.y, prev.w, prev.h, 14.0f, rgba255(6, 8, 15, pending ? 110 : 130));
            std::string lbl = pending ? tr("Проверка…", "Checking…") : tr("Недоступно", "Unavailable");
            TextStyle wts{FontWeight::SemiBold, 12.4f, rgb(255, 255, 255)};
            float twL = text_.width(wts, lbl);
            float cw = 38.0f + twL + 14.0f, ch = 30.0f;
            float cx0 = prev.x + (prev.w - cw) * 0.5f, cy0 = prev.y + (prev.h - ch) * 0.5f;
            c.fillRoundRect(cx0, cy0, cw, ch, 15.0f, rgba255(10, 13, 24, 228));
            c.strokeRoundRect(cx0 + 0.5f, cy0 + 0.5f, cw - 1.0f, ch - 1.0f, 14.5f, 1.2f, alphaOf(pal_.warning, 140));
            if (pending) drawSpinner(c, cx0 + 17.0f, cy0 + ch * 0.5f, 5.5f, 3.0f, animTime_ * 5.0f, pal_.textDim);
            else drawIcon(c, Icon::Warning, cx0 + 17.0f, cy0 + ch * 0.5f, 15.0f, pal_.warning);
            textVL(c, cx0 + 31.0f, cy0, ch, wts, lbl);
        }
    }

    // Title + meta.
    const float titleY = prev.bottom() + 8.0f;
    TextStyle ts{FontWeight::SemiBold, 17.0f, pal_.text};
    float tlh = text_.lineHeight(ts.weight, ts.size);
    auto titleLines = text_.wrap(iw, ts, displayTitle(*sel), 2);
    if (titleLines.empty()) titleLines.push_back("");
    for (size_t i = 0; i < titleLines.size(); ++i)
        text_.draw(c, ix, titleY + static_cast<float>(i) * tlh, ts, titleLines[i]);
    float metaY = titleY + static_cast<float>(titleLines.size()) * tlh + 1.0f;
    TextStyle ms{FontWeight::Medium, 12.6f, pal_.textDim};
    std::string meta;
    if (isWidget) {
        meta = typeName(ObjType::Widget) + tr(" · всегда доступен", " · always available");
    } else {
        std::string a = sel->author;
        std::string v = versionStr(sel->version);
        if (!a.empty() && !v.empty()) meta = a + " · " + v;
        else if (!a.empty()) meta = a;
        else if (!v.empty()) meta = v;
        else meta = typeName(sel->type);
    }
    text_.drawEllipsized(c, ix, metaY, iw, ms, meta);

    // Info rows.
    float ry = std::max(metaY + 21.0f, titleY + 62.0f);
    TextStyle ls{FontWeight::Regular, 12.2f, pal_.textFaint};
    TextStyle vs{FontWeight::Medium, 12.7f, pal_.text};
    const float lx = ix, vx = ix + 82.0f, vw = iw - 82.0f;
    const float actionsTop = panel.bottom() - pad - (2.0f * 40.0f + 6.0f);
    auto infoRow = [&](float y, const std::string &label, const std::string &value, RGBA valueCol) {
        if (y + 19.0f > actionsTop - 4.0f) return;
        textVL(c, lx, y, 20.0f, ls, label);
        TextStyle s = vs;
        s.color = valueCol;
        text_.drawEllipsized(c, vx, y + 1.0f, vw, s, value);
    };
    infoRow(ry, tr("Тип", "Type"), typeName(sel->type), pal_.text);
    ry += 20.0f;
    if (!isWidget) {
        std::string sizeStr = sel->sizeKnown ? formatSize(sel->sizeBytes) : tr("Нет данных", "No data");
        infoRow(ry, tr("Размер", "Size"), sizeStr, sel->sizeKnown ? pal_.text : pal_.textDim);
        ry += 20.0f;
    }
    {
        std::string stateStr;
        RGBA stateCol = pal_.text;
        if (pending) {
            stateStr = tr("Проверка…", "Checking…");
            stateCol = pal_.textDim;
        } else if (!sel->available) {
            stateStr = sel->unavailableReason.empty() ? std::string(tr("Недоступно", "Unavailable")) : sel->unavailableReason;
            stateCol = pal_.warning;
        } else {
            stateStr = tr("Доступно", "Available");
            stateCol = pal_.success;
        }
        infoRow(ry, tr("Состояние", "State"), stateStr, stateCol);
        ry += 20.0f;
    }
    if (isWidget) {
        TextStyle ds{FontWeight::Regular, 12.2f, pal_.textDim};
        auto dlines = text_.wrap(iw, ds, widgetDescription(sel->widget), 2);
        float dy = ry;
        for (const auto &l : dlines) {
            if (dy + 17.0f > actionsTop - 4.0f) break;
            text_.draw(c, ix, dy, ds, l);
            dy += 17.0f;
        }
    } else if (sel->type == ObjType::Homebrew) {
        infoRow(ry, tr("Путь", "Path"), sel->path.empty() ? "—" : sel->path, pal_.text);
        ry += 20.0f;
    }

    // Actions (2-column grid, pinned to the bottom of the drawer).
    struct Action {
        Icon icon;
        bool enabled;
        std::string label;
    };
    std::vector<Action> acts;
    const std::string favLabel = fav ? tr("Из избранного", "Unfavorite") : tr("В избранное", "Favorite");
    if (!isWidget) {
        acts.push_back({Icon::Play, sel->available && !sel->pending, tr("Запустить", "Launch")});
        acts.push_back({fav ? Icon::StarFilled : Icon::Star, true, favLabel});
        acts.push_back({Icon::Home, true, tr("На стол…", "Add to desktop…")});
        acts.push_back({Icon::Info, true, tr("Сведения", "Details")});
    } else {
        acts.push_back({Icon::Home, true, tr("На стол…", "Add to desktop…")});
        acts.push_back({fav ? Icon::StarFilled : Icon::Star, true, favLabel});
        acts.push_back({Icon::Info, true, tr("Сведения", "Details")});
    }
    const float gap = 6.0f;
    const float btnW = (iw - gap) * 0.5f, btnH = 40.0f;
    for (int i = 0; i < static_cast<int>(acts.size()); ++i) {
        const Action &act = acts[static_cast<size_t>(i)];
        float bx = ix + static_cast<float>(i % 2) * (btnW + gap);
        float by = actionsTop + static_cast<float>(i / 2) * (btnH + gap);
        const bool focused = (libFocus_ == LibFocus::Details && libDetailAction_ == i);
        const bool en = act.enabled;
        if (focused && en) {
            ui::roundVGrad(c, bx, by, btnW, btnH, 12.0f, pal_.accent, pal_.accent2);
            c.strokeRoundRect(bx + 0.5f, by + 0.5f, btnW - 1.0f, btnH - 1.0f, 11.5f, 1.0f, rgba255(255, 255, 255, 78));
        } else if (focused) {
            c.fillRoundRect(bx, by, btnW, btnH, 12.0f, alphaOf(pal_.warning, 30));
            c.strokeRoundRect(bx + 1.0f, by + 1.0f, btnW - 2.0f, btnH - 2.0f, 11.0f, 1.8f, pal_.warning);
        } else {
            c.fillRoundRect(bx, by, btnW, btnH, 12.0f, alphaOf(pal_.text, pal_.dark ? (en ? 20 : 10) : (en ? 18 : 8)));
            c.strokeRoundRect(bx + 0.5f, by + 0.5f, btnW - 1.0f, btnH - 1.0f, 11.5f, 1.0f,
                              alphaOf(pal_.text, en ? 46 : 24));
        }
        RGBA ink = (focused && en) ? pal_.onAccent : (en ? pal_.text : pal_.textFaint);
        drawIcon(c, act.icon, bx + 18.0f, by + btnH * 0.5f, 14.0f, ink);
        TextStyle bts{FontWeight::SemiBold, 12.4f, ink};
        text_.drawEllipsized(c, bx + 32.0f, by + (btnH - text_.lineHeight(bts.weight, bts.size)) * 0.5f, btnW - 40.0f, bts,
                             act.label);
        addHit("lib:detail:" + std::to_string(i), bx, by, btnW, btnH);
    }
}

// ---------------------------------------------------------------------------
// Library screen
// ---------------------------------------------------------------------------

void App::renderLibrary(Canvas &c) {
    // ----- compact single-row toolbar -----
    const RectF searchR = ui_layout::libSearchRect();
    const float tbMid = searchR.cy();
    const bool searchFocused = (libFocus_ == LibFocus::Toolbar && libToolbarIndex_ == 0);
    if (searchFocused && !gUiStyle.noShadows)
        c.softShadow(searchR.x, searchR.y + 1.0f, searchR.w, searchR.h, 21.0f, 10.0f, 1.5f, alphaOf(pal_.accent, 70));
    drawGlass(c, searchR.x, searchR.y, searchR.w, searchR.h, 21.0f, searchFocused, false);
    if (searchFocused) c.strokeRoundRect(searchR.x + 0.5f, searchR.y + 0.5f, searchR.w - 1.0f, searchR.h - 1.0f, 20.5f, 1.8f, pal_.accent);
    drawIcon(c, Icon::Search, searchR.x + 20.0f, tbMid, 17.0f, searchFocused ? pal_.accent : pal_.textDim);
    TextStyle ps{FontWeight::Regular, 13.4f, libSearch_.empty() ? pal_.textFaint : pal_.text};
    std::string searchShown = libSearch_.empty() ? tr("Поиск…", "Search…") : libSearch_;
    searchShown = text_.ellipsize(searchR.w - 40.0f - (libSearch_.empty() ? 12.0f : 40.0f), ps, searchShown);
    textVL(c, searchR.x + 39.0f, searchR.y, searchR.h, ps, searchShown);
    addHit("lib:search", searchR.x, searchR.y, searchR.w, searchR.h);
    if (!libSearch_.empty()) {
        const float clrX = searchR.right() - 22.0f;
        c.fillCircle(clrX, tbMid, 10.0f, alphaOf(pal_.text, 26));
        drawIcon(c, Icon::Close, clrX, tbMid, 9.5f, pal_.textDim);
        addHit("lib:search:clear", searchR.right() - 40.0f, searchR.y + 4.0f, 34.0f, searchR.h - 8.0f);
    }

    // Filter chips with counts; the compact row leaves room for sort/refresh/details.
    const char *fkeys[6] = {"all", "game", "homebrew", "widget", "favorites", "recent"};
    float fx = searchR.right() + 8.0f;
    const RectF sortR = ui_layout::libSortRect();
    const float chipH = 32.0f, chipY = tbMid - chipH * 0.5f;
    const float chipLimit = sortR.x - 8.0f;
    int favCount = 0, recentCount = 0;
    for (const auto &kv : config_.items) {
        if (kv.second.favorite) ++favCount;
        if (kv.second.lastPlayed > 0) ++recentCount;
    }
    for (int i = 0; i < 6; ++i) {
        bool active = config_.filter == fkeys[i];
        std::string lbl = filterName(fkeys[i]);
        int cnt = 0;
        if (i == 0) cnt = static_cast<int>(items_.size());
        else if (i == 1) cnt = libraryCount(ObjType::Game);
        else if (i == 2) cnt = libraryCount(ObjType::Homebrew);
        else if (i == 3) cnt = libraryCount(ObjType::Widget);
        else if (i == 4) cnt = favCount;
        else cnt = recentCount;
        std::string cs = std::to_string(cnt);
        TextStyle ls{active ? FontWeight::SemiBold : FontWeight::Medium, 12.2f, active ? pal_.onAccent : pal_.textDim};
        TextStyle cst{FontWeight::Medium, 10.6f, active ? alphaOf(pal_.onAccent, 178) : pal_.textFaint};
        float tw = text_.width(ls, lbl), cw = text_.width(cst, cs);
        float w = 8.0f + tw + 4.0f + cw + 8.0f;
        if (fx + w > chipLimit) break;
        if (active) {
            ui::roundVGrad(c, fx, chipY, w, chipH, chipH * 0.5f, pal_.accent, pal_.accent2);
            if (pal_.chrome != ThemeChrome::Win98 && pal_.chrome != ThemeChrome::PSP)
                c.strokeRoundRect(fx + 0.5f, chipY + 0.5f, w - 1.0f, chipH - 1.0f, chipH * 0.5f - 0.5f, 1.0f,
                                  alphaOf(rgb(255, 255, 255), 70));
        } else if (pal_.chrome == ThemeChrome::Win98) {
            drawGlass(c, fx, chipY, w, chipH, 0.0f, false, false);
        } else if (pal_.chrome == ThemeChrome::Socoma) {
            c.fillRoundRect(fx, chipY, w, chipH, chipH * 0.5f, pal_.chip);
            c.strokeRoundRect(fx + 0.5f, chipY + 0.5f, w - 1.0f, chipH - 1.0f, chipH * 0.5f - 0.5f, 1.0f, pal_.stroke);
        } else {
            c.fillRoundRect(fx, chipY, w, chipH, chipH * 0.5f, alphaOf(pal_.text, pal_.dark ? 18 : 20));
            c.strokeRoundRect(fx + 0.5f, chipY + 0.5f, w - 1.0f, chipH - 1.0f, chipH * 0.5f - 0.5f, 1.0f, pal_.stroke);
        }
        textVL(c, fx + 8.0f, chipY, chipH, ls, lbl);
        textVR(c, fx + w - 8.0f, chipY, chipH, cst, cs);
        addHit(std::string("lib:filter:") + fkeys[i], fx, chipY, w, chipH);
        fx += w + 4.0f;
    }

    // Sort control.
    {
        const bool sortFocused = (libFocus_ == LibFocus::Toolbar && libToolbarIndex_ == 1);
        if (sortFocused && !gUiStyle.noShadows)
            c.softShadow(sortR.x, sortR.y + 1.0f, sortR.w, sortR.h, 21.0f, 10.0f, 1.5f, alphaOf(pal_.accent, 70));
        drawGlass(c, sortR.x, sortR.y, sortR.w, sortR.h, 21.0f, sortFocused, false);
        if (sortFocused) c.strokeRoundRect(sortR.x + 0.5f, sortR.y + 0.5f, sortR.w - 1.0f, sortR.h - 1.0f, 20.5f, 1.8f, pal_.accent);
        drawIcon(c, Icon::ChevronDown, sortR.x + 19.0f, tbMid, 12.0f, sortFocused ? pal_.accent : pal_.textDim);
        TextStyle sts{FontWeight::Medium, 13.2f, pal_.text};
        std::string sl = sortName(config_.filter == "recent" ? "recent" : config_.sort);
        text_.drawEllipsized(c, sortR.x + 32.0f, sortR.y + (sortR.h - text_.lineHeight(sts.weight, sts.size)) * 0.5f, sortR.w - 42.0f, sts, sl);
        addHit("lib:sort", sortR.x, sortR.y, sortR.w, sortR.h);
    }

    // Refresh control.
    const RectF resR = ui_layout::libRescanRect();
    {
        const bool rescanFocused = (libFocus_ == LibFocus::Toolbar && libToolbarIndex_ == 2);
        if (rescanFocused && !gUiStyle.noShadows)
            c.softShadow(resR.x, resR.y + 1.0f, resR.w, resR.h, 21.0f, 10.0f, 1.5f, alphaOf(pal_.accent, 70));
        drawGlass(c, resR.x, resR.y, resR.w, resR.h, 21.0f, rescanFocused, false);
        if (rescanFocused) c.strokeRoundRect(resR.x + 0.5f, resR.y + 0.5f, resR.w - 1.0f, resR.h - 1.0f, 20.5f, 1.8f, pal_.accent);
        if (scan_.active) {
            drawSpinner(c, resR.x + 20.0f, tbMid, 6.5f, 3.0f, animTime_ * 5.4f, pal_.accent);
        } else {
            drawIcon(c, Icon::Refresh, resR.x + 20.0f, tbMid, 15.0f, rescanFocused ? pal_.accent : pal_.text);
        }
        TextStyle rts{FontWeight::Medium, 13.0f, pal_.text};
        const std::string rl = scan_.active ? tr("Сканирование", "Scanning") : tr("Обновить", "Refresh");
        text_.drawEllipsized(c, resR.x + 34.0f, resR.y + (resR.h - text_.lineHeight(rts.weight, rts.size)) * 0.5f, resR.w - 42.0f, rts, rl);
        addHit("lib:rescan", resR.x, resR.y, resR.w, resR.h);
    }

    // Details drawer toggle.
    const RectF detR = ui_layout::libDetailsToggleRect();
    {
        const bool detOpen = config_.libraryDetails;
        const bool detFocused = (libFocus_ == LibFocus::Toolbar && libToolbarIndex_ == 3);
        if (detOpen) {
            ui::roundVGrad(c, detR.x, detR.y, detR.w, detR.h, 21.0f, pal_.accent, pal_.accent2);
            if (pal_.chrome != ThemeChrome::Win98 && pal_.chrome != ThemeChrome::PSP)
                c.strokeRoundRect(detR.x + 0.5f, detR.y + 0.5f, detR.w - 1.0f, detR.h - 1.0f, 20.5f, 1.0f, alphaOf(rgb(255, 255, 255), 72));
            drawIcon(c, Icon::Info, detR.cx(), tbMid, 18.0f, pal_.onAccent);
        } else {
            drawGlass(c, detR.x, detR.y, detR.w, detR.h, 21.0f, detFocused, false);
            drawIcon(c, Icon::Info, detR.cx(), tbMid, 18.0f, detFocused ? pal_.accent : pal_.textDim);
        }
        if (detFocused) {
            c.strokeRoundRect(detR.x + 0.5f, detR.y + 0.5f, detR.w - 1.0f, detR.h - 1.0f, 20.5f, 1.8f,
                              detOpen ? rgba255(255, 255, 255, 150) : pal_.accent);
        }
        addHit("lib:details-toggle", detR.x, detR.y, detR.w, detR.h);
    }

    // Scan progress bar under the toolbar.
    if (scan_.active) {
        const float barX = ui_layout::kLibMarginX, barY = ui_layout::kLibToolbarY + ui_layout::kLibToolbarH + 3.0f,
                    barW = ui_layout::kLibContentW;
        c.fillRoundRect(barX, barY, barW, 3.0f, 1.5f, alphaOf(pal_.text, 24));
        float t = scan_.total > 0 ? static_cast<float>(scan_.done) / static_cast<float>(scan_.total)
                                  : (0.25f + 0.15f * std::sin(animTime_ * 3.0f));
        t = std::clamp(t, 0.02f, 1.0f);
        ui::roundVGrad(c, barX, barY, std::max(6.0f, barW * t), 3.0f, 1.5f, pal_.accent, pal_.accent2);
    }

    // ----- grid / empty state -----
    const RectF gridArea = ui_layout::libGridArea();
    if (visible_.empty()) {
        drawEmptyState(c, gridArea);
    } else {
        drawLibraryGrid(c, gridArea);
        // Scrollbar (uses semantic text colour so it stays visible in light themes).
        const int rows = (static_cast<int>(visible_.size()) + kLibCols - 1) / kLibCols;
        if (rows > ui_layout::kLibVisibleRows) {
            const float trackX = ui_layout::kLibMarginX + ui_layout::kLibContentW + 12.0f;
            const float trackY = gridArea.y, trackH = gridArea.h;
            c.fillRoundRect(trackX, trackY, 4.0f, trackH, 2.0f, alphaOf(pal_.text, 26));
            const float thumbH = std::max(40.0f, trackH * static_cast<float>(ui_layout::kLibVisibleRows) / static_cast<float>(rows));
            const float maxScroll = static_cast<float>(rows - ui_layout::kLibVisibleRows);
            const float t = maxScroll > 0.0f ? std::clamp(libScrollRow_ / maxScroll, 0.0f, 1.0f) : 0.0f;
            const float thumbY = trackY + (trackH - thumbH) * t;
            ui::roundVGrad(c, trackX, thumbY, 4.0f, thumbH, 2.0f, pal_.accent, pal_.accent2);
        }
    }

    // ----- collapsible details drawer (overlays the right side of the grid) -----
    if (config_.libraryDetails) drawLibraryDetails(c, ui_layout::libDetailsDrawer());

    // ----- hints -----
    std::vector<HintItem> left, right;
    if (libFocus_ == LibFocus::Toolbar) {
        left.push_back({"A", tr("Выбрать", "Select")});
        left.push_back({"←→", tr("Поле", "Field")});
        right.push_back({"↓", tr("К списку", "To items")});
        right.push_back({"B", tr("К списку", "To items")});
    } else if (libFocus_ == LibFocus::Details) {
        left.push_back({"A", tr("Действие", "Action")});
        left.push_back({"↑↓", tr("Выбор", "Choose")});
        right.push_back({"←", tr("К сетке", "To grid")});
        right.push_back({"B", tr("Закрыть", "Close")});
    } else {
        const LibraryItem *sel = selectedLibraryItem();
        bool widgetSel = sel && sel->type == ObjType::Widget;
        left.push_back({"A", widgetSel ? tr("На стол", "Add") : tr("Запуск", "Launch")});
        left.push_back({"X", tr("Меню", "Menu")});
        left.push_back({"Y", tr("Избранное", "Favorite")});
        left.push_back({"L/R", tr("Фильтр", "Filter")});
        right.push_back({"ZR", tr("Обновить", "Refresh")});
        right.push_back({"−", tr("Настройки", "Settings")});
    }
    drawHints(c, left, right);
}
