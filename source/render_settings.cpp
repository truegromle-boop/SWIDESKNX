#include "app.h"
#include "icons.h"
#include "theme.h"
#include "ui_draw.h"
#include "version.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace {

constexpr int kSectionCount = 5;

const char *sectionRu(int s) {
    switch (s) {
    case 0: return "Оформление";
    case 1: return "Рабочее пространство";
    case 2: return "Система";
    case 3: return "Управление";
    case 4: return "О программе";
    default: return "";
    }
}

const char *sectionEn(int s) {
    switch (s) {
    case 0: return "Appearance";
    case 1: return "Workspace";
    case 2: return "System";
    case 3: return "Controls";
    case 4: return "About";
    default: return "";
    }
}

Icon sectionIcon(int s) {
    switch (s) {
    case 0: return Icon::Sparkles;
    case 1: return Icon::Layers;
    case 2: return Icon::Settings;
    case 3: return Icon::Gamepad;
    default: return Icon::Info;
    }
}

const char *sectionSubRu(int s) {
    switch (s) {
    case 0: return "Тема, акцент, обои, язык, анимации и Reduced Motion";
    case 1: return "Столы, сетка, поведение элементов и подсказки";
    case 2: return "Сведения о консоли, диагностика и восстановление настроек";
    case 3: return "Кнопки и жесты DeskNX";
    default: return "Версия, репозиторий и сброс оформления";
    }
}

const char *sectionSubEn(int s) {
    switch (s) {
    case 0: return "Theme, accent, wallpaper, language, animations and Reduced Motion";
    case 1: return "Desktops, grid, element behaviour and hints";
    case 2: return "Console information, diagnostics and settings recovery";
    case 3: return "DeskNX buttons and gestures";
    default: return "Version, repository and appearance reset";
    }
}

struct GuideEntry {
    const char *key;
    const char *ru;
    const char *en;
};

struct GuideCard {
    Icon icon;
    const char *titleRu;
    const char *titleEn;
    std::vector<GuideEntry> entries;
};

std::vector<GuideCard> guideCards() {
    std::vector<GuideCard> cards;
    cards.push_back({Icon::Home, "Рабочий стол", "Desktop",
                     {{"A", "Открыть плитку или запустить", "Open tile or launch"},
                      {"X", "Меню плитки", "Tile menu"},
                      {"Y", "В избранное", "Toggle favorite"},
                      {"ZL", "Режим редактирования", "Edit mode"},
                      {"L/R", "Переключить стол", "Switch desktop"},
                      {"+", "Сведения о плитке", "Tile details"},
                      {"−", "Настройки", "Settings"},
                      {"L3", "Инструменты и быстрые настройки", "Tools and quick settings"}}});
    cards.push_back({Icon::Move, "Режим редактирования", "Edit mode",
                     {{"A", "Взять или положить плитку", "Pick up or drop a tile"},
                      {"X", "Размер плитки (для курсора)", "Tile size (on cursor)"},
                      {"D-Pad", "Двигать курсор или плитку", "Move cursor or tile"},
                      {"Y", "В избранное", "Toggle favorite"},
                      {"B", "Отмена, затем «Готово»", "Cancel, then \u00abDone\u00bb"},
                      {"ZL", "Выйти из редактирования", "Exit edit mode"}}});
    cards.push_back({Icon::Library, "Библиотека", "Library",
                     {{"A", "Действие с объектом", "Item action"},
                      {"Y", "В избранное", "Toggle favorite"},
                      {"X", "Меню объекта", "Item menu"},
                      {"L/R", "Фильтр: все, игры, Homebrew…", "Filter: all, games, Homebrew…"},
                      {"ZR", "Обновить библиотеку", "Refresh library"},
                      {"B", "Назад к сетке", "Back to grid"},
                      {"−", "Настройки", "Settings"}}});
    cards.push_back({Icon::Gamepad, "Меню и диалоги", "Menus and dialogs",
                     {{"D-Pad", "Выбор пункта", "Select entry"},
                      {"A", "Подтвердить", "Confirm"},
                      {"B", "Закрыть или отмена", "Close or cancel"},
                      {"L3", "Инструменты: быстрые настройки, диагностика", "Tools: quick settings, diagnostics"},
                      {"Touch", "Касание и свайпы работают везде", "Touch and swipes work everywhere"}}});
    return cards;
}

} // namespace

