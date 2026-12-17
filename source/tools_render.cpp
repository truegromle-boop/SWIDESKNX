#include "app.h"
#include "icons.h"
#include "ui_draw.h"
#include "version.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {

void modalScrim(Canvas &c, const Palette &pal) {
    RGBA col = pal.dark ? rgba255(4, 7, 16, 178) : rgba255(10, 16, 30, 96);
    if (pal.chrome == ThemeChrome::Win98) col = rgba255(0, 0, 0, 118);
    else if (pal.chrome == ThemeChrome::Socoma) col = rgba255(0, 0, 0, 152);
    c.fillRect(0.0f, 0.0f, App::kW, App::kH, col);
}

void focusCardBackground(Canvas &c, const Palette &pal, float x, float y, float w, float h, float r, bool focused,
                         float phase) {
    if (focused) {
        c.softShadow(x - 1.0f, y + 2.0f, w + 2.0f, h + 2.0f, r, 18.0f, 3.0f,
                     alphaOf(pal.accent, static_cast<uint8_t>(std::clamp(110.0f * phase, 0.0f, 255.0f))));
        c.fillRoundRect(x, y, w, h, r, alphaOf(pal.accent, 30));
        c.strokeRoundRect(x + 0.5f, y + 0.5f, w - 1.0f, h - 1.0f, r - 0.5f, 2.2f, pal.accent);
    } else {
        c.fillRoundRect(x, y, w, h, r, alphaOf(pal.text, pal.dark ? 14 : 26));
        c.strokeRoundRect(x + 0.5f, y + 0.5f, w - 1.0f, h - 1.0f, r - 0.5f, 1.2f, pal.stroke);
    }
}

float stateChip(Canvas &c, TextRenderer &text, const Palette &pal, float right, float cy, const std::string &label,
                bool positive) {
    TextStyle st{FontWeight::Medium, 11.5f, pal.text};
    float tw = text.width(st, label);
    float w = 14.0f + 7.0f + 6.0f + tw + 14.0f;
    float h = 24.0f;
    float x = right - w, y = cy - h * 0.5f;
    c.fillRoundRect(x, y, w, h, 12.0f, positive ? alphaOf(pal.success, 30) : alphaOf(pal.warning, 28));
    c.strokeRoundRect(x + 0.5f, y + 0.5f, w - 1.0f, h - 1.0f, 11.5f, 1.0f,
                      positive ? alphaOf(pal.success, 120) : alphaOf(pal.warning, 120));
    c.fillCircle(x + 11.0f, cy, 3.2f, positive ? pal.success : pal.warning);
    text.draw(c, x + 21.0f, cy - text.lineHeight(st.weight, st.size) * 0.5f, st, label);
    return w;
}

} // namespace

// ---------------------------------------------------------------------------
// Tool menu
// ---------------------------------------------------------------------------

void App::drawOnboardingOverlay(Canvas &c) {
    modalScrim(c, pal_);
    addHit("onboarding:panel", 0.0f, 0.0f, kW, kH);
    const float pw = 760.0f, ph = 374.0f;
    const float px = (kW - pw) * 0.5f, py = (kH - ph) * 0.5f;
    drawGlass(c, px, py, pw, ph, 26.0f, true, true);
    drawTrafficLights(c, px + 34.0f, py + 32.0f);
    addHit("swallow", px, py, pw, ph);

    const float headX = px + (pal_.chrome == ThemeChrome::MacOS ? 96.0f : 30.0f);
    TextStyle ts{FontWeight::SemiBold, 23.0f, pal_.text};
    textVL(c, headX, py + 16.0f, 32.0f, ts, tr("Добро пожаловать в DeskNX", "Welcome to DeskNX"));
    TextStyle sub{FontWeight::Regular, 12.8f, pal_.textDim};
    textVL(c, headX, py + 48.0f, 20.0f, sub,
           tr("Выберите основу — всё можно изменить позже в Настройках.",
              "Pick a starting point — everything can be changed later in Settings."));
    c.fillRect(px + 26.0f, py + 80.0f, pw - 52.0f, 1.0f, alphaOf(pal_.text, 24));

    const float rowX = px + 28.0f, rowW = pw - 56.0f, rowH = 54.0f, gap = 10.0f;
    float ry = py + 94.0f;
    const char *rowActions[3] = {"onboarding:lang", "onboarding:theme", "onboarding:scale"};
    for (int i = 0; i < 3; ++i) {
        const bool focused = (onboardingFocus_ == i);
        if (focused) {
            c.fillRoundRect(rowX, ry, rowW, rowH, 14.0f, alphaOf(pal_.accent, 28));
            c.strokeRoundRect(rowX + 0.5f, ry + 0.5f, rowW - 1.0f, rowH - 1.0f, 13.5f, 1.8f, alphaOf(pal_.accent, 210));
        } else {
            c.fillRoundRect(rowX, ry, rowW, rowH, 14.0f, alphaOf(pal_.text, pal_.dark ? 14 : 16));
            c.strokeRoundRect(rowX + 0.5f, ry + 0.5f, rowW - 1.0f, rowH - 1.0f, 13.5f, 1.0f, alphaOf(pal_.text, 34));
        }
        std::string label, value;
        if (i == 0) {
            label = tr("Язык интерфейса", "Interface language");
            value = config_.language == "ru" ? "Русский" : "English";
        } else if (i == 1) {
            label = tr("Тема", "Theme");
            value = themeName(config_.theme);
        } else {
            label = tr("Масштаб UI", "UI scale");
            value = config_.uiScale == 1 ? tr("Крупный", "Large") : tr("Обычный", "Standard");
        }
        TextStyle ls{FontWeight::SemiBold, 15.0f, pal_.text};
        textVL(c, rowX + 20.0f, ry, rowH, ls, label);
        const float valCenter = rowX + rowW - 150.0f;
        TextStyle vs{FontWeight::Medium, 14.5f, pal_.text};
        textVC(c, valCenter, ry, rowH, vs, text_.ellipsize(184.0f, vs, value));
        drawIcon(c, Icon::ChevronLeft, valCenter - 114.0f, ry + rowH * 0.5f, 12.0f, pal_.textDim);
        drawIcon(c, Icon::ChevronRight, valCenter + 114.0f, ry + rowH * 0.5f, 12.0f, pal_.textDim);
        if (i == 1) {
            // Small accent disc hints at the theme colour.
            c.fillCircle(rowX + rowW - 304.0f, ry + rowH * 0.5f, 8.0f, pal_.accent);
            c.strokeCircle(rowX + rowW - 304.0f, ry + rowH * 0.5f, 8.0f, 1.0f, alphaOf(pal_.text, 90));
        }
        addHit(rowActions[i], rowX, ry, rowW, rowH);
        ry += rowH + gap;
    }

    // Start button + concise controller hint.
    const float by = py + ph - 64.0f, bh = 44.8f, bw = 216.0f, bx = px + pw - 28.0f - bw;
    const bool startFocused = (onboardingFocus_ == 3);
    if (startFocused) {
        ui::roundVGrad(c, bx, by, bw, bh, 22.0f, pal_.accent, pal_.accent2);
        if (pal_.chrome != ThemeChrome::Win98 && pal_.chrome != ThemeChrome::PSP)
            c.strokeRoundRect(bx + 0.5f, by + 0.5f, bw - 1.0f, bh - 1.0f, 21.5f, 1.0f, alphaOf(rgb(255, 255, 255), 82));
    } else {
        c.fillRoundRect(bx, by, bw, bh, 22.0f, alphaOf(pal_.text, pal_.dark ? 16 : 18));
        c.strokeRoundRect(bx + 0.5f, by + 0.5f, bw - 1.0f, bh - 1.0f, 21.5f, 1.0f, alphaOf(pal_.text, 48));
    }
    TextStyle bts{FontWeight::SemiBold, 15.0f, startFocused ? pal_.onAccent : pal_.text};
    textVC(c, bx + bw * 0.5f, by, bh, bts, tr("Начать", "Get started"));
    addHit("onboarding:start", bx, by, bw, bh);
    TextStyle hint{FontWeight::Regular, 12.0f, pal_.textFaint};
    textVL(c, px + 30.0f, by, bh, hint,
           text_.ellipsize(bx - (px + 42.0f), hint, tr("A — выбрать · ←→ — изменить · B — начать", "A select · ←→ change · B start")));
}

