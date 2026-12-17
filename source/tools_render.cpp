#include "app.h"
#include "icons.h"
#include "ui_draw.h"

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

void App::drawToolsOverlay(Canvas &c) {
    modalScrim(c, pal_);
    addHit("tools:outside", 0.0f, 0.0f, kW, kH);
    const float pw = 1136.0f, ph = 440.0f;
    const float px = (kW - pw) * 0.5f, py = (kH - ph) * 0.5f;
    drawGlass(c, px, py, pw, ph, 28.0f, true, true);
    drawTrafficLights(c, px + 36.0f, py + 35.0f);
    addHit("tools:panel", px, py, pw, ph);

    const float headX = px + (pal_.chrome == ThemeChrome::MacOS ? 98.0f : 32.0f);
    TextStyle ts{FontWeight::SemiBold, 23.0f, pal_.text};
    textVL(c, headX, py + 18.0f, 34.0f, ts, tr("Инструменты", "Tools"));
    TextStyle sub{FontWeight::Regular, 13.5f, pal_.textDim};
    textVL(c, headX, py + 52.0f, 22.0f, sub,
           tr("Только самое важное: питание, компоновка, виджеты, быстрые настройки и диагностика.",
              "Only the essentials: power, arrange, widgets, quick settings and diagnostics."));
    c.fillRect(px + 28.0f, py + 84.0f, pw - 56.0f, 1.0f, pal_.stroke);

    struct ToolDef {
        Icon icon;
        const char *titleRu;
        const char *titleEn;
        const char *descRu;
        const char *descEn;
    };
    static const ToolDef defs[5] = {
        {Icon::Warning, "Питание", "Power",
         "Перезагрузка, выключение и выход из DeskNX.",
         "Reboot, shut down or exit DeskNX."},
        {Icon::Move, "Компоновка", "Arrange",
         "Переместить карточки и изменить их размер.",
         "Move cards and change their size."},
        {Icon::Sparkles, "Добавить виджеты", "Add Widgets",
         "Разместить часы, батарею и другие виджеты на столе.",
         "Place clock, battery and other widgets on the desktop."},
        {Icon::Edit, "Быстрые настройки", "Quick Settings",
         "Тема, анимации, Reduced Motion и обои без лишних переходов.",
         "Theme, animations, Reduced Motion and wallpaper without leaving."},
        {Icon::Info, "Диагностика", "Runtime Diagnostics",
         "FPS, память, сеть, сканирование и состояние компонентов.",
         "FPS, memory, network, scan and component status."},
    };

    const float contentY = py + 98.0f;
    const float gap = 16.0f;
    const float gridH = ph - 98.0f - 58.0f;
    const float cw = (pw - 64.0f - gap * 4.0f) / 5.0f;
    const float ch = gridH;
    const float fp = focusPhase();
    for (int i = 0; i < 5; ++i) {
        const float cx = px + 32.0f + static_cast<float>(i) * (cw + gap);
        const float cy = contentY;
        const bool focused = (i == toolsFocus_);
        focusCardBackground(c, pal_, cx, cy, cw, ch, 20.0f, focused, fp);
        addHit("tools:card:" + std::to_string(i), cx, cy, cw, ch);

        // Icon tile.
        ui::roundVGrad(c, cx + 18.0f, cy + 16.0f, 46.0f, 46.0f, 14.0f, pal_.accent, pal_.accent2);
        c.strokeRoundRect(cx + 18.5f, cy + 16.5f, 45.0f, 45.0f, 13.5f, 1.0f, alphaOf(rgb(255, 255, 255), 72));
        drawIcon(c, defs[i].icon, cx + 41.0f, cy + 39.0f, 22.0f, pal_.onAccent);

        TextStyle tts{FontWeight::SemiBold, 15.5f, pal_.text};
        text_.drawEllipsized(c, cx + 18.0f, cy + 76.0f, cw - 36.0f, tts, ru() ? defs[i].titleRu : defs[i].titleEn);
        TextStyle sts{FontWeight::Regular, 11.5f, pal_.textFaint};
        textVL(c, cx + 18.0f, cy + 100.0f, 18.0f, sts, tr("Инструмент", "Tool"));
        c.fillRect(cx + 18.0f, cy + 126.0f, cw - 36.0f, 1.0f, alphaOf(pal_.text, 20));

        TextStyle dts{FontWeight::Regular, 12.2f, pal_.textDim};
        const auto lines = text_.wrap(cw - 36.0f, dts, ru() ? defs[i].descRu : defs[i].descEn, 4);
        float ly = cy + 138.0f;
        for (const std::string &line : lines) {
            textVL(c, cx + 18.0f, ly, 18.0f, dts, line);
            ly += 17.0f;
        }

        const std::string state = toolCardState(i);
        const bool positive = state == tr("Доступно", "Available") || (!state.empty() && state[0] >= '0' && state[0] <= '9');
        c.fillRect(cx + 18.0f, cy + ch - 48.0f, cw - 36.0f, 1.0f, alphaOf(pal_.text, 22));
        stateChip(c, text_, pal_, cx + cw - 18.0f, cy + ch - 25.0f, state, positive);
    }

    const float hy = py + ph - 41.0f;
    float hx = px + 32.0f;
    drawKeyHint(c, hx, hy, "A", tr("Открыть", "Open"));
    hx += keyHintWidth("A", tr("Открыть", "Open")) + 18.0f;
    drawKeyHint(c, hx, hy, "B", tr("Закрыть", "Close"));
    hx += keyHintWidth("B", tr("Закрыть", "Close")) + 18.0f;
    drawKeyHint(c, hx, hy, "←→", tr("Выбор", "Navigate"));
    addHit("tools:close", px + 20.0f, py + ph - 58.0f, 360.0f, 48.0f);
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
    const float pw = 560.0f, ph = 436.0f;
    const float px = (kW - pw) * 0.5f, py = (kH - ph) * 0.5f;
    drawGlass(c, px, py, pw, ph, 28.0f, true, true);
    drawTrafficLights(c, px + 34.0f, py + 35.0f);
    addHit("power:panel", px, py, pw, ph);

    const float headX = px + (pal_.chrome == ThemeChrome::MacOS ? 96.0f : 30.0f);
    TextStyle ts{FontWeight::SemiBold, 23.0f, pal_.text};
    textVL(c, headX, py + 18.0f, 34.0f, ts, tr("Питание", "Power"));
    TextStyle sub{FontWeight::Regular, 13.5f, pal_.textDim};
    textVL(c, headX, py + 52.0f, 22.0f, sub,
           tr("Настройки сохраняются перед выполнением действия.", "Settings are saved before the action runs."));
    c.fillRect(px + 26.0f, py + 84.0f, pw - 52.0f, 1.0f, pal_.stroke);

    struct PowerDef {
        Icon icon;
        const char *titleRu;
        const char *titleEn;
        const char *descRu;
        const char *descEn;
    };
    static const PowerDef defs[3] = {
        {Icon::Refresh, "Перезагрузка консоли", "Reboot console",
         "Запросить у системы перезагрузку Switch.", "Ask the system to reboot the Switch."},
        {Icon::Close, "Выключение консоли", "Shutdown console",
         "Запросить у системы полное выключение.", "Ask the system to power off completely."},
        {Icon::Back, "Выход из DeskNX", "Exit DeskNX",
         "Сохранить настройки и вернуться в hbmenu / систему.", "Save settings and return to hbmenu / system."},
    };
    const float rowH = 62.0f, gap = 8.0f;
    const float listY = py + 96.0f;
    const float rx = px + 28.0f, rw = pw - 56.0f;
    const float fp = focusPhase();
    for (int i = 0; i < 3; ++i) {
        const float ry = listY + static_cast<float>(i) * (rowH + gap);
        const float cy = ry + rowH * 0.5f;
        const bool focused = (i == powerFocus_);
        focusCardBackground(c, pal_, rx, ry, rw, rowH, 16.0f, focused, fp);
        addHit("power:row:" + std::to_string(i), rx, ry, rw, rowH);
        c.fillCircle(rx + 34.0f, cy, 17.0f, alphaOf(pal_.accent, 34));
        c.strokeCircle(rx + 34.0f, cy, 17.0f, 1.0f, alphaOf(pal_.accent, 100));
        drawIcon(c, defs[i].icon, rx + 34.0f, cy, 17.0f, pal_.accent);
        TextStyle tts{FontWeight::SemiBold, 15.5f, pal_.text};
        textVL(c, rx + 64.0f, ry + 8.0f, 24.0f, tts, ru() ? defs[i].titleRu : defs[i].titleEn);
        TextStyle dts{FontWeight::Regular, 12.0f, pal_.textDim};
        textVL(c, rx + 64.0f, ry + 33.0f, 18.0f, dts,
               text_.ellipsize(rw - 80.0f, dts, ru() ? defs[i].descRu : defs[i].descEn));
    }

    TextStyle note{FontWeight::Regular, 11.5f, pal_.textFaint};
    const auto noteLines = text_.wrap(pw - 64.0f, note,
                                      tr("Сон консоли не поддерживается homebrew-приложением — используйте кнопку Power на корпусе.",
                                         "Console sleep is not supported by homebrew apps — use the Power button on the console."),
                                      2);
    float ly = py + ph - 98.0f;
    for (const std::string &line : noteLines) {
        textVL(c, px + 32.0f, ly, 17.0f, note, line);
        ly += 16.0f;
    }
    float hx = px + 30.0f;
    const float hy = py + ph - 46.0f;
    drawKeyHint(c, hx, hy, "A", tr("Выполнить", "Run"));
    hx += keyHintWidth("A", tr("Выполнить", "Run")) + 16.0f;
    drawKeyHint(c, hx, hy, "B", tr("Назад", "Back"));
    addHit("power:close", px + 20.0f, py + ph - 60.0f, 240.0f, 48.0f);
}