// ---------------------------------------------------------------------------
// Sidebar
// ---------------------------------------------------------------------------

void App::drawSettingsSidebar(Canvas &c, float x, float y, float w, float h) {
    drawGlass(c, x, y, w, h, 24.0f, false, true);
    drawTrafficLights(c, x + 26.0f, y + 28.0f);
    const int sec = std::clamp(settingsSection_, 0, kSectionCount - 1);

    TextStyle cap;
    cap.weight = FontWeight::SemiBold;
    cap.size = 11.0f;
    cap.color = pal_.textFaint;
    textVL(c, x + (pal_.chrome == ThemeChrome::MacOS ? 84.0f : 24.0f), y + 20.0f, 18.0f, cap,
           tr("РАЗДЕЛЫ", "SECTIONS"));

    const float fx = x + 12.0f, fw = w - 24.0f, itemH = 70.0f, gap = 8.0f;
    float fy = y + 50.0f;
    for (int i = 0; i < kSectionCount; ++i) {
        const bool active = (i == sec);
        const float cy = fy + itemH * 0.5f;
        if (active) {
            c.softShadow(fx, fy + 4.0f, fw, itemH, 18.0f, 14.0f, 1.0f, alphaOf(pal_.accent, 78));
            ui::roundVGrad(c, fx, fy, fw, itemH, 18.0f, pal_.accent, pal_.accent2);
            c.strokeRoundRect(fx + 0.5f, fy + 0.5f, fw - 1.0f, itemH - 1.0f, 17.5f, 1.0f, rgba255(255, 255, 255, 82));
            // Icon tile.
            c.fillCircle(fx + 32.0f, cy, 18.0f, rgba255(255, 255, 255, 46));
            drawIcon(c, sectionIcon(i), fx + 32.0f, cy, 20.0f, pal_.onAccent);
            TextStyle ts;
            ts.weight = FontWeight::SemiBold;
            ts.size = 16.0f;
            ts.color = pal_.onAccent;
            textVL(c, fx + 60.0f, fy, itemH, ts, ru() ? sectionRu(i) : sectionEn(i));
        } else {
            c.fillRoundRect(fx, fy, fw, itemH, 18.0f, rgba255(255, 255, 255, 10));
            c.strokeRoundRect(fx + 0.5f, fy + 0.5f, fw - 1.0f, itemH - 1.0f, 17.5f, 1.0f, rgba255(255, 255, 255, 22));
            c.fillCircle(fx + 32.0f, cy, 18.0f, rgba255(255, 255, 255, 18));
            drawIcon(c, sectionIcon(i), fx + 32.0f, cy, 19.0f, pal_.textDim);
            TextStyle ts;
            ts.weight = FontWeight::Medium;
            ts.size = 15.5f;
            ts.color = pal_.text;
            textVL(c, fx + 60.0f, fy, itemH, ts, ru() ? sectionRu(i) : sectionEn(i));
        }
        addHit("set:section:" + std::to_string(i), fx, fy, fw, itemH);
        fy += itemH + gap;
    }

    // Footer.
    const float footY = y + h - 74.0f;
    c.fillRect(x + 22.0f, footY, w - 44.0f, 1.0f, rgba255(255, 255, 255, 24));
    TextStyle vs;
    vs.weight = FontWeight::SemiBold;
    vs.size = 12.5f;
    vs.color = pal_.textDim;
    textVL(c, x + 24.0f, footY + 10.0f, 20.0f, vs, "DeskNX " DESKNX_VERSION);
    TextStyle ns;
    ns.weight = FontWeight::Regular;
    ns.size = 11.5f;
    ns.color = pal_.textFaint;
    auto note = text_.wrap(w - 48.0f, ns, tr("Изменения сохраняются автоматически", "Changes are saved automatically"), 2);
    float ny = footY + 32.0f;
    for (const auto &l : note) {
        text_.draw(c, x + 24.0f, ny, ns, l);
        ny += 15.0f;
    }
}