void App::drawToolsOverlay(Canvas &c) {
    modalScrim(c, pal_);
    addHit("tools:outside", 0.0f, 0.0f, kW, kH);
    const float pw = 1100.0f, ph = 256.0f;
    const float px = (kW - pw) * 0.5f, py = (kH - ph) * 0.5f;
    drawGlass(c, px, py, pw, ph, 26.0f, true, true);
    drawTrafficLights(c, px + 34.0f, py + 30.0f);
    addHit("tools:panel", px, py, pw, ph);

    const float headX = px + (pal_.chrome == ThemeChrome::MacOS ? 96.0f : 30.0f);
    TextStyle ts{FontWeight::SemiBold, 21.0f, pal_.text};
    textVL(c, headX, py + 12.0f, 30.0f, ts, tr("Инструменты", "Tools"));
    TextStyle sub{FontWeight::Regular, 12.4f, pal_.textDim};
    textVL(c, headX, py + 40.0f, 20.0f, sub,
           tr("Питание, компоновка, виджеты, настройки, диагностика и меню.",
              "Power, arrange, widgets, quick settings, diagnostics and the menu."));
    c.fillRect(px + 26.0f, py + 66.0f, pw - 52.0f, 1.0f, alphaOf(pal_.text, 24));

    struct ToolDef {
        Icon icon;
        const char *titleRu;
        const char *titleEn;
        const char *descRu;
        const char *descEn;
    };
    static const ToolDef defs[6] = {
        {Icon::Warning, "Питание", "Power",
         "Перезагрузка, выключение и выход из DeskNX.", "Reboot, shut down or exit DeskNX."},
        {Icon::Move, "Компоновка", "Arrange",
         "Переместить карточки и изменить их размер.", "Move cards and change their size."},
        {Icon::Sparkles, "Добавить виджеты", "Add Widgets",
         "Разместить часы, батарею и другие виджеты.", "Place clock, battery and other widgets."},
        {Icon::Edit, "Настройки", "Quick Settings",
         "Тема, анимации, Reduced Motion и обои.", "Theme, animations, Reduced Motion and wallpaper."},
        {Icon::Info, "Диагностика", "Diagnostics",
         "Кадры, память, сеть, кэш и состояние компонентов.", "Frames, memory, network, cache and components."},
        {Icon::Home, "Меню и лаунчер", "Menus & launcher",
         "DeskNX вместо hbmenu и HOME-меню: установка и возврат.",
         "Make DeskNX the hbmenu or HOME menu, or restore them."},
    };

    const float contentY = py + 78.0f;
    const float gap = 12.0f;
    const float cw = (pw - 48.0f - gap * 5.0f) / 6.0f;
    const float ch = 128.0f;
    const float fp = focusPhase();
    for (int i = 0; i < 6; ++i) {
        const float cx = px + 24.0f + static_cast<float>(i) * (cw + gap);
        const float cy = contentY;
        const bool focused = (i == toolsFocus_);
        focusCardBackground(c, pal_, cx, cy, cw, ch, 16.0f, focused, fp);
        addHit("tools:card:" + std::to_string(i), cx, cy, cw, ch);

        ui::roundVGrad(c, cx + 14.0f, cy + 12.0f, 34.0f, 34.0f, 10.0f, pal_.accent, pal_.accent2);
        drawIcon(c, defs[i].icon, cx + 31.0f, cy + 29.0f, 18.0f, pal_.onAccent);

        TextStyle tts{FontWeight::SemiBold, 14.2f, pal_.text};
        text_.drawEllipsized(c, cx + 14.0f, cy + 54.0f, cw - 28.0f, tts, ru() ? defs[i].titleRu : defs[i].titleEn);
        TextStyle dts{FontWeight::Regular, 11.8f, pal_.textDim};
        const auto lines = text_.wrap(cw - 28.0f, dts, ru() ? defs[i].descRu : defs[i].descEn, 3);
        float ly = cy + 78.0f;
        for (const std::string &line : lines) {
            if (ly + 14.0f > cy + ch - 6.0f) break;
            textVL(c, cx + 14.0f, ly, 15.0f, dts, line);
            ly += 15.0f;
        }
    }

    const float hy = py + ph - 36.0f;
    float hx = px + 30.0f;
    drawKeyHint(c, hx, hy, "A", tr("Открыть", "Open"));
    hx += keyHintWidth("A", tr("Открыть", "Open")) + 16.0f;
    drawKeyHint(c, hx, hy, "B", tr("Закрыть", "Close"));
    hx += keyHintWidth("B", tr("Закрыть", "Close")) + 16.0f;
    drawKeyHint(c, hx, hy, "←→", tr("Выбор", "Navigate"));
    addHit("tools:close", px + 20.0f, py + ph - 54.0f, 360.0f, 48.0f);
}

// ---------------------------------------------------------------------------
// Quick Settings
// ---------------------------------------------------------------------------

