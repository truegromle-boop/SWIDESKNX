#include "app.h"
#include "icons.h"
#include "theme.h"
#include "ui_draw.h"
#include "version.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace {

constexpr int kSectionCount = 6;

const char *sectionRu(int s) {
    switch (s) {
    case 0: return "Оформление";
    case 1: return "Рабочее пространство";
    case 2: return "Система";
    case 3: return "Управление";
    case 4: return "О программе";
    case 5: return "Функции Switch";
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
    case 5: return "Switch functions";
    default: return "";
    }
}

Icon sectionIcon(int s) {
    switch (s) {
    case 0: return Icon::Sparkles;
    case 1: return Icon::Layers;
    case 2: return Icon::Settings;
    case 3: return Icon::Gamepad;
    case 5: return Icon::Home;
    default: return Icon::Info;
    }
}

const char *sectionSubRu(int s) {
    switch (s) {
    case 0: return "Тема, акцент, обои, язык и доступность";
    case 1: return "Столы, сетка и поведение интерфейса";
    case 2: return "Консоль, диагностика и восстановление";
    case 3: return "Кнопки и жесты";
    case 5: return "Wi-Fi/DNS, обновление, HOME-меню, Album, контроллеры, Mii и профиль";
    default: return "Версия и обслуживание";
    }
}