// ---------------------------------------------------------------------------
// Setting rows (appearance, desktops, system, about)
// ---------------------------------------------------------------------------

void App::drawSettingRows(Canvas &c, float x, float y, float w, int section) {
    auto rows = settingRows(section);
    const int n = static_cast<int>(rows.size());
    if (n <= 0) return;

    const float rx = x, rw = w, rowH = 46.0f, gap = 6.0f, step = rowH + gap;
    const float rr = rx + rw - 16.0f;
    const int visibleRows = 7;
    const float listBottom = y + visibleRows * step - gap + 2.0f;

    std::string deskWp = "aurora";
    if (!config_.desktops.empty()) {
        int di = std::clamp(config_.activeDesktop, 0, static_cast<int>(config_.desktops.size()) - 1);
        deskWp = config_.desktops[static_cast<size_t>(di)].wallpaper;
    }

    for (int i = 0; i < n; ++i) {
        const SettingRow &row = rows[static_cast<size_t>(i)];
        const float ry = y + static_cast<float>(i) * step - settingsScroll_;
        if (ry < y - 1.0f || ry + rowH > listBottom + 1.0f) continue;
        const float cy = ry + rowH * 0.5f;
        const bool focused = (i == settingsRow_);
        const bool en = row.enabled;

        // Row background.
        if (focused) {
            const float fp = focusPhase();
            c.fillRoundRect(rx, ry, rw, rowH, 13.0f, alphaOf(pal_.accent, static_cast<uint8_t>(std::clamp(30.0f * fp, 0.0f, 255.0f))));
            c.strokeRoundRect(rx + 0.5f, ry + 0.5f, rw - 1.0f, rowH - 1.0f, 12.5f, 1.8f, alphaOf(pal_.accent, 200));
            c.fillRoundRect(rx + 8.0f, ry + (rowH - 20.0f) * 0.5f, 3.0f, 20.0f, 1.5f, pal_.accent);
        } else {
            c.fillRoundRect(rx, ry, rw, rowH, 13.0f, alphaOf(pal_.text, en ? (pal_.dark ? 14 : 20) : 8));
            c.strokeRoundRect(rx + 0.5f, ry + 0.5f, rw - 1.0f, rowH - 1.0f, 12.5f, 1.0f,
                              en ? pal_.stroke : alphaOf(pal_.text, 20));
        }
        addHit("set:row:" + std::to_string(i), rx, ry, rw, rowH);

        // Label (control-specific max width is applied below).
        float rightReserve = 84.0f;
        float swatchW = 0.0f;
        if (row.kind == SettingRow::Choice) {
            rightReserve = 200.0f;
            swatchW = (section == 0 && i <= 2) ? 44.0f : 0.0f;
        } else if (row.kind == SettingRow::Action || row.kind == SettingRow::Danger) {
            TextStyle m;
            m.weight = FontWeight::SemiBold;
            m.size = 13.5f;
            rightReserve = std::clamp(text_.width(m, row.value) + 36.0f, 96.0f, 240.0f) + 16.0f;
        } else if (row.kind == SettingRow::Info) {
            rightReserve = std::min(430.0f, rw * 0.50f) + 20.0f;
        }
        TextStyle ls;
        ls.weight = focused ? FontWeight::SemiBold : FontWeight::Medium;
        ls.size = 14.5f;
        ls.color = en ? pal_.text : pal_.textFaint;
        float labelMaxW = rw - 40.0f - rightReserve - swatchW;
        labelMaxW = std::max(80.0f, labelMaxW);
        text_.drawEllipsized(c, rx + 22.0f, ry + (rowH - text_.lineHeight(ls.weight, ls.size)) * 0.5f, labelMaxW, ls,
                             row.label);

        switch (row.kind) {
        case SettingRow::Choice: {
            if (section == 0 && i <= 2) {
                float swX = rr - 200.0f - 24.0f;
                if (i == 0) {
                    ui::roundVGrad(c, swX - 12.0f, cy - 12.0f, 24.0f, 24.0f, 12.0f, pal_.accent, pal_.accent2);
                    c.strokeRoundRect(swX - 11.5f, cy - 11.5f, 23.0f, 23.0f, 11.5f, 1.0f, rgba255(255, 255, 255, 90));
                } else if (i == 1) {
                    if (pal_.chrome == ThemeChrome::Win98) {
                        // Classic solid colour square (no round "gradient" chip in Win98).
                        c.fillRoundRect(swX - 11.0f, cy - 11.0f, 22.0f, 22.0f, 4.0f,
                                        en ? pal_.accent : pal_.textFaint);
                        c.strokeRoundRect(swX - 11.0f, cy - 11.0f, 22.0f, 22.0f, 4.0f, 1.0f,
                                          rgba255(255, 255, 255, 160));
                    } else {
                        c.fillCircle(swX, cy, 12.0f, en ? pal_.accent : pal_.textFaint);
                        c.strokeCircle(swX, cy, 12.0f, 1.0f, rgba255(255, 255, 255, 110));
                    }
                } else {
                    drawWallpaperPreview(c, deskWp, swX - 20.0f, cy - 12.0f, 40.0f, 24.0f, 7.0f, en ? 1.0f : 0.5f);
                    c.strokeRoundRect(swX - 19.5f, cy - 11.5f, 39.0f, 23.0f, 7.0f, 1.0f, rgba255(255, 255, 255, 90));
                }
            }
            const float decCx = rr - 164.0f, incCx = rr - 16.0f;
            const float btnA = focused && en ? 1.0f : 0.65f;
            RGBA btnFill{255, 255, 255, static_cast<uint8_t>(focused ? 36 : 20)};
            RGBA btnStroke{255, 255, 255, static_cast<uint8_t>(62 * btnA)};
            RGBA chev = en ? (focused ? pal_.text : pal_.textDim) : pal_.textFaint;
            for (int side = 0; side < 2; ++side) {
                float bx = side == 0 ? decCx : incCx;
                c.fillCircle(bx, cy, 14.0f, btnFill);
                c.strokeCircle(bx, cy, 14.0f, 1.0f, btnStroke);
                drawIcon(c, side == 0 ? Icon::ChevronLeft : Icon::ChevronRight, bx, cy, 12.0f, chev);
                addHit(std::string(side == 0 ? "set:dec:" : "set:inc:") + std::to_string(i), bx - 16.0f, cy - 16.0f,
                       32.0f, 32.0f);
            }
            TextStyle vs;
            vs.weight = FontWeight::Medium;
            vs.size = 14.5f;
            vs.color = en ? pal_.text : pal_.textFaint;
            std::string val = text_.ellipsize(110.0f, vs, row.value);
            textVC(c, (decCx + incCx) * 0.5f, ry, rowH, vs, val);
            break;
        }
        case SettingRow::Toggle: {
            const bool on = (row.value == "Вкл" || row.value == "On" || row.value == "Да" || row.value == "Enabled");
            const float tw = 50.0f, th = 26.0f, tx = rr - tw, ty = cy - th * 0.5f;
            if (on) {
                c.softShadow(tx, ty + 2.0f, tw, th, 13.0f, 8.0f, 1.0f, alphaOf(pal_.accent, 80));
                ui::roundVGrad(c, tx, ty, tw, th, 13.0f, pal_.accent, pal_.accent2);
                c.strokeRoundRect(tx + 0.5f, ty + 0.5f, tw - 1.0f, th - 1.0f, 12.5f, 1.0f, rgba255(255, 255, 255, 84));
                c.fillCircle(tx + tw - 13.0f, cy, 9.0f, rgb(248, 250, 255));
            } else {
                c.fillRoundRect(tx, ty, tw, th, 13.0f, alphaOf(pal_.text, en ? 26 : 14));
                c.strokeRoundRect(tx + 0.5f, ty + 0.5f, tw - 1.0f, th - 1.0f, 12.5f, 1.0f, alphaOf(pal_.text, en ? 60 : 30));
                c.fillCircle(tx + 13.0f, cy, 9.0f, en ? rgb(232, 236, 246) : pal_.textFaint);
            }
            if (focused && en) c.strokeRoundRect(tx - 4.0f, ty - 4.0f, tw + 8.0f, th + 8.0f, 17.0f, 1.6f, alphaOf(pal_.accent, 190));
            addHit("set:toggle:" + std::to_string(i), tx - 6.0f, ty - 8.0f, tw + 12.0f, th + 16.0f);
            break;
        }
        case SettingRow::Action:
        case SettingRow::Danger: {
            const bool danger = row.kind == SettingRow::Danger;
            TextStyle m;
            m.weight = FontWeight::SemiBold;
            m.size = 13.0f;
            float tw = text_.width(m, row.value);
            float pw = std::clamp(tw + 32.0f, 92.0f, 240.0f);
            float ph = 30.0f, px = rr - pw, py = cy - ph * 0.5f;
            RGBA fill, stroke, ink;
            if (danger) {
                RGBA red = pal_.danger;
                fill = RGBA{red.r, red.g, red.b, static_cast<uint8_t>(en ? 40 : 14)};
                stroke = RGBA{red.r, red.g, red.b, static_cast<uint8_t>(en ? (focused ? 220 : 120) : 36)};
                ink = en ? mixc(red, rgb(255, 255, 255), 0.32f) : pal_.textFaint;
                if (focused && en) c.softShadow(px, py, pw, ph, 15.0f, 10.0f, 1.0f, alphaMul(red, 0.42f));
            } else {
                fill = rgba255(255, 255, 255, en ? (focused ? 38 : 22) : 10);
                stroke = en ? (focused ? alphaOf(pal_.accent, 220) : rgba255(255, 255, 255, 56)) : rgba255(255, 255, 255, 20);
                ink = en ? pal_.text : pal_.textFaint;
                if (focused && en) c.softShadow(px, py, pw, ph, 15.0f, 10.0f, 1.0f, alphaOf(pal_.accent, 72));
            }
            c.fillRoundRect(px, py, pw, ph, 15.0f, fill);
            c.strokeRoundRect(px + 0.5f, py + 0.5f, pw - 1.0f, ph - 1.0f, 14.5f, focused && en ? 1.8f : 1.0f, stroke);
            m.color = ink;
            textVC(c, px + pw * 0.5f, py, ph, m, text_.ellipsize(pw - 18.0f, m, row.value));
            addHit("set:activate:" + std::to_string(i), px, py, pw, ph);
            break;
        }
        case SettingRow::Info:
        default: {
            float valMaxW = std::min(430.0f, rw * 0.50f);
            TextStyle vs;
            vs.weight = FontWeight::Medium;
            vs.size = 13.5f;
            vs.color = en ? pal_.textDim : pal_.textFaint;
            std::string val = text_.ellipsize(valMaxW, vs, row.value);
            float lh = text_.lineHeight(vs.weight, vs.size);
            text_.drawRight(c, rr, ry + (rowH - lh) * 0.5f, vs, val);
            break;
        }
        }
    }

    // Focused row description with a small preview for Appearance rows.
    const int fi = std::clamp(settingsRow_, 0, n - 1);
    const SettingRow &fr = rows[static_cast<size_t>(fi)];
    const float descY = y + 362.0f;
    const float descH = 42.0f;
    c.fillRoundRect(rx, descY, rw, descH, 13.0f, alphaOf(pal_.text, pal_.dark ? 12 : 18));
    c.strokeRoundRect(rx + 0.5f, descY + 0.5f, rw - 1.0f, descH - 1.0f, 12.5f, 1.0f, pal_.stroke);
    float tx = rx + 14.0f;
    float tw = rw - 28.0f;
    if (section == 0 && fi <= 2) {
        const float mx = rx + 10.0f, my = descY + 5.0f, mw = 52.0f, mh = 32.0f;
        if (fi == 0) {
            ui::roundVGrad(c, mx, my, mw, mh, 9.0f, pal_.accent, pal_.accent2);
            c.strokeRoundRect(mx + 0.5f, my + 0.5f, mw - 1.0f, mh - 1.0f, 8.5f, 1.0f, alphaOf(rgb(255, 255, 255), 80));
            c.fillCircle(mx + mw * 0.5f, my + mh * 0.5f, 5.0f, alphaOf(pal_.onAccent, 150));
        } else if (fi == 1) {
            c.fillRoundRect(mx, my, mw, mh, 9.0f, alphaOf(pal_.text, 16));
            c.fillCircle(mx + mw * 0.5f, my + mh * 0.5f, 9.0f, pal_.accent);
            c.strokeCircle(mx + mw * 0.5f, my + mh * 0.5f, 9.0f, 1.0f, rgba255(255, 255, 255, 100));
        } else {
            drawWallpaperPreview(c, deskWp, mx, my, mw, mh, 9.0f, 1.0f);
            c.strokeRoundRect(mx + 0.5f, my + 0.5f, mw - 1.0f, mh - 1.0f, 8.5f, 1.0f, rgba255(255, 255, 255, 90));
        }
        tx = rx + 74.0f;
        tw = rw - 90.0f;
    }
    TextStyle dts{FontWeight::Regular, 12.2f, pal_.textDim};
    const auto lines = text_.wrap(tw, dts, fr.description.empty() ? std::string(tr("Описание недоступно.", "No description.")) : fr.description, 2);
    float ly = descY + (lines.size() == 1 ? 12.0f : 4.0f);
    for (const std::string &line : lines) {
        textVL(c, tx, ly, 16.0f, dts, line);
        ly += 16.0f;
    }
}