// ---------------------------------------------------------------------------
// Runtime Diagnostics
// ---------------------------------------------------------------------------

void App::drawDiagnosticsOverlay(Canvas &c) {
    modalScrim(c, pal_);
    addHit("diag:outside", 0.0f, 0.0f, kW, kH);
    const float pw = 840.0f, ph = 592.0f;
    const float px = (kW - pw) * 0.5f, py = (kH - ph) * 0.5f;
    drawGlass(c, px, py, pw, ph, 28.0f, true, true);
    drawTrafficLights(c, px + 34.0f, py + 35.0f);
    addHit("diag:panel", px, py, pw, ph);

    const float headX = px + (pal_.chrome == ThemeChrome::MacOS ? 96.0f : 30.0f);
    TextStyle ts{FontWeight::SemiBold, 23.0f, pal_.text};
    textVL(c, headX, py + 18.0f, 34.0f, ts, tr("Диагностика", "Runtime Diagnostics"));
    TextStyle sub{FontWeight::Regular, 13.0f, pal_.textDim};
    textVL(c, headX, py + 52.0f, 22.0f, sub,
           tr("Реальные показатели текущей сессии DeskNX без фиктивных значений.",
              "Live readings from the current DeskNX session; unknown values are shown as unavailable."));
    c.fillRect(px + 26.0f, py + 84.0f, pw - 52.0f, 1.0f, pal_.stroke);

    std::vector<std::pair<std::string, std::string>> rows;
    const std::string dash = tr("Недоступно", "Unavailable");
    rows.push_back({tr("Рендер", "Renderer"), tr("1280×720 · программный Canvas", "1280×720 · software Canvas")});
    char fpsBuf[64];
    if (fps_ > 0.0f && std::isfinite(fps_)) {
        std::snprintf(fpsBuf, sizeof(fpsBuf), "%.1f FPS · %.1f %s", fps_, frameMs_, tr("мс", "ms"));
        rows.push_back({tr("Кадры", "Frame rate"), fpsBuf});
    } else {
        rows.push_back({tr("Кадры", "Frame rate"), dash});
    }
    rows.push_back({tr("Библиотека", "Library"),
                    std::to_string(items_.size()) + tr(" всего · ", " total · ") + std::to_string(visible_.size()) +
                        tr(" видно", " visible") + " · " + tr("игры ", "games ") + std::to_string(libraryCount(ObjType::Game)) +
                        " · HB " + std::to_string(libraryCount(ObjType::Homebrew)) + " · " + tr("виджеты ", "widgets ") +
                        std::to_string(libraryCount(ObjType::Widget))});
    if (scan_.active) {
        rows.push_back({tr("Сканирование", "Scan"), tr("Идёт проверка · найдено ", "Scanning · found ") +
                                                            std::to_string(scan_.gamesFound) + " / " +
                                                            std::to_string(scan_.hbFound)});
    } else {
        rows.push_back({tr("Сканирование", "Scan"), tr("Ожидание · найдено ", "Idle · found ") +
                                                            std::to_string(scan_.gamesFound) + " / " +
                                                            std::to_string(scan_.hbFound)});
    }
    rows.push_back({tr("Память процесса", "Process memory"),
                    sysInfo_.memoryKnown ? formatSize(sysInfo_.memUsed) + " / " + formatSize(sysInfo_.memTotal) : dash});
    rows.push_back({tr("SD-карта", "SD card"),
                    sysInfo_.storageKnown ? formatSize(sysInfo_.sdFree) + " " + tr("свободно из", "free of") + " " +
                                                formatSize(sysInfo_.sdTotal)
                                          : dash});
    std::string battery = dash;
    if (sysInfo_.batteryKnown) {
        battery = std::to_string(std::clamp(sysInfo_.batteryPercent, 0, 100)) + "%" +
                  (sysInfo_.charging ? tr(" · зарядка", " · charging") : std::string());
    }
    rows.push_back({tr("Батарея", "Battery"), battery});
    std::string net = dash;
    if (sysInfo_.netKnown) {
        if (sysInfo_.netConnected) {
            net = (sysInfo_.netType == 2 ? "Ethernet" : "Wi-Fi");
            if (!sysInfo_.ip.empty()) net += " · " + sysInfo_.ip;
        } else {
            net = tr("Нет подключения", "Disconnected");
        }
    }
    rows.push_back({tr("Сеть", "Network"), net});
    rows.push_back({tr("Контроллеры", "Controllers"),
                    sysInfo_.controllersKnown && sysInfo_.controllerCount > 0
                        ? std::to_string(sysInfo_.controllerCount) + tr(" · ", " · ") + sysInfo_.controllerNames
                        : (sysInfo_.controllersKnown ? tr("Не подключены", "None connected") : dash)});
    rows.push_back({tr("Прошивка", "Firmware"),
                    sysInfo_.firmwareKnown ? "Atmosphère " + sysInfo_.firmware : dash});
    {
        const std::string modeText = sysInfo_.fullApplication
                                         ? std::string(tr("Приложение (title override)", "Application (title override)"))
                                         : std::string(tr("Апплет (Альбом)", "Applet (Album)"));
        const std::string profText = platform_.profileSelectionApplies() ? tr("применяется", "applied")
                                                                         : tr("системный", "system");
        rows.push_back({tr("Режим и профиль", "Mode and profile"),
                        modeText + " · " + tr("профиль: ", "profile: ") + profText});
    }
    rows.push_back({tr("Оформление", "Appearance"),
                    themeName(config_.theme) + " · " + tr("анимации ", "animations ") +
                        (config_.animations ? (config_.reduceMotion ? tr("Reduced Motion", "Reduced Motion") : tr("вкл", "on"))
                                            : tr("выкл", "off"))});

    const float rowH = 29.5f;
    float ry = py + 96.0f;
    TextStyle kts{FontWeight::Medium, 12.8f, pal_.textDim};
    TextStyle vts{FontWeight::Medium, 12.8f, pal_.text};
    for (const auto &row : rows) {
        c.fillRect(px + 30.0f, ry + rowH - 0.5f, pw - 60.0f, 1.0f, alphaOf(pal_.text, 18));
        textVL(c, px + 34.0f, ry, rowH, kts, row.first);
        const std::string val = text_.ellipsize(pw - 270.0f, vts, row.second);
        textVR(c, px + pw - 34.0f, ry, rowH, vts, val);
        ry += rowH;
    }

    TextStyle note{FontWeight::Regular, 11.5f, pal_.textFaint};
    textVL(c, px + 34.0f, py + ph - 80.0f, 18.0f, note,
           tr("Лог: sdmc:/switch/DeskNX/desknx.log · кэш: sdmc:/switch/DeskNX/cache/",
              "Log: sdmc:/switch/DeskNX/desknx.log · cache: sdmc:/switch/DeskNX/cache/"));

    float hx = px + 30.0f;
    const float hy = py + ph - 46.0f;
    drawKeyHint(c, hx, hy, "A", tr("Закрыть", "Close"));
    hx += keyHintWidth("A", tr("Закрыть", "Close")) + 16.0f;
    drawKeyHint(c, hx, hy, "B", tr("Закрыть", "Close"));
    addHit("diag:close", px + 20.0f, py + ph - 60.0f, 260.0f, 48.0f);
}