const char *sectionSubEn(int s) {
    switch (s) {
    case 0: return "Theme, accent, wallpaper, language and accessibility";
    case 1: return "Desktops, grid and interface behaviour";
    case 2: return "Console, lock screen, diagnostics and recovery";
    case 3: return "Buttons and gestures";
    case 5: return "Wi-Fi/DNS, update, HOME menu, Album, controllers, Mii and profile";
    default: return "Version and maintenance";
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
                      {"X", "Действия с плиткой (меню)", "Tile actions (menu)"},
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
    drawGlass(c, x, y, w, h, 22.0f, false, true);
    drawTrafficLights(c, x + 26.0f, y + 28.0f);
    const int sec = std::clamp(settingsSection_, 0, kSectionCount - 1);

    TextStyle cap;
    cap.weight = FontWeight::SemiBold;
    cap.size = 10.8f;
    cap.color = pal_.textFaint;
    textVL(c, x + (pal_.chrome == ThemeChrome::MacOS ? 84.0f : 24.0f), y + 19.0f, 18.0f, cap,
           tr("РАЗДЕЛЫ", "SECTIONS"));

    for (int i = 0; i < kSectionCount; ++i) {
        const RectF item = ui_layout::setSidebarItemRect(i);
        const bool active = (i == sec);
        const float cy = item.cy();
        if (active) {
            if (!gUiStyle.noShadows)
                c.softShadow(item.x, item.y + 2.0f, item.w, item.h, 14.0f, 10.0f, 1.5f, alphaOf(pal_.accent, 64));
            ui::roundVGrad(c, item.x, item.y, item.w, item.h, 14.0f, pal_.accent, pal_.accent2);
            c.strokeRoundRect(item.x + 0.5f, item.y + 0.5f, item.w - 1.0f, item.h - 1.0f, 13.5f, 1.0f,
                              rgba255(255, 255, 255, 72));
            drawIcon(c, sectionIcon(i), item.x + 25.0f, cy, 18.0f, pal_.onAccent);
            TextStyle ts;
            ts.weight = FontWeight::SemiBold;
            ts.size = 14.6f;
            ts.color = pal_.onAccent;
            text_.drawEllipsized(c, item.x + 46.0f, item.y + (item.h - text_.lineHeight(ts.weight, ts.size)) * 0.5f,
                                 item.w - 56.0f, ts, ru() ? sectionRu(i) : sectionEn(i));
        } else {
            c.fillRoundRect(item.x, item.y, item.w, item.h, 14.0f, alphaOf(pal_.text, pal_.dark ? 12 : 14));
            c.strokeRoundRect(item.x + 0.5f, item.y + 0.5f, item.w - 1.0f, item.h - 1.0f, 13.5f, 1.0f,
                              alphaOf(pal_.text, 26));
            drawIcon(c, sectionIcon(i), item.x + 25.0f, cy, 17.5f, pal_.textDim);
            TextStyle ts;
            ts.weight = FontWeight::Medium;
            ts.size = 14.2f;
            ts.color = pal_.text;
            text_.drawEllipsized(c, item.x + 46.0f, item.y + (item.h - text_.lineHeight(ts.weight, ts.size)) * 0.5f,
                                 item.w - 56.0f, ts, ru() ? sectionRu(i) : sectionEn(i));
        }
        addHit("set:section:" + std::to_string(i), item.x, item.y, item.w, item.h);
    }

    // Footer: version/build + automatic save note.
    const float footY = y + h - 68.0f;
    c.fillRect(x + 20.0f, footY, w - 40.0f, 1.0f, alphaOf(pal_.text, 22));
    TextStyle vs;
    vs.weight = FontWeight::SemiBold;
    vs.size = 12.2f;
    vs.color = pal_.textDim;
    textVL(c, x + 22.0f, footY + 8.0f, 18.0f, vs, std::string("DeskNX ") + DESKNX_VERSION + " · " + DESKNX_BUILD_ID);
    TextStyle ns;
    ns.weight = FontWeight::Regular;
    ns.size = 11.2f;
    ns.color = pal_.textFaint;
    auto note = text_.wrap(w - 44.0f, ns, tr("Изменения сохраняются автоматически", "Changes are saved automatically"), 2);
    float ny = footY + 28.0f;
    for (const auto &l : note) {
        text_.draw(c, x + 22.0f, ny, ns, l);
        ny += 14.0f;
    }
}

// ---------------------------------------------------------------------------
// Setting rows (appearance, desktops, system, about)
// ---------------------------------------------------------------------------

void App::drawSettingRows(Canvas &c, float x, float y, float w, int section, float descY) {
    auto rows = settingRows(section);
    const int n = static_cast<int>(rows.size());
    if (n <= 0) return;

    const float rx = x, rw = w, rowH = ui_layout::kSetRowH, gap = ui_layout::kSetRowGap, step = ui_layout::kSetRowStep;
    const float rr = rx + rw - 16.0f;
    const int visibleRows = ui_layout::kSetVisibleRows;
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
            c.fillRoundRect(rx, ry, rw, rowH, 11.0f, alphaOf(pal_.accent, static_cast<uint8_t>(std::clamp(28.0f * fp, 0.0f, 255.0f))));
            c.strokeRoundRect(rx + 0.5f, ry + 0.5f, rw - 1.0f, rowH - 1.0f, 10.5f, 1.8f, alphaOf(pal_.accent, 200));
            c.fillRoundRect(rx + 8.0f, ry + (rowH - 18.0f) * 0.5f, 3.0f, 18.0f, 1.5f, pal_.accent);
        } else {
            c.fillRoundRect(rx, ry, rw, rowH, 11.0f, alphaOf(pal_.text, en ? (pal_.dark ? 12 : 18) : 7));
            c.strokeRoundRect(rx + 0.5f, ry + 0.5f, rw - 1.0f, rowH - 1.0f, 10.5f, 1.0f,
                              en ? alphaOf(pal_.text, 34) : alphaOf(pal_.text, 18));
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
        ls.size = 14.0f;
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
                c.fillCircle(bx, cy, 13.0f, btnFill);
                c.strokeCircle(bx, cy, 13.0f, 1.0f, btnStroke);
                drawIcon(c, side == 0 ? Icon::ChevronLeft : Icon::ChevronRight, bx, cy, 11.5f, chev);
                addHit(std::string(side == 0 ? "set:dec:" : "set:inc:") + std::to_string(i), bx - 16.0f, cy - 16.0f,
                       32.0f, 32.0f);
            }
            TextStyle vs;
            vs.weight = FontWeight::Medium;
            vs.size = 13.2f;
            vs.color = en ? pal_.text : pal_.textFaint;
            std::string val = text_.ellipsize(110.0f, vs, row.value);
            textVC(c, (decCx + incCx) * 0.5f, ry, rowH, vs, val);
            break;
        }
        case SettingRow::Toggle: {
            const bool on = (row.value == "Вкл" || row.value == "On" || row.value == "Да" || row.value == "Enabled");
            const float tw = 46.0f, th = 24.0f, tx = rr - tw, ty = cy - th * 0.5f;
            if (on) {
                c.softShadow(tx, ty + 2.0f, tw, th, 12.0f, 8.0f, 1.0f, alphaOf(pal_.accent, 70));
                ui::roundVGrad(c, tx, ty, tw, th, 12.0f, pal_.accent, pal_.accent2);
                c.strokeRoundRect(tx + 0.5f, ty + 0.5f, tw - 1.0f, th - 1.0f, 11.5f, 1.0f, rgba255(255, 255, 255, 78));
                c.fillCircle(tx + tw - 12.0f, cy, 8.2f, rgb(248, 250, 255));
            } else {
                c.fillRoundRect(tx, ty, tw, th, 12.0f, alphaOf(pal_.text, en ? 26 : 14));
                c.strokeRoundRect(tx + 0.5f, ty + 0.5f, tw - 1.0f, th - 1.0f, 11.5f, 1.0f, alphaOf(pal_.text, en ? 60 : 30));
                c.fillCircle(tx + 12.0f, cy, 8.2f, en ? rgb(232, 236, 246) : pal_.textFaint);
            }
            if (focused && en) c.strokeRoundRect(tx - 4.0f, ty - 4.0f, tw + 8.0f, th + 8.0f, 16.0f, 1.6f, alphaOf(pal_.accent, 190));
            addHit("set:toggle:" + std::to_string(i), tx - 6.0f, ty - 8.0f, tw + 12.0f, th + 16.0f);
            break;
        }
        case SettingRow::Action:
        case SettingRow::Danger: {
            const bool danger = row.kind == SettingRow::Danger;
            TextStyle m;
            m.weight = FontWeight::SemiBold;
            m.size = 12.6f;
            float tw = text_.width(m, row.value);
            float pw = std::clamp(tw + 28.0f, 88.0f, 240.0f);
            float ph = 28.0f, px = rr - pw, py = cy - ph * 0.5f;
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
            float valMaxW = std::min(430.0f, rw * 0.52f);
            TextStyle vs;
            vs.weight = row.warn ? FontWeight::SemiBold : FontWeight::Medium;
            vs.size = 13.2f;
            vs.color = row.warn ? pal_.warning : (en ? pal_.textDim : pal_.textFaint);
            std::string val = text_.ellipsize(valMaxW, vs, row.value);
            float lh = text_.lineHeight(vs.weight, vs.size);
            text_.drawRight(c, rr, ry + (rowH - lh) * 0.5f, vs, val);
            break;
        }
        }
    }

    // Scrollbar indicator when the section has more rows than fit at once.
    if (n > visibleRows) {
        const float trackX = rx + rw - 7.0f;
        const float trackY = y;
        const float trackH = static_cast<float>(visibleRows) * step - gap;
        c.fillRoundRect(trackX, trackY, 3.0f, trackH, 1.5f, alphaOf(pal_.text, 26));
        const float thumbH = std::max(18.0f, trackH * static_cast<float>(visibleRows) / static_cast<float>(n));
        const int maxTop = std::max(1, n - visibleRows);
        const float thumbY = trackY + (trackH - thumbH) * (static_cast<float>(std::clamp(settingsTopRow_, 0, maxTop)) /
                                                           static_cast<float>(maxTop));
        c.fillRoundRect(trackX, thumbY, 3.0f, thumbH, 1.5f, alphaOf(pal_.accent, 200));
    }

    // Description of the focused row, wrapped to two compact lines at the
    // bottom of the panel (previously descriptions were visible only in Quick
    // Settings, leaving Settings rows without explanations).
    if (descY > 0.0f && settingsRow_ >= 0 && settingsRow_ < n) {
        const std::string &desc = rows[static_cast<size_t>(settingsRow_)].description;
        if (!desc.empty()) {
            TextStyle ds{FontWeight::Regular, 11.6f, pal_.textDim};
            const auto lines = text_.wrap(w - 6.0f, ds, desc, 2);
            float ly = descY + (lines.size() == 1 ? 8.0f : 0.0f);
            for (const std::string &line : lines) {
                textVL(c, rx + 2.0f, ly, 16.0f, ds, line);
                ly += 16.0f;
            }
        }
    }
}