void App::drawQuickSettingsOverlay(Canvas &c) {
    modalScrim(c, pal_);
    addHit("qs:outside", 0.0f, 0.0f, kW, kH);
    const float pw = 780.0f, ph = 572.0f;
    const float px = (kW - pw) * 0.5f, py = (kH - ph) * 0.5f;
    drawGlass(c, px, py, pw, ph, 28.0f, true, true);
    drawTrafficLights(c, px + 34.0f, py + 35.0f);
    addHit("qs:panel", px, py, pw, ph);

    const float headX = px + (pal_.chrome == ThemeChrome::MacOS ? 96.0f : 30.0f);
    TextStyle ts{FontWeight::SemiBold, 23.0f, pal_.text};
    textVL(c, headX, py + 18.0f, 34.0f, ts, tr("Быстрые настройки", "Quick Settings"));
    TextStyle sub{FontWeight::Regular, 13.5f, pal_.textDim};
    textVL(c, headX, py + 52.0f, 22.0f, sub,
           tr("Тема, анимации, обои и переходы — изменения применяются сразу.",
              "Theme, animations, wallpaper and transitions — changes apply immediately."));
    c.fillRect(px + 26.0f, py + 84.0f, pw - 52.0f, 1.0f, pal_.stroke);

    const auto rows = quickSettingRows();
    const float rowH = 46.0f, gap = 6.0f;
    const float listY = py + 96.0f;
    const float rx = px + 28.0f, rw = pw - 56.0f;
    const float fp = focusPhase();
    for (int i = 0; i < static_cast<int>(rows.size()); ++i) {
        const SettingRow &row = rows[static_cast<size_t>(i)];
        const float ry = listY + static_cast<float>(i) * (rowH + gap);
        const float cy = ry + rowH * 0.5f;
        const bool focused = (i == quickSettingsFocus_);
        const bool en = row.enabled;
        if (focused) {
            c.fillRoundRect(rx, ry, rw, rowH, 14.0f, alphaOf(pal_.accent, static_cast<uint8_t>(std::clamp(30.0f * fp, 0.0f, 255.0f))));
            c.strokeRoundRect(rx + 0.5f, ry + 0.5f, rw - 1.0f, rowH - 1.0f, 13.5f, 1.8f, alphaOf(pal_.accent, 205));
            c.fillRoundRect(rx + 8.0f, ry + (rowH - 22.0f) * 0.5f, 3.0f, 22.0f, 1.5f, pal_.accent);
        } else {
            c.fillRoundRect(rx, ry, rw, rowH, 14.0f, alphaOf(pal_.text, en ? 14 : 8));
            c.strokeRoundRect(rx + 0.5f, ry + 0.5f, rw - 1.0f, rowH - 1.0f, 13.5f, 1.0f,
                              en ? pal_.stroke : alphaOf(pal_.text, 16));
        }
        addHit("qs:row:" + std::to_string(i), rx, ry, rw, rowH);

        TextStyle ls{focused ? FontWeight::SemiBold : FontWeight::Medium, 15.0f, en ? pal_.text : pal_.textFaint};
        const float rightReserve = (row.kind == SettingRow::Choice) ? 210.0f : 140.0f;
        text_.drawEllipsized(c, rx + 22.0f, ry + (rowH - text_.lineHeight(ls.weight, ls.size)) * 0.5f,
                             rw - rightReserve - 34.0f, ls, row.label);
        const float rr = rx + rw - 16.0f;
        if (row.kind == SettingRow::Choice) {
            const float decCx = rr - 150.0f, incCx = rr - 18.0f;
            for (int side = 0; side < 2; ++side) {
                const float bx = side == 0 ? decCx : incCx;
                c.fillCircle(bx, cy, 15.0f, rgba255(255, 255, 255, focused ? 34 : 20));
                c.strokeCircle(bx, cy, 15.0f, 1.0f, alphaOf(pal_.text, focused ? 110 : 64));
                drawIcon(c, side == 0 ? Icon::ChevronLeft : Icon::ChevronRight, bx, cy, 12.0f,
                         en ? pal_.text : pal_.textFaint);
                addHit(std::string(side == 0 ? "qs:dec:" : "qs:inc:") + std::to_string(i), bx - 17.0f, cy - 17.0f,
                       34.0f, 34.0f);
            }
            TextStyle vs{FontWeight::Medium, 14.5f, en ? pal_.text : pal_.textFaint};
            textVC(c, (decCx + incCx) * 0.5f, ry, rowH, vs, text_.ellipsize(110.0f, vs, row.value));
        } else if (row.kind == SettingRow::Toggle) {
            const bool on = (row.value == "Вкл" || row.value == "On");
            const float tw = 52.0f, th = 28.0f, tx = rr - tw, ty = cy - th * 0.5f;
            if (on) {
                c.softShadow(tx, ty + 2.0f, tw, th, 14.0f, 8.0f, 1.0f, alphaOf(pal_.accent, 80));
                ui::roundVGrad(c, tx, ty, tw, th, 14.0f, pal_.accent, pal_.accent2);
                c.strokeRoundRect(tx + 0.5f, ty + 0.5f, tw - 1.0f, th - 1.0f, 13.5f, 1.0f, rgba255(255, 255, 255, 84));
                c.fillCircle(tx + tw - 14.0f, cy, 10.0f, rgb(248, 250, 255));
            } else {
                c.fillRoundRect(tx, ty, tw, th, 14.0f, alphaOf(pal_.text, en ? 26 : 14));
                c.strokeRoundRect(tx + 0.5f, ty + 0.5f, tw - 1.0f, th - 1.0f, 13.5f, 1.0f, alphaOf(pal_.text, en ? 64 : 30));
                c.fillCircle(tx + 14.0f, cy, 10.0f, en ? rgb(232, 236, 246) : pal_.textFaint);
            }
            if (focused && en) c.strokeRoundRect(tx - 4.0f, ty - 4.0f, tw + 8.0f, th + 8.0f, 18.0f, 1.6f, alphaOf(pal_.accent, 190));
        } else {
            TextStyle vs{FontWeight::SemiBold, 13.5f, en ? pal_.text : pal_.textFaint};
            float tw = text_.width(vs, row.value);
            float cw = std::clamp(tw + 32.0f, 88.0f, 200.0f);
            float bx = rr - cw, by = cy - 15.0f;
            c.fillRoundRect(bx, by, cw, 30.0f, 15.0f, rgba255(255, 255, 255, focused ? 36 : 20));
            c.strokeRoundRect(bx + 0.5f, by + 0.5f, cw - 1.0f, 29.0f, 14.5f, 1.2f,
                              focused ? alphaOf(pal_.accent, 200) : alphaOf(pal_.text, 60));
            textVC(c, bx + cw * 0.5f, by, 30.0f, vs, text_.ellipsize(cw - 18.0f, vs, row.value));
        }
    }

    // Focused row description box.
    const float descX = px + 28.0f, descY = py + 424.0f, descW = pw - 56.0f, descH = 62.0f;
    c.fillRoundRect(descX, descY, descW, descH, 14.0f, alphaOf(pal_.text, pal_.dark ? 12 : 18));
    c.strokeRoundRect(descX + 0.5f, descY + 0.5f, descW - 1.0f, descH - 1.0f, 13.5f, 1.0f, pal_.stroke);
    const int fi = std::clamp(quickSettingsFocus_, 0, static_cast<int>(rows.size()) - 1);
    TextStyle dts{FontWeight::Regular, 12.5f, pal_.textDim};
    const auto lines = text_.wrap(descW - 32.0f, dts, rows[static_cast<size_t>(fi)].description, 3);
    float ly = descY + (lines.size() == 1 ? 22.0f : (lines.size() == 2 ? 13.0f : 5.0f));
    for (const std::string &line : lines) {
        textVL(c, descX + 16.0f, ly, 17.0f, dts, line);
        ly += 17.0f;
    }
    TextStyle note{FontWeight::Regular, 11.2f, pal_.textFaint};
    text_.drawEllipsized(c, px + 30.0f, py + 497.0f, pw - 60.0f, note,
                         tr("Системные переключатели (Wi-Fi/Bluetooth) недоступны приложению и управляются в настройках консоли.",
                            "System switches (Wi-Fi/Bluetooth) are not available to apps; use the console System Settings."));

    float hx = px + 30.0f;
    const float hy = py + ph - 46.0f;
    drawKeyHint(c, hx, hy, "A", tr("Изменить", "Change"));
    hx += keyHintWidth("A", tr("Изменить", "Change")) + 16.0f;
    drawKeyHint(c, hx, hy, "←→", tr("Значение", "Value"));
    hx += keyHintWidth("←→", tr("Значение", "Value")) + 16.0f;
    drawKeyHint(c, hx, hy, "B", tr("Закрыть", "Close"));
    addHit("qs:close", px + 20.0f, py + ph - 60.0f, 280.0f, 48.0f);
}

// ---------------------------------------------------------------------------
// Add Widgets
// ---------------------------------------------------------------------------