void App::drawAppearanceSection(Canvas &c, float x, float y, float w, float h) {
    (void)h;
    drawSettingRows(c, x, y, w, 0);
}

void App::drawDesktopsSection(Canvas &c, float x, float y, float w, float h) {
    (void)h;
    drawSettingRows(c, x, y, w, 1);
}

void App::drawSystemSection(Canvas &c, float x, float y, float w, float h) {
    (void)h;
    drawSettingRows(c, x, y, w, 2);
}

void App::drawAboutSection(Canvas &c, float x, float y, float w, float h) {
    (void)h;
    drawSettingRows(c, x, y, w, 4);
}

// ---------------------------------------------------------------------------
// Controls guide
// ---------------------------------------------------------------------------

void App::drawControlsSection(Canvas &c, float x, float y, float w, float h) {
    (void)h;
    const auto cards = guideCards();
    const float gap = 14.0f;
    const float cardW = (w - gap) * 0.5f;
    const float cardH = 193.0f;

    for (int i = 0; i < static_cast<int>(cards.size()); ++i) {
        const GuideCard &g = cards[static_cast<size_t>(i)];
        const float cx = x + static_cast<float>(i % 2) * (cardW + gap);
        const float cy = y + static_cast<float>(i / 2) * (cardH + gap);
        c.fillRoundRect(cx, cy, cardW, cardH, 16.0f, rgba255(255, 255, 255, 12));
        c.strokeRoundRect(cx + 0.5f, cy + 0.5f, cardW - 1.0f, cardH - 1.0f, 15.5f, 1.0f, rgba255(255, 255, 255, 30));

        // Header.
        c.fillCircle(cx + 30.0f, cy + 27.0f, 16.0f, alphaOf(pal_.accent, 42));
        c.strokeCircle(cx + 30.0f, cy + 27.0f, 16.0f, 1.0f, alphaOf(pal_.accent, 110));
        drawIcon(c, g.icon, cx + 30.0f, cy + 27.0f, 17.0f, pal_.accent);
        TextStyle tts;
        tts.weight = FontWeight::SemiBold;
        tts.size = 15.5f;
        tts.color = pal_.text;
        textVL(c, cx + 54.0f, cy + 12.0f, 30.0f, tts, ru() ? g.titleRu : g.titleEn);
        c.fillRect(cx + 14.0f, cy + 50.0f, cardW - 28.0f, 1.0f, rgba255(255, 255, 255, 22));

        // Entries.
        const float keyCol = 48.0f;
        const float rowH = 16.6f;
        float ey = cy + 58.0f;
        TextStyle ks;
        ks.weight = FontWeight::Bold;
        ks.size = 10.0f;
        TextStyle ds;
        ds.weight = FontWeight::Regular;
        ds.size = 12.5f;
        ds.color = pal_.textDim;
        for (const GuideEntry &e : g.entries) {
            const std::string key = e.key;
            float kw = std::clamp(text_.width(ks, key) + 14.0f, 26.0f, keyCol - 4.0f);
            RGBA bg = rgba255(255, 255, 255, 30);
            RGBA ink = rgba255(255, 255, 255, 226);
            if (key == "A") {
                bg = alphaOf(pal_.accent, 235);
                ink = pal_.onAccent;
            } else if (key == "B") {
                bg = rgba255(255, 122, 138, 235);
                ink = rgba255(38, 8, 14, 255);
            }
            c.fillRoundRect(cx + 14.0f, ey, kw, 16.0f, 5.0f, bg);
            c.strokeRoundRect(cx + 14.5f, ey + 0.5f, kw - 1.0f, 15.0f, 4.5f, 1.0f, rgba255(255, 255, 255, 62));
            ks.color = ink;
            textVC(c, cx + 14.0f + kw * 0.5f, ey, 16.0f, ks, key);
            float dlh = text_.lineHeight(ds.weight, ds.size);
            text_.drawEllipsized(c, cx + 14.0f + keyCol + 4.0f, ey + (16.0f - dlh) * 0.5f, cardW - 14.0f - keyCol - 4.0f - 12.0f,
                                 ds, ru() ? e.ru : e.en);
            ey += rowH;
        }
    }
}