void App::drawAppearanceSection(Canvas &c, float x, float y, float w, float h) {
    drawSettingRows(c, x, y, w, 0, y + h - 42.0f);
}

void App::drawDesktopsSection(Canvas &c, float x, float y, float w, float h) {
    drawSettingRows(c, x, y, w, 1, y + h - 42.0f);
}

void App::drawSystemSection(Canvas &c, float x, float y, float w, float h) {
    drawSettingRows(c, x, y, w, 2, y + h - 42.0f);
}

void App::drawAboutSection(Canvas &c, float x, float y, float w, float h) {
    drawSettingRows(c, x, y, w, 4, y + h - 42.0f);
}

void App::drawSwitchSection(Canvas &c, float x, float y, float w, float h) {
    // Read-only explanation card: on retail Switch 1 Wi-Fi/DNS live in the
    // stock System Settings (inside qlaunch), not in a separate applet.
    const float cardH = 72.0f;
    c.fillRoundRect(x, y, w, cardH, 14.0f, alphaOf(pal_.accent, pal_.dark ? 20 : 16));
    c.strokeRoundRect(x + 0.5f, y + 0.5f, w - 1.0f, cardH - 1.0f, 13.5f, 1.0f, alphaOf(pal_.accent, 90));
    c.fillCircle(x + 34.0f, y + 36.0f, 16.0f, alphaOf(pal_.accent, 42));
    c.strokeCircle(x + 34.0f, y + 36.0f, 16.0f, 1.0f, alphaOf(pal_.accent, 110));
    drawIcon(c, Icon::Wifi, x + 34.0f, y + 36.0f, 18.0f, pal_.accent);
    TextStyle title{FontWeight::SemiBold, 13.8f, pal_.text};
    textVL(c, x + 62.0f, y + 8.0f, 22.0f, title,
           text_.ellipsize(w - 86.0f, title,
                           tr("Wi-Fi и DNS меняются в системных настройках Switch",
                              "Wi-Fi and DNS are changed in Switch system settings")));
    TextStyle body{FontWeight::Regular, 11.3f, pal_.textDim};
    const auto lines = text_.wrap(
        w - 86.0f, body,
        tr("DeskNX не меняет DNS и Wi-Fi напрямую. Системные настройки → «Интернет» → «Настройки подключения» → "
           "сеть → «Настройки DNS». В HOME-меню DeskNX сначала предложит вернуться в системный лаунчер.",
           "DeskNX does not change DNS or Wi-Fi directly. System Settings → Internet → Internet Settings → "
           "your network → DNS Settings. In HOME-menu mode DeskNX first offers to return to the stock launcher."),
        2);
    float ly = y + 32.0f;
    for (const std::string &line : lines) {
        textVL(c, x + 62.0f, ly, 15.0f, body, line);
        ly += 15.0f;
    }
    drawSettingRows(c, x, y + 82.0f, w, 5, y + h - 42.0f);
}