void App::drawAddWidgetsOverlay(Canvas &c) {
    modalScrim(c, pal_);
    addHit("addw:outside", 0.0f, 0.0f, kW, kH);
    const float pw = 700.0f, ph = 560.0f;
    const float px = (kW - pw) * 0.5f, py = (kH - ph) * 0.5f;
    drawGlass(c, px, py, pw, ph, 28.0f, true, true);
    drawTrafficLights(c, px + 34.0f, py + 35.0f);
    addHit("addw:panel", px, py, pw, ph);

    const float headX = px + (pal_.chrome == ThemeChrome::MacOS ? 96.0f : 30.0f);
    TextStyle ts{FontWeight::SemiBold, 23.0f, pal_.text};
    textVL(c, headX, py + 18.0f, 34.0f, ts, tr("Добавить виджет", "Add Widget"));
    TextStyle sub{FontWeight::Regular, 13.5f, pal_.textDim};
    std::string deskName = tr("Недоступно", "Unavailable");
    const Desktop *desk = nullptr;
    if (!config_.desktops.empty()) {
        const int di = std::clamp(config_.activeDesktop, 0, static_cast<int>(config_.desktops.size()) - 1);
        desk = &config_.desktops[static_cast<size_t>(di)];
        deskName = desk->name;
    }
    textVL(c, headX, py + 52.0f, 22.0f, sub,
           std::string(tr("Текущий стол: ", "Current desktop: ")) + deskName);
    c.fillRect(px + 26.0f, py + 84.0f, pw - 52.0f, 1.0f, pal_.stroke);

    const int n = static_cast<int>(WidgetKind::Count);
    const float rowH = 58.0f, gap = 6.0f;
    const float listY = py + 96.0f;
    const float rx = px + 28.0f, rw = pw - 56.0f;
    const float fp = focusPhase();
    for (int i = 0; i < n; ++i) {
        const WidgetKind k = static_cast<WidgetKind>(i);
        const float ry = listY + static_cast<float>(i) * (rowH + gap);
        const float cy = ry + rowH * 0.5f;
        const bool focused = (i == addWidgetsFocus_);
        focusCardBackground(c, pal_, rx, ry, rw, rowH, 16.0f, focused, fp);
        addHit("addw:row:" + std::to_string(i), rx, ry, rw, rowH);

        c.fillCircle(rx + 36.0f, cy, 18.0f, alphaOf(pal_.accent, 36));
        c.strokeCircle(rx + 36.0f, cy, 18.0f, 1.0f, alphaOf(pal_.accent, 100));
        drawWidgetGlyph(c, k, rx + 36.0f, cy, 18.0f, pal_.accent);

        TextStyle nts{FontWeight::SemiBold, 15.5f, pal_.text};
        textVL(c, rx + 68.0f, ry + 8.0f, 24.0f, nts, text_.ellipsize(300.0f, nts, widgetName(k)));
        TextStyle dts{FontWeight::Regular, 12.2f, pal_.textDim};
        textVL(c, rx + 68.0f, ry + 32.0f, 18.0f, dts,
               text_.ellipsize(rw - 68.0f - 170.0f, dts, widgetDescription(k)));

        const std::string id = widgetItemId(k);
        bool onDesk = false;
        bool fits = false;
        if (desk) {
            onDesk = findCardIndex(*desk, id) >= 0;
            int w = 2, h = 1, col = 0, row = 0;
            if (k == WidgetKind::Clock || k == WidgetKind::Memory) { w = 2; h = 2; }
            fits = !onDesk && findFirstFit(*desk, w, h, col, row);
        }
        const std::string state = onDesk ? tr("Уже на столе", "On desktop")
                                         : (fits ? tr("Добавить", "Add") : tr("Нет места", "No room"));
        stateChip(c, text_, pal_, rx + rw - 16.0f, cy, state, fits);
    }

    float hx = px + 30.0f;
    const float hy = py + ph - 46.0f;
    drawKeyHint(c, hx, hy, "A", tr("Добавить", "Add"));
    hx += keyHintWidth("A", tr("Добавить", "Add")) + 16.0f;
    drawKeyHint(c, hx, hy, "B", tr("Закрыть", "Close"));
    addHit("addw:close", px + 20.0f, py + ph - 60.0f, 260.0f, 48.0f);
}

// ---------------------------------------------------------------------------
// Power menu
// ---------------------------------------------------------------------------

void App::drawPowerOverlay(Canvas &c) {
    modalScrim(c, pal_);
    addHit("power:outside", 0.0f, 0.0f, kW, kH);
    const bool host = platform_.isHomeMenuHost();
    const int rowCount = powerRowCount();
    const float pw = 620.0f;
    const float ph = host ? 488.0f : 436.0f;
    const float px = (kW - pw) * 0.5f, py = (kH - ph) * 0.5f;
    drawGlass(c, px, py, pw, ph, 28.0f, true, true);
    drawTrafficLights(c, px + 34.0f, py + 35.0f);
    addHit("power:panel", px, py, pw, ph);

    const float headX = px + (pal_.chrome == ThemeChrome::MacOS ? 96.0f : 30.0f);
    TextStyle ts{FontWeight::SemiBold, 23.0f, pal_.text};
    textVL(c, headX, py + 18.0f, 34.0f, ts, tr("Питание", "Power"));
    TextStyle sub{FontWeight::Regular, 13.5f, pal_.textDim};
    textVL(c, headX, py + 52.0f, 22.0f, sub,
           host ? tr("Режим HOME-меню: системные действия консоли.", "HOME-menu host: system console actions.")
                : tr("Настройки сохраняются перед выполнением действия.", "Settings are saved before the action runs."));
    c.fillRect(px + 26.0f, py + 84.0f, pw - 52.0f, 1.0f, pal_.stroke);

    struct PowerDef {
        Icon icon;
        const char *titleRu;
        const char *titleEn;
        const char *descRu;
        const char *descEn;
    };
    PowerDef defs[4];
    if (host) {
        defs[0] = {Icon::Moon, "Сон консоли", "Sleep console",
                   "Перевести консоль в режим сна.", "Put the console into sleep mode."};
        defs[1] = {Icon::Refresh, "Перезагрузка консоли", "Reboot console",
                   "Запросить у системы перезагрузку Switch.", "Ask the system to reboot the Switch."};
        defs[2] = {Icon::Close, "Выключение консоли", "Shutdown console",
                   "Запросить у системы полное выключение.", "Ask the system to power off completely."};
        defs[3] = {Icon::Home, "Вернуться в системный лаунчер", "Return to system launcher",
                   "Отключить DeskNX из автозапуска HOME-меню и перезагрузиться в системный лаунчер.",
                   "Disable DeskNX from HOME-menu autostart and reboot into the system launcher."};
    } else {
        defs[0] = {Icon::Refresh, "Перезагрузка консоли", "Reboot console",
                   "Запросить у системы перезагрузку Switch.", "Ask the system to reboot the Switch."};
        defs[1] = {Icon::Close, "Выключение консоли", "Shutdown console",
                   "Запросить у системы полное выключение.", "Ask the system to power off completely."};
        defs[2] = {Icon::Back, "Выход из DeskNX", "Exit DeskNX",
                   "Сохранить настройки и вернуться в hbmenu / систему.", "Save settings and return to hbmenu / system."};
    }
    const float rowH = host ? 56.0f : 62.0f, gap = host ? 6.0f : 8.0f;
    const float listY = py + (host ? 92.0f : 96.0f);
    const float rx = px + 28.0f, rw = pw - 56.0f;
    const float fp = focusPhase();
    for (int i = 0; i < rowCount; ++i) {
        const float ry = listY + static_cast<float>(i) * (rowH + gap);
        const float cy = ry + rowH * 0.5f;
        const bool focused = (i == powerFocus_);
        focusCardBackground(c, pal_, rx, ry, rw, rowH, 16.0f, focused, fp);
        addHit("power:row:" + std::to_string(i), rx, ry, rw, rowH);
        c.fillCircle(rx + 34.0f, cy, 17.0f, alphaOf(pal_.accent, 34));
        c.strokeCircle(rx + 34.0f, cy, 17.0f, 1.0f, alphaOf(pal_.accent, 100));
        drawIcon(c, defs[i].icon, rx + 34.0f, cy, 17.0f, pal_.accent);
        TextStyle tts{FontWeight::SemiBold, 15.5f, pal_.text};
        textVL(c, rx + 64.0f, ry + 7.0f, 24.0f, tts,
               text_.ellipsize(rw - 84.0f, tts, ru() ? defs[i].titleRu : defs[i].titleEn));
        TextStyle dts{FontWeight::Regular, 11.8f, pal_.textDim};
        textVL(c, rx + 64.0f, ry + (host ? 30.0f : 33.0f), 17.0f, dts,
               text_.ellipsize(rw - 84.0f, dts, ru() ? defs[i].descRu : defs[i].descEn));
    }

    TextStyle note{FontWeight::Regular, 11.5f, pal_.textFaint};
    const auto noteLines = text_.wrap(pw - 64.0f, note,
                                      host ? tr("Сон, перезагрузка и возврат в системный лаунчер работают через системный контроллер HOME-меню.",
                                                "Sleep, reboot and returning to the system launcher use the system HOME-menu controller.")
                                           : tr("Сон консоли не поддерживается homebrew-приложением — используйте кнопку Power на корпусе.",
                                                "Console sleep is not supported by homebrew apps — use the Power button on the console."),
                                      2);
    float ly = py + ph - 92.0f;
    for (const std::string &line : noteLines) {
        textVL(c, px + 32.0f, ly, 17.0f, note, line);
        ly += 16.0f;
    }
    float hx = px + 30.0f;
    const float hy = py + ph - 44.0f;
    drawKeyHint(c, hx, hy, "A", tr("Выполнить", "Run"));
    hx += keyHintWidth("A", tr("Выполнить", "Run")) + 16.0f;
    drawKeyHint(c, hx, hy, "B", tr("Назад", "Back"));
    addHit("power:close", px + 20.0f, py + ph - 60.0f, 240.0f, 48.0f);
}