// ---------------------------------------------------------------------------
// Screen
// ---------------------------------------------------------------------------

void App::renderSettings(Canvas &c) {
    drawSettingsSidebar(c, 65.0f, 96.0f, 270.0f, 524.0f);

    const float px = 351.0f, py = 96.0f, pw = 864.0f, ph = 524.0f;
    drawGlass(c, px, py, pw, ph, 24.0f, false, true);

    const int sec = std::clamp(settingsSection_, 0, kSectionCount - 1);

    // Header.
    const float ix = px + 28.0f, iy = py + 22.0f;
    c.softShadow(ix, iy + 3.0f, 46.0f, 46.0f, 14.0f, 10.0f, 1.0f, alphaOf(pal_.accent, 80));
    ui::roundVGrad(c, ix, iy, 46.0f, 46.0f, 14.0f, pal_.accent, pal_.accent2);
    c.strokeRoundRect(ix + 0.5f, iy + 0.5f, 45.0f, 45.0f, 13.5f, 1.0f, rgba255(255, 255, 255, 82));
    drawIcon(c, sectionIcon(sec), ix + 23.0f, iy + 23.0f, 22.0f, pal_.onAccent);
    TextStyle ts;
    ts.weight = FontWeight::SemiBold;
    ts.size = 23.0f;
    ts.color = pal_.text;
    textVL(c, ix + 60.0f, iy - 1.0f, 28.0f, ts, ru() ? sectionRu(sec) : sectionEn(sec));
    TextStyle ss;
    ss.weight = FontWeight::Regular;
    ss.size = 13.0f;
    ss.color = pal_.textDim;
    textVL(c, ix + 61.0f, iy + 24.0f, 20.0f, ss, ru() ? sectionSubRu(sec) : sectionSubEn(sec));

    c.fillRect(px + 28.0f, py + 86.0f, pw - 56.0f, 1.0f, rgba255(255, 255, 255, 26));

    // Content.
    const float cx = px + 28.0f, cy = py + 100.0f, cw = pw - 56.0f, ch = ph - 100.0f - 22.0f;
    switch (sec) {
    case 0: drawAppearanceSection(c, cx, cy, cw, ch); break;
    case 1: drawDesktopsSection(c, cx, cy, cw, ch); break;
    case 2: drawSystemSection(c, cx, cy, cw, ch); break;
    case 3: drawControlsSection(c, cx, cy, cw, ch); break;
    default: drawAboutSection(c, cx, cy, cw, ch); break;
    }

    // Hints.
    std::vector<HintItem> left, right;
    if (sec != 3) {
        left.push_back({"↑↓", tr("Строка", "Row")});
        left.push_back({"←→", tr("Значение", "Value")});
        left.push_back({"A", tr("Изменить", "Change")});
    }
    right.push_back({"L/R", tr("Раздел", "Section")});
    right.push_back({"B", tr("Назад", "Back")});
    drawHints(c, left, right);
}