// ---------------------------------------------------------------------------
// Controls guide
// ---------------------------------------------------------------------------

void App::drawControlsSection(Canvas &c, float x, float y, float w, float h) {
    (void)h;
    const auto cards = guideCards();
    const float gap = 12.0f;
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
    const RectF side = ui_layout::setSidebarRect();
    const RectF main = ui_layout::setMainRect();
    drawSettingsSidebar(c, side.x, side.y, side.w, side.h);
    drawGlass(c, main.x, main.y, main.w, main.h, 22.0f, false, true);

    const int sec = std::clamp(settingsSection_, 0, kSectionCount - 1);

    // Compact section header.
    const float ix = main.x + 22.0f, iy = main.y + 15.0f;
    if (!gUiStyle.noShadows)
        c.softShadow(ix, iy + 2.0f, 40.0f, 40.0f, 12.0f, 8.0f, 1.0f, alphaOf(pal_.accent, 64));
    ui::roundVGrad(c, ix, iy, 40.0f, 40.0f, 12.0f, pal_.accent, pal_.accent2);
    c.strokeRoundRect(ix + 0.5f, iy + 0.5f, 39.0f, 39.0f, 11.5f, 1.0f, rgba255(255, 255, 255, 76));
    drawIcon(c, sectionIcon(sec), ix + 20.0f, iy + 20.0f, 19.5f, pal_.onAccent);
    TextStyle ts;
    ts.weight = FontWeight::SemiBold;
    ts.size = 21.0f;
    ts.color = pal_.text;
    textVL(c, ix + 52.0f, iy - 2.0f, 26.0f, ts, ru() ? sectionRu(sec) : sectionEn(sec));
    TextStyle ss;
    ss.weight = FontWeight::Regular;
    ss.size = 12.4f;
    ss.color = pal_.textDim;
    textVL(c, ix + 53.0f, iy + 21.0f, 18.0f, ss, ru() ? sectionSubRu(sec) : sectionSubEn(sec));

    c.fillRect(main.x + 22.0f, main.y + 66.0f, main.w - 44.0f, 1.0f, alphaOf(pal_.text, 24));

    // Content.
    const RectF content = ui_layout::setRowsArea(main);
    switch (sec) {
    case 0: drawAppearanceSection(c, content.x, content.y, content.w, content.h); break;
    case 1: drawDesktopsSection(c, content.x, content.y, content.w, content.h); break;
    case 2: drawSystemSection(c, content.x, content.y, content.w, content.h); break;
    case 3: drawControlsSection(c, content.x, content.y, content.w, content.h); break;
    case 5: drawSwitchSection(c, content.x, content.y, content.w, content.h); break;
    default: drawAboutSection(c, content.x, content.y, content.w, content.h); break;
    }

    // Hints.
    std::vector<HintItem> left, right;
    if (sec != 3) {
        left.push_back({"↑↓", tr("Строка", "Row")});
        if (sec != 5) left.push_back({"←→", tr("Значение", "Value")});
        left.push_back({"A", sec == 5 ? tr("Открыть", "Open") : tr("Изменить", "Change")});
    }
    right.push_back({"L/R", tr("Раздел", "Section")});
    right.push_back({"B", tr("Назад", "Back")});
    drawHints(c, left, right);
}