// ---------------------------------------------------------------------------
// Homebrew Menu (hbmenu.nro) integration
// ---------------------------------------------------------------------------

void App::drawMenuSetupOverlay(Canvas &c) {
    modalScrim(c, pal_);
    addHit("menusetup:outside", 0.0f, 0.0f, kW, kH);
    const bool host = platform_.isHomeMenuHost();
    const float pw = 920.0f, ph = 640.0f;
    const float px = (kW - pw) * 0.5f, py = (kH - ph) * 0.5f;
    drawGlass(c, px, py, pw, ph, 28.0f, true, true);
    drawTrafficLights(c, px + 34.0f, py + 32.0f);
    addHit("menusetup:panel", px, py, pw, ph);

    const float headX = px + (pal_.chrome == ThemeChrome::MacOS ? 96.0f : 30.0f);
    TextStyle ts{FontWeight::SemiBold, 22.5f, pal_.text};
    textVL(c, headX, py + 14.0f, 32.0f, ts, tr("DeskNX как меню", "DeskNX as a menu"));
    TextStyle sub{FontWeight::Regular, 12.6f, pal_.textDim};
    textVL(c, headX, py + 46.0f, 20.0f, sub,
           text_.ellipsize(pw - (headX - px) - 30.0f, sub,
                           tr("Homebrew Menu (hbmenu.nro) и замена системного HOME-меню (qlaunch)",
                              "Homebrew Menu (hbmenu.nro) and system HOME-menu (qlaunch) replacement")));
    c.fillRect(px + 26.0f, py + 76.0f, pw - 52.0f, 1.0f, pal_.stroke);

    // Status panel: both targets and both sources in one compact block.
    const float sx = px + 28.0f, sy = py + 88.0f, sw = pw - 56.0f, sh = 128.0f;
    c.fillRoundRect(sx, sy, sw, sh, 16.0f, alphaOf(pal_.text, pal_.dark ? 12 : 16));
    c.strokeRoundRect(sx + 0.5f, sy + 0.5f, sw - 1.0f, sh - 1.0f, 15.5f, 1.0f, pal_.stroke);
    std::string targetLine;
    RGBA targetColor = pal_.text;
    if (!menuState_.supported) {
        targetLine = tr("Интеграция недоступна на этой платформе", "Integration is unavailable on this platform");
        targetColor = pal_.textDim;
    } else if (menuState_.installed && menuState_.upToDate) {
        targetLine = tr("DeskNX (актуальная версия)", "DeskNX (up to date)");
    } else if (menuState_.installed) {
        targetLine = tr("DeskNX (доступно обновление)", "DeskNX (update available)");
        targetColor = pal_.warning;
    } else if (menuState_.targetPresent) {
        targetLine = tr("другой файл — будет сохранён в hbmenu.nro.bak", "another file — will be kept as hbmenu.nro.bak");
    } else {
        targetLine = tr("файла нет — будет создан", "not present — will be created");
    }
    std::string homeTargetLine;
    RGBA homeTargetColor = pal_.text;
    if (!homeMenuState_.supported) {
        homeTargetLine = tr("Замена недоступна на этой платформе", "Replacement is unavailable here");
        homeTargetColor = pal_.textDim;
    } else if (homeMenuState_.installed && homeMenuState_.upToDate) {
        homeTargetLine = tr("DeskNX (актуальная версия)", "DeskNX (up to date)");
    } else if (homeMenuState_.installed) {
        homeTargetLine = tr("DeskNX (доступно обновление)", "DeskNX (update available)");
        homeTargetColor = pal_.warning;
    } else if (homeMenuState_.targetPresent) {
        homeTargetLine = tr("другой файл — будет сохранён в .desknx-backup", "another file — kept in .desknx-backup");
    } else {
        homeTargetLine = tr("файла нет — будет создан", "not present — will be created");
    }
    const std::string sourceLine =
        menuState_.sourceAvailable
            ? menuState_.sourcePath
            : std::string(tr("не найден (нужен sdmc:/switch/de/desknx.nro)", "not found (need sdmc:/switch/de/desknx.nro)"));
    const std::string homeSourceLine =
        homeMenuState_.sourceAvailable
            ? homeMenuState_.sourcePath
            : std::string(tr("не найден (нужен sdmc:/switch/de/desknx_qlaunch.nsp)",
                             "not found (need sdmc:/switch/de/desknx_qlaunch.nsp)"));
    TextStyle kts{FontWeight::Medium, 12.0f, pal_.textDim};
    TextStyle vts{FontWeight::SemiBold, 12.4f, pal_.text};
    auto statusRow = [&](float y, const std::string &k, const std::string &v, RGBA vc) {
        textVL(c, sx + 16.0f, y, 20.0f, kts, k);
        TextStyle vs = vts;
        vs.color = vc;
        textVL(c, sx + 132.0f, y, 20.0f, vs, text_.ellipsize(sw - 148.0f, vs, v));
    };
    statusRow(sy + 9.0f, "hbmenu.nro", targetLine, targetColor);
    statusRow(sy + 38.0f, tr("HOME-меню", "HOME menu"), homeTargetLine, homeTargetColor);
    statusRow(sy + 67.0f, tr("Источник NRO", "NRO source"), sourceLine,
              menuState_.sourceAvailable ? pal_.text : pal_.textDim);
    statusRow(sy + 96.0f, tr("Источник NSP", "NSP source"), homeSourceLine,
              homeMenuState_.sourceAvailable ? pal_.text : pal_.textDim);

    // Honest explanation of what each row replaces and how to recover.
    TextStyle nts{FontWeight::Regular, 11.6f, pal_.textDim};
    const auto noteLines = text_.wrap(
        pw - 68.0f, nts,
        tr("hbmenu: удерживайте R при запуске игры (title override). HOME-меню: после установки и перезагрузки DeskNX "
           "заменит qlaunch; Homebrew идут в режиме апплета. Риск CFW/бан. Восстановление — кнопкой в DeskNX или "
           "удалением папки 0100000000001000 при выключенной консоли.",
           "hbmenu: hold R while starting a game (title override). HOME menu: after install and reboot DeskNX replaces "
           "qlaunch; Homebrew runs in applet mode. CFW/ban risk applies. Recovery — the button in DeskNX or deleting "
           "the 0100000000001000 folder with the console off."),
        3);
    float ny = sy + sh + 5.0f;
    for (const std::string &line : noteLines) {
        textVL(c, px + 30.0f, ny, 15.0f, nts, line);
        ny += 15.0f;
    }

    struct MenuActionDef {
        Icon icon;
        std::string label;
        std::string desc;
        bool enabled;
    };
    const bool hbSrcOk = menuState_.supported && menuState_.sourceAvailable;
    const bool hbCurrent = menuState_.installed && menuState_.upToDate;
    const bool homeSrcOk = homeMenuState_.supported && homeMenuState_.sourceAvailable;
    const bool homeCurrent = homeMenuState_.installed && homeMenuState_.upToDate;
    MenuActionDef actions[5];
    actions[0].icon = Icon::Home;
    if (!menuState_.installed) {
        actions[0].label = tr("Установить DeskNX как hbmenu", "Install DeskNX as hbmenu");
        actions[0].desc = hbSrcOk
                              ? tr("Скопировать NRO в sdmc:/hbmenu.nro (прежний файл — в .bak).",
                                   "Copy the NRO to sdmc:/hbmenu.nro (old file kept as .bak).")
                              : tr("Источник не найден: sdmc:/switch/de/desknx.nro", "Source not found: sdmc:/switch/de/desknx.nro");
    } else if (!menuState_.upToDate) {
        actions[0].label = tr("Обновить копию hbmenu", "Update the hbmenu copy");
        actions[0].desc = hbSrcOk ? tr("Заменить старую копию DeskNX новым NRO в hbmenu.nro.",
                                       "Replace the older DeskNX copy with the current NRO in hbmenu.nro.")
                                  : tr("Источник не найден: sdmc:/switch/de/desknx.nro", "Source not found: sdmc:/switch/de/desknx.nro");
    } else {
        actions[0].label = tr("DeskNX уже установлен как hbmenu", "DeskNX is already installed as hbmenu");
        actions[0].desc = tr("Файл hbmenu.nro уже совпадает с DeskNX.", "hbmenu.nro already matches DeskNX.");
    }
    actions[0].enabled = hbSrcOk && !hbCurrent;

    actions[1].icon = Icon::Refresh;
    actions[1].label = tr("Восстановить прежний hbmenu", "Restore previous hbmenu");
    actions[1].desc = menuState_.backupAvailable
                          ? tr("Вернуть hbmenu.nro из резервной копии hbmenu.nro.bak.", "Restore hbmenu.nro from hbmenu.nro.bak.")
                          : tr("Резервная копия hbmenu.nro.bak не найдена.", "Backup hbmenu.nro.bak was not found.");
    actions[1].enabled = menuState_.supported && menuState_.backupAvailable;

    actions[2].icon = Icon::Sparkles;
    if (!homeMenuState_.supported) {
        actions[2].label = tr("HOME-меню недоступно на этой платформе", "HOME menu is unavailable on this platform");
        actions[2].desc = tr("Пакет qlaunch поддерживается только на Switch.", "The qlaunch package is Switch-only.");
    } else if (!homeMenuState_.installed) {
        actions[2].label = tr("Установить DeskNX как HOME-меню", "Install DeskNX as the HOME menu");
        actions[2].desc = homeSrcOk
                              ? tr("Заменить qlaunch; hbloader, шрифты и hbmenu.nro готовятся автоматически.",
                                   "Replace qlaunch; hbloader, fonts and hbmenu.nro are prepared automatically.")
                              : tr("Источник не найден: sdmc:/switch/de/desknx_qlaunch.nsp",
                                   "Source not found: sdmc:/switch/de/desknx_qlaunch.nsp");
    } else if (!homeMenuState_.upToDate) {
        actions[2].label = tr("Обновить HOME-меню DeskNX", "Update the DeskNX HOME menu");
        actions[2].desc = homeSrcOk ? tr("Заменить exefs.nsp новой версией; перезагрузка применит её.",
                                         "Replace exefs.nsp with the new build; reboot to apply it.")
                                    : tr("Источник не найден: sdmc:/switch/de/desknx_qlaunch.nsp",
                                         "Source not found: sdmc:/switch/de/desknx_qlaunch.nsp");
    } else {
        actions[2].label = tr("DeskNX уже установлен как HOME-меню", "DeskNX is already installed as HOME menu");
        actions[2].desc = homeMenuState_.hblReady
                              ? tr("exefs.nsp совпадает; hbloader, шрифты и hbmenu.nro готовы.", "exefs.nsp matches; hbloader, fonts and hbmenu.nro are ready.")
                              : tr("exefs.nsp совпадает, но компоненты Homebrew не готовы — установите заново.",
                                   "exefs.nsp matches, but Homebrew components are not ready — reinstall.");
    }
    actions[2].enabled = homeSrcOk && !homeCurrent;

    if (host) {
        actions[3].icon = Icon::Home;
        actions[3].label = tr("Вернуться в системный лаунчер", "Return to system launcher");
        actions[3].desc = tr("Отключить DeskNX из автозапуска HOME-меню и перезагрузить консоль.",
                             "Disable DeskNX from HOME-menu autostart and reboot the console.");
        actions[3].enabled = true;
    } else {
        actions[3].icon = Icon::Refresh;
        actions[3].label = tr("Удалить DeskNX из HOME-меню", "Remove DeskNX from the HOME menu");
        actions[3].desc = homeMenuState_.installed
                              ? tr("Вернуть прежнее HOME-меню из .desknx-backup или системное (после перезагрузки).",
                                   "Restore the previous HOME menu from .desknx-backup or the system one (after reboot).")
                              : tr("DeskNX не установлен как HOME-меню.", "DeskNX is not installed as the HOME menu.");
        actions[3].enabled = homeMenuState_.supported && homeMenuState_.installed && !host;
    }

    actions[4].icon = Icon::Close;
    actions[4].label = tr("Закрыть", "Close");
    actions[4].desc = tr("Вернуться к рабочему столу.", "Return to the desktop.");
    actions[4].enabled = true;

    const float rowH = 52.0f, gap = 6.0f;
    const float listY = std::max(ny + 24.0f, sy + sh + 52.0f);
    const float rx = px + 28.0f, rw = pw - 56.0f;
    const float fp = focusPhase();
    for (int i = 0; i < 5; ++i) {
        const float ry = listY + static_cast<float>(i) * (rowH + gap);
        const float cy = ry + rowH * 0.5f;
        const bool focused = (i == menuSetupFocus_);
        focusCardBackground(c, pal_, rx, ry, rw, rowH, 14.0f, focused, fp);
        addHit("menusetup:row:" + std::to_string(i), rx, ry, rw, rowH);
        const RGBA ic = actions[i].enabled ? pal_.accent : pal_.textFaint;
        c.fillCircle(rx + 32.0f, cy, 16.0f, alphaOf(ic, 34));
        c.strokeCircle(rx + 32.0f, cy, 16.0f, 1.0f, alphaOf(ic, 100));
        drawIcon(c, actions[i].icon, rx + 32.0f, cy, 16.0f, ic);
        TextStyle tts{FontWeight::SemiBold, 14.4f, actions[i].enabled ? pal_.text : pal_.textFaint};
        textVL(c, rx + 60.0f, ry + 5.0f, 22.0f, tts,
               text_.ellipsize(rw - 82.0f, tts, actions[i].label));
        TextStyle dts{FontWeight::Regular, 11.6f, actions[i].enabled ? pal_.textDim : pal_.textFaint};
        textVL(c, rx + 60.0f, ry + 27.0f, 17.0f, dts,
               text_.ellipsize(rw - 82.0f, dts, actions[i].desc));
    }

    float hx = px + 30.0f;
    const float hy = py + ph - 36.0f;
    drawKeyHint(c, hx, hy, "A", tr("Выбрать", "Select"));
    hx += keyHintWidth("A", tr("Выбрать", "Select")) + 16.0f;
    drawKeyHint(c, hx, hy, "↑↓", tr("Навигация", "Navigate"));
    hx += keyHintWidth("↑↓", tr("Навигация", "Navigate")) + 16.0f;
    drawKeyHint(c, hx, hy, "B", tr("Закрыть", "Close"));
}

// ---------------------------------------------------------------------------
// Runtime Diagnostics
// ---------------------------------------------------------------------------

void App::drawDiagnosticsOverlay(Canvas &c) {
    modalScrim(c, pal_);
    addHit("diag:outside", 0.0f, 0.0f, kW, kH);
    const float pw = 1060.0f, ph = 600.0f;
    const float px = (kW - pw) * 0.5f, py = (kH - ph) * 0.5f;
    drawGlass(c, px, py, pw, ph, 28.0f, true, true);
    drawTrafficLights(c, px + 34.0f, py + 35.0f);
    addHit("diag:panel", px, py, pw, ph);

    const float headX = px + (pal_.chrome == ThemeChrome::MacOS ? 96.0f : 30.0f);
    TextStyle ts{FontWeight::SemiBold, 23.0f, pal_.text};
    textVL(c, headX, py + 18.0f, 34.0f, ts, tr("Диагностика", "Diagnostics"));
    TextStyle sub{FontWeight::Regular, 12.8f, pal_.textDim};
    const std::string subLine = std::string("DeskNX " DESKNX_VERSION " · ") + DESKNX_BUILD_ID + " · " +
                                (safeModeActive_ ? tr("безопасный режим", "safe mode") : tr("обычный режим", "normal mode"));
    textVL(c, headX, py + 52.0f, 22.0f, sub, text_.ellipsize(pw - (headX - px) - 30.0f, sub, subLine));
    c.fillRect(px + 26.0f, py + 84.0f, pw - 52.0f, 1.0f, pal_.stroke);

    const std::string dash = tr("Недоступно", "Unavailable");
    std::vector<std::pair<std::string, std::string>> left;
    left.push_back({tr("Сборка", "Build"), std::string(DESKNX_VERSION) + " · " + DESKNX_BUILD_ID});
    left.push_back({tr("Рендер", "Renderer"), tr("1280×720 · software Canvas", "1280×720 · software Canvas")});
    char framesBuf[160];
    if (fps_ > 0.0f && std::isfinite(fps_)) {
        std::snprintf(framesBuf, sizeof(framesBuf), "%.1f FPS · %.1f / %.1f / %.1f %s", fps_, frameWorkAvgMs_,
                      frameWorkP95Ms_, frameWorkMaxMs_, tr("мс avg/p95/max", "ms avg/p95/max"));
    } else {
        std::snprintf(framesBuf, sizeof(framesBuf), "%s", dash.c_str());
    }
    left.push_back({tr("Кадры", "Frames"), framesBuf});
    left.push_back({tr("Медленные кадры", "Slow frames"),
                    std::to_string(slowFrames_) + " / " + std::to_string(totalFrames_) + tr(" > 20 мс", " > 20 ms")});
    left.push_back({tr("Библиотека", "Library"),
                    std::to_string(items_.size()) + tr(" всего · ", " total · ") + std::to_string(visible_.size()) +
                        tr(" видно", " visible") + " · " + tr("игры ", "games ") + std::to_string(libraryCount(ObjType::Game)) +
                        " · HB " + std::to_string(libraryCount(ObjType::Homebrew)) + " · " + tr("виджеты ", "widgets ") +
                        std::to_string(libraryCount(ObjType::Widget))});
    if (scan_.active) {
        left.push_back({tr("Сканирование", "Scan"), tr("Идёт проверка · найдено ", "Scanning · found ") +
                                                            std::to_string(scan_.gamesFound) + " / " +
                                                            std::to_string(scan_.hbFound)});
    } else {
        left.push_back({tr("Сканирование", "Scan"), tr("Ожидание · найдено ", "Idle · found ") +
                                                            std::to_string(scan_.gamesFound) + " / " +
                                                            std::to_string(scan_.hbFound)});
    }
    left.push_back({tr("Память процесса", "Process memory"),
                    sysInfo_.memoryKnown ? formatSize(sysInfo_.memUsed) + " / " + formatSize(sysInfo_.memTotal) : dash});
    left.push_back({tr("SD-карта", "SD card"),
                    sysInfo_.storageKnown ? formatSize(sysInfo_.sdFree) + " " + tr("свободно из", "free of") + " " +
                                                formatSize(sysInfo_.sdTotal)
                                          : dash});
    std::string net = dash;
    if (sysInfo_.netKnown) {
        if (sysInfo_.netConnected) {
            net = (sysInfo_.netType == 2 ? "Ethernet" : "Wi-Fi");
            if (!sysInfo_.ip.empty()) net += " · " + sysInfo_.ip;
        } else {
            net = tr("Нет подключения", "Disconnected");
        }
    }
    left.push_back({tr("Сеть", "Network"), net});
    left.push_back({tr("Контроллеры", "Controllers"),
                    sysInfo_.controllersKnown && sysInfo_.controllerCount > 0
                        ? std::to_string(sysInfo_.controllerCount) + tr(" · ", " · ") + sysInfo_.controllerNames
                        : (sysInfo_.controllersKnown ? tr("Не подключены", "None connected") : dash)});
    left.push_back({tr("Прошивка", "Firmware"),
                    sysInfo_.firmwareKnown ? "Atmosphère " + sysInfo_.firmware : dash});
    left.push_back({tr("Серийный номер", "Console serial"), serialStatusValue()});
    {
        const std::string modeText = sysInfo_.fullApplication
                                         ? std::string(tr("Приложение", "Application"))
                                         : std::string(tr("Апплет (Альбом)", "Applet (Album)"));
        const std::string profText = platform_.profileSelectionApplies() ? tr("применяется", "applied")
                                                                         : tr("системный", "system");
        left.push_back({tr("Режим и профиль", "Mode and profile"), modeText + " · " + tr("профиль: ", "profile: ") + profText});
    }
    left.push_back({tr("Оформление", "Appearance"),
                    themeName(config_.theme) + " · " +
                        (config_.uiScale == 1 ? tr("крупный текст", "large text") : tr("обычный текст", "standard text")) +
                        " · " + tr("анимации ", "animations ") +
                        (config_.animations ? (config_.reduceMotion ? tr("Reduced Motion", "Reduced Motion") : tr("вкл", "on"))
                                            : tr("выкл", "off"))});

    // Cache inventory + report actions on the right.
    const float lx = px + 30.0f, lw = 486.0f;
    const float rx = px + pw - 30.0f - 486.0f, rw = 486.0f;
    float ly = py + 100.0f;
    const float rowH = 28.0f;
    TextStyle kts{FontWeight::Medium, 12.6f, pal_.textDim};
    TextStyle vts{FontWeight::Medium, 12.6f, pal_.text};
    auto drawKeyValue = [&](float x, float &y, float width, const std::string &k, const std::string &v) {
        c.fillRect(x, y + rowH - 0.5f, width, 1.0f, alphaOf(pal_.text, 16));
        textVL(c, x + 4.0f, y, rowH, kts, text_.ellipsize(width * 0.42f, kts, k));
        textVR(c, x + width - 4.0f, y, rowH, vts, text_.ellipsize(width * 0.55f, vts, v));
        y += rowH;
    };
    for (const auto &row : left) {
        if (ly + rowH > py + ph - 96.0f) break;
        drawKeyValue(lx, ly, lw, row.first, row.second);
    }

    float ry = py + 100.0f;
    TextStyle cap{FontWeight::SemiBold, 11.2f, pal_.textFaint};
    textVL(c, rx + 4.0f, ry - 2.0f, 18.0f, cap, tr("КЭШ И ФАЙЛЫ", "CACHE AND FILES"));
    ry += 20.0f;
    auto cacheLabel = [&](const std::string &id) -> std::string {
        if (id == "icons") return tr("Иконки", "Icons");
        if (id == "thumbs") return tr("Миниатюры обоев", "Wallpaper thumbs");
        if (id == "previews") return tr("Превью", "Previews");
        if (id == "covers") return tr("Обложки", "Covers");
        if (id == "metadata") return tr("Метаданные", "Metadata");
        return id;
    };
    uint64_t totalCacheBytes = 0;
    size_t totalCacheFiles = 0;
    for (const CacheCategory &cat : cacheStats_) {
        totalCacheBytes += cat.bytes;
        totalCacheFiles += cat.files;
        const std::string val = std::to_string(cat.files) + tr(" ф. · ", " files · ") + formatSize(cat.bytes);
        drawKeyValue(rx, ry, rw, cacheLabel(cat.id), val);
    }
    drawKeyValue(rx, ry, rw, tr("Всего", "Total"),
                 std::to_string(totalCacheFiles) + tr(" ф. · ", " files · ") + formatSize(totalCacheBytes));
    drawKeyValue(rx, ry, rw, tr("Конфигурация", "Configuration"),
                 safeModeActive_ ? tr("Безопасный режим", "Safe mode") : tr("Обычный режим · схема 2", "Normal · schema 2"));
    drawKeyValue(rx, ry, rw, tr("Лог", "Log"), "sdmc:/switch/DeskNX/desknx.log");
    drawKeyValue(rx, ry, rw, tr("Отчёт", "Report"), "sdmc:/switch/DeskNX/diagnostics.txt");

    // Action buttons.
    struct DiagAction { const char *action; std::string label; float w; };
    const DiagAction actions[3] = {
        {"diag:clear", tr("Очистить кэш", "Clear cache"), 190.0f},
        {"diag:report", tr("Сохранить отчёт", "Save report"), 200.0f},
        {"diag:close", tr("Закрыть", "Close"), 140.0f},
    };
    float bx = px + 30.0f;
    const float by = py + ph - 58.0f, bh = 40.0f;
    for (int i = 0; i < 3; ++i) {
        const bool focused = (diagFocus_ == i);
        if (focused) {
            ui::roundVGrad(c, bx, by, actions[i].w, bh, 20.0f, pal_.accent, pal_.accent2);
            c.strokeRoundRect(bx + 0.5f, by + 0.5f, actions[i].w - 1.0f, bh - 1.0f, 19.5f, 1.2f,
                              rgba255(255, 255, 255, 86));
        } else {
            c.fillRoundRect(bx, by, actions[i].w, bh, 20.0f, alphaOf(pal_.text, pal_.dark ? 16 : 18));
            c.strokeRoundRect(bx + 0.5f, by + 0.5f, actions[i].w - 1.0f, bh - 1.0f, 19.5f, 1.0f, pal_.stroke);
        }
        TextStyle bts{FontWeight::SemiBold, 13.8f, focused ? pal_.onAccent : pal_.text};
        textVC(c, bx + actions[i].w * 0.5f, by, bh, bts, actions[i].label);
        addHit(actions[i].action, bx, by, actions[i].w, bh);
        bx += actions[i].w + 10.0f;
    }
    TextStyle hint{FontWeight::Regular, 11.5f, pal_.textFaint};
    textVR(c, px + pw - 34.0f, py + ph - 48.0f, 20.0f, hint,
           tr("A — выполнить · ←→ — выбор · B — закрыть", "A run · ←→ select · B close"));
}

std::string App::buildDiagnosticsReport() const {
    std::string out;
    char buf[256];
    out += "DeskNX diagnostics\n";
    out += "version=" DESKNX_VERSION "\n";
    out += "build=" DESKNX_BUILD_ID "\n";
    out += std::string("safe_mode=") + (safeModeActive_ ? "1" : "0") + "\n";
    std::snprintf(buf, sizeof(buf), "fps=%.1f work_avg_ms=%.2f work_p95_ms=%.2f work_max_ms=%.2f slow_frames=%u total_frames=%u\n",
                  fps_, frameWorkAvgMs_, frameWorkP95Ms_, frameWorkMaxMs_, slowFrames_, totalFrames_);
    out += buf;
    out += "items=" + std::to_string(items_.size()) + " visible=" + std::to_string(visible_.size()) +
           " games=" + std::to_string(libraryCount(ObjType::Game)) +
           " homebrew=" + std::to_string(libraryCount(ObjType::Homebrew)) +
           " widgets=" + std::to_string(libraryCount(ObjType::Widget)) + "\n";
    out += "theme=" + config_.theme + " accent=" + config_.accent + " language=" + config_.language +
           " ui_scale=" + std::to_string(config_.uiScale) + "\n";
    out += "firmware=" + (sysInfo_.firmwareKnown ? sysInfo_.firmware : std::string("unavailable")) +
           " full_application=" + (sysInfo_.fullApplication ? "1" : "0") +
           " profile_applies=" + (platform_.profileSelectionApplies() ? "1" : "0") + "\n";
    const char *serialState = "unknown";
    if (sysInfo_.serialStatus == desknx::serial::Status::Ok) serialState = "ok";
    else if (sysInfo_.serialStatus == desknx::serial::Status::Blanked) serialState = "blanked";
    else if (sysInfo_.serialStatus == desknx::serial::Status::Invalid) serialState = "invalid";
    out += std::string("serial_status=") + serialState + " serial_masked=" + sysInfo_.serialDisplay + "\n";
    if (sysInfo_.memoryKnown) {
        std::snprintf(buf, sizeof(buf), "memory_used=%llu memory_total=%llu\n",
                      static_cast<unsigned long long>(sysInfo_.memUsed), static_cast<unsigned long long>(sysInfo_.memTotal));
        out += buf;
    }
    if (sysInfo_.storageKnown) {
        std::snprintf(buf, sizeof(buf), "sd_free=%llu sd_total=%llu\n",
                      static_cast<unsigned long long>(sysInfo_.sdFree), static_cast<unsigned long long>(sysInfo_.sdTotal));
        out += buf;
    }
    for (const CacheCategory &cat : cacheStats_) {
        out += "cache_" + cat.id + "_files=" + std::to_string(cat.files) + " cache_" + cat.id + "_bytes=" +
               std::to_string(cat.bytes) + "\n";
    }
    out += "log=sdmc:/switch/DeskNX/desknx.log\n";
    return out;
}
