#include "app.h"
#include "icons.h"
#include "theme.h"
#include "ui_draw.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace {

void drawOverlayPanel(Canvas &c, float x, float y, float w, float h, float r, RGBA top, RGBA bottom, RGBA shadow) {
    const ThemeChrome chrome = gActivePalette ? gActivePalette->chrome : ThemeChrome::Glass;
    if (chrome == ThemeChrome::Win98) {
        // Classic gray Windows 98 dialog with a 3D bevel.
        c.fillRect(x, y, w, h, rgb(192, 192, 192));
        const RGBA hi = rgb(255, 255, 255), mid = rgb(223, 223, 223);
        const RGBA lo = rgb(64, 64, 64), midLo = rgb(128, 128, 128);
        c.fillRect(x, y, w, 2.0f, hi); c.fillRect(x, y, 2.0f, h, hi);
        c.fillRect(x, y + h - 2.0f, w, 2.0f, lo); c.fillRect(x + w - 2.0f, y, 2.0f, h, lo);
        c.fillRect(x + 2.0f, y + 2.0f, w - 4.0f, 1.0f, mid); c.fillRect(x + 2.0f, y + 2.0f, 1.0f, h - 4.0f, mid);
        c.fillRect(x + 2.0f, y + h - 3.0f, w - 4.0f, 1.0f, midLo);
        c.fillRect(x + w - 3.0f, y + 2.0f, 1.0f, h - 4.0f, midLo);
        return;
    }
    if (chrome == ThemeChrome::SwitchHome && gActivePalette) {
        // Nintendo Switch HOME dialog: flat charcoal panel with a thin light frame.
        const Palette &p = *gActivePalette;
        c.fillRoundRect(x, y, w, h, r, p.glassStrong);
        c.strokeRoundRect(x + 0.5f, y + 0.5f, w - 1.0f, h - 1.0f, std::max(0.0f, r - 0.5f), 1.4f,
                          rgba255(255, 255, 255, 78));
        return;
    }
    if (chrome == ThemeChrome::PSP && gActivePalette) {
        // PSP XMB dialog: flat dark translucent panel with a thin blue rule (no gloss).
        const Palette &p = *gActivePalette;
        c.softShadow(x, y + 10.0f, w, h, r, 34.0f, 5.0f, shadow);
        c.fillRoundRect(x, y, w, h, r, p.glassStrong);
        c.strokeRoundRect(x + 0.5f, y + 0.5f, w - 1.0f, h - 1.0f, std::max(0.0f, r - 0.5f), 1.2f,
                          rgba255(120, 195, 255, 120));
        return;
    }
    if (gActivePalette && !gActivePalette->dark) {
        // Light themes (macOS, PS Vita): bright frosted panel so dark text stays readable.
        c.softShadow(x, y + 10.0f, w, h, r, 34.0f, 5.0f, shadow);
        RGBA ltop = rgba255(252, 253, 255, 255);
        RGBA lbot = rgba255(236, 243, 253, 255);
        c.fillRoundRect(x, y, w, h, r, lbot);
        ui::roundVGrad(c, x, y, w, h, r, ltop, lbot);
        c.strokeRoundRect(x + 0.5f, y + 0.5f, w - 1.0f, h - 1.0f, std::max(0.0f, r - 0.5f), 1.2f,
                          rgba255(255, 255, 255, 200));
        ui::roundVGrad(c, x + 1.5f, y + 1.5f, w - 3.0f, std::min(40.0f, h * 0.4f), std::max(0.0f, r - 1.5f),
                       rgba255(255, 255, 255, 90), rgba255(255, 255, 255, 0), 0.0f, 1.0f);
        return;
    }
    c.softShadow(x, y + 10.0f, w, h, r, 34.0f, 5.0f, shadow);
    c.fillRoundRect(x, y, w, h, r, bottom);
    ui::roundVGrad(c, x, y, w, h, r, top, bottom);
    c.strokeRoundRect(x + 0.5f, y + 0.5f, w - 1.0f, h - 1.0f, r - 0.5f, 1.0f, rgba255(255, 255, 255, 64));
    ui::roundVGrad(c, x + 1.5f, y + 1.5f, w - 3.0f, std::min(40.0f, h * 0.4f), std::max(0.0f, r - 1.5f),
                   rgba255(255, 255, 255, 22), rgba255(255, 255, 255, 0), 0.0f, 1.0f);
}

void drawScrim(Canvas &c, RGBA col) {
    if (gActivePalette) {
        if (gActivePalette->chrome == ThemeChrome::Win98) col = rgba255(0, 0, 0, 118);
        else if (gActivePalette->chrome == ThemeChrome::Socoma) col = rgba255(0, 0, 0, 152);
    }
    c.fillRect(0, 0, App::kW, App::kH, col);
}

std::string versionLabel(const std::string &version) {
    if (version.empty()) return "";
    if (version[0] >= '0' && version[0] <= '9') return "v" + version;
    return version;
}

std::string cardsCountText(int n, bool ru) {
    if (!ru) return std::to_string(n) + (n == 1 ? " card" : " cards");
    int m100 = n % 100, m10 = n % 10;
    const char *word = "карточек";
    if (m100 < 11 || m100 > 14) {
        if (m10 == 1) word = "карточка";
        else if (m10 >= 2 && m10 <= 4) word = "карточки";
    }
    return std::to_string(n) + " " + word;
}

long long daysFromCivil(int y, unsigned m, unsigned d) {
    y -= m <= 2;
    const long long era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(y - era * 400);
    const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + static_cast<long long>(doe) - 719468;
}

void civilFromDays(long long z, int &y, unsigned &m, unsigned &d) {
    z += 719468;
    const long long era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = static_cast<unsigned>(z - era * 146097);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    y = static_cast<int>(yoe) + static_cast<int>(era * 400);
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const unsigned mp = (5 * doy + 2) / 153;
    d = doy - (153 * mp + 2) / 5 + 1;
    m = mp + (mp < 10 ? 3 : -9);
    y += (m <= 2);
}

std::string formatTimestamp(uint64_t ts, long long offsetSec) {
    long long local = static_cast<long long>(ts) + offsetSec;
    long long days = local / 86400;
    long long sod = local % 86400;
    if (sod < 0) {
        sod += 86400;
        --days;
    }
    int y = 1970;
    unsigned m = 1, d = 1;
    civilFromDays(days, y, m, d);
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%02u.%02u.%04d · %02lld:%02lld", d, m, y, sod / 3600, (sod % 3600) / 60);
    return buf;
}

} // namespace

// ---------------------------------------------------------------------------
// Dispatcher
// ---------------------------------------------------------------------------

void App::renderOverlays(Canvas &c) {
    switch (overlay_) {
    case Overlay::Menu: drawMenuOverlay(c); break;
    case Overlay::Details: drawDetailsOverlay(c); break;
    case Overlay::DesktopManager: drawDesktopManager(c); break;
    case Overlay::Confirm: drawConfirmOverlay(c); break;
    case Overlay::Error: drawErrorOverlay(c); break;
    case Overlay::SteamGrid: drawSteamGridOverlay(c); break;
    case Overlay::Profiles: drawProfilesOverlay(c); break;
    case Overlay::Tools: drawToolsOverlay(c); break;
    case Overlay::QuickSettings: drawQuickSettingsOverlay(c); break;
    case Overlay::AddWidgets: drawAddWidgetsOverlay(c); break;
    case Overlay::Power: drawPowerOverlay(c); break;
    case Overlay::Diagnostics: drawDiagnosticsOverlay(c); break;
    case Overlay::MenuSetup: drawMenuSetupOverlay(c); break;
    case Overlay::Wallpapers: drawWallpapersOverlay(c); break;
    case Overlay::Onboarding: drawOnboardingOverlay(c); break;
    case Overlay::Update: drawUpdateOverlay(c); break;
    case Overlay::NetHelp: drawNetworkHelpOverlay(c); break;
    case Overlay::None:
    case Overlay::Launching: break; // launching is drawn last by render()
    }
}

// ---------------------------------------------------------------------------
// Network / DNS help (read-only current DNS + how to reach stock settings)
// ---------------------------------------------------------------------------

void App::drawNetworkHelpOverlay(Canvas &c) {
    drawScrim(c, rgba255(4, 7, 16, 160));
    addHit("nethelp:outside", 0.0f, 0.0f, kW, kH);
    const float pw = 1020.0f, ph = 604.0f;
    const float px = (kW - pw) * 0.5f, py = (kH - ph) * 0.5f;
    drawOverlayPanel(c, px, py, pw, ph, 26.0f, rgba255(31, 37, 68, 252), rgba255(13, 16, 32, 252),
                     rgba255(0, 0, 0, 175));
    addHit("swallow", px, py, pw, ph);

    const bool host = platform_.isHomeMenuHost();
    c.fillCircle(px + 44.0f, py + 38.0f, 17.0f, alphaOf(pal_.accent, 42));
    c.strokeCircle(px + 44.0f, py + 38.0f, 17.0f, 1.1f, alphaOf(pal_.accent, 120));
    drawIcon(c, Icon::Wifi, px + 44.0f, py + 38.0f, 19.0f, pal_.accent);
    TextStyle ts{FontWeight::SemiBold, 22.0f, pal_.text};
    textVL(c, px + 72.0f, py + 14.0f, 32.0f, ts, tr("Сеть и DNS", "Network & DNS"));
    TextStyle sub{FontWeight::Regular, 12.4f, pal_.textDim};
    textVL(c, px + 73.0f, py + 44.0f, 20.0f, sub,
           text_.ellipsize(pw - 110.0f, sub,
                           tr("Как настроить DNS в системных настройках Nintendo Switch",
                              "How to configure DNS in Nintendo Switch system settings")));
    c.fillRect(px + 26.0f, py + 72.0f, pw - 52.0f, 1.0f, alphaOf(pal_.text, 26));

    // Read-only current DNS card.
    const float sx = px + 32.0f, sy = py + 84.0f, sw = pw - 64.0f, sh = 58.0f;
    c.fillRoundRect(sx, sy, sw, sh, 14.0f, alphaOf(pal_.accent, pal_.dark ? 18 : 14));
    c.strokeRoundRect(sx + 0.5f, sy + 0.5f, sw - 1.0f, sh - 1.0f, 13.5f, 1.0f, alphaOf(pal_.accent, 80));
    TextStyle ks{FontWeight::SemiBold, 11.6f, pal_.textDim};
    textVL(c, sx + 18.0f, sy + 8.0f, 18.0f, ks, tr("СЕЙЧАС", "NOW"));
    TextStyle vs{FontWeight::Medium, 13.0f, pal_.text};
    const auto statusLines = text_.wrap(sw - 42.0f, vs, dnsStatusText(), 2);
    float sly = sy + (statusLines.size() == 1 ? 29.0f : 14.0f);
    for (const std::string &line : statusLines) {
        text_.draw(c, sx + 18.0f, sly, vs, line);
        sly += 17.0f;
    }

    // Explanation + steps.
    TextStyle body{FontWeight::Regular, 12.35f, pal_.textDim};
    std::vector<std::string> paras;
    if (host) {
        paras.push_back(tr(
            "На Switch 1 системные настройки (Wi-Fi, DNS, дата, обновление) встроены в системное HOME-меню. DeskNX "
            "сейчас заменяет его, поэтому открыть «Интернет» и DNS можно только из системного лаунчера.",
            "On Switch 1, System Settings (Wi-Fi, DNS, date, updates) are built into the stock HOME menu. DeskNX "
            "currently replaces it, so Internet and DNS settings can only be opened from the stock launcher."));
        paras.push_back(tr(
            "1. Нажмите «Вернуться в системный лаунчер» ниже, подтвердите отключение автозапуска и перезагрузку.",
            "1. Press “Return to system launcher” below and confirm disabling autostart and the reboot."));
        paras.push_back(tr(
            "2. В системном HOME: «Системные настройки» → «Интернет» → «Настройки подключения» → «Зарегистрированные "
            "сети» → ваша сеть → «Изменить настройки» → «Настройки DNS» → «Вручную».",
            "2. In the stock HOME: System Settings → Internet → Internet Settings → Registered Networks → your network "
            "→ Change Settings → DNS Settings → Manual."));
        paras.push_back(tr(
            "3. Введите основной и дополнительный DNS (например, 1.1.1.1 и 1.0.0.1; удерживайте B, чтобы стереть "
            "нули), «Сохранить» → «Подключиться к этой сети». Для провода: «Проводное подключение» → изменить "
            "настройки → DNS.",
            "3. Enter primary and secondary DNS (for example 1.1.1.1 and 1.0.0.1; hold B to erase the zeros), Save → "
            "Connect to This Network. Wired: Wired Connection → Change Settings → DNS."));
        paras.push_back(tr(
            "4. DNS хранится отдельно для каждой сети; уже открытые соединения не переключаются сразу — переподключите "
            "сеть или перезагрузите консоль. При выключенном Wi-Fi задайте DNS в системных настройках.",
            "4. DNS is stored per network; existing connections do not switch instantly — reconnect the network or "
            "reboot the console. When Wi-Fi is off, configure DNS in System Settings."));
        paras.push_back(tr(
            "5. Вернуть DeskNX как HOME-меню: удерживайте R при запуске любой игры → DeskNX → Настройки → Система → "
            "«Меню и лаунчер» → «Установить DeskNX как HOME-меню» → перезагрузка.",
            "5. Restore DeskNX as the HOME menu: hold R while starting any game → DeskNX → Settings → System → Menus & "
            "launcher → Install DeskNX as the HOME menu → reboot."));
    } else {
        paras.push_back(tr(
            "Системные настройки (Wi-Fi, DNS, дата, обновление) встроены в системное HOME-меню Switch. DeskNX не меняет "
            "DNS и Wi-Fi напрямую.",
            "System Settings (Wi-Fi, DNS, date, updates) are built into the Switch HOME menu. DeskNX does not change "
            "DNS or Wi-Fi directly."));
        paras.push_back(tr(
            "1. Нажмите HOME (или закройте DeskNX) и откройте в системном HOME-меню «Системные настройки» → «Интернет» "
            "→ «Настройки подключения» → «Зарегистрированные сети» → ваша сеть → «Изменить настройки» → «Настройки "
            "DNS» → «Вручную».",
            "1. Press HOME (or close DeskNX) and open in the stock HOME menu: System Settings → Internet → Internet "
            "Settings → Registered Networks → your network → Change Settings → DNS Settings → Manual."));
        paras.push_back(tr(
            "2. Введите основной и дополнительный DNS (например, 1.1.1.1 и 1.0.0.1; удерживайте B, чтобы стереть "
            "нули), «Сохранить» → «Подключиться к этой сети».",
            "2. Enter primary and secondary DNS (for example 1.1.1.1 and 1.0.0.1; hold B to erase the zeros), Save → "
            "Connect to This Network."));
        paras.push_back(tr(
            "3. DNS хранится отдельно для каждой сети; после сохранения переподключите сеть или перезагрузите консоль. "
            "Для провода: «Проводное подключение» → изменить настройки → DNS.",
            "3. DNS is stored per network; after saving, reconnect the network or reboot the console. Wired: Wired "
            "Connection → Change Settings → DNS."));
    }
    const float textX = px + 42.0f;
    const float textW = pw - 84.0f;
    float ty = sy + sh + 12.0f;
    for (const std::string &p : paras) {
        const auto lines = text_.wrap(textW, body, p, 3);
        for (const std::string &line : lines) {
            textVL(c, textX, ty, 16.0f, body, line);
            ty += 16.5f;
        }
        ty += 3.0f;
    }

    // Buttons: Close is focused by default; Return to stock launcher is opt-in.
    const float by = py + ph - 74.0f, bh = 42.0f;
    auto drawButton = [&](float bx, float bw, const std::string &label, bool focused, bool danger, bool enabled,
                          const char *action) {
        if (focused && enabled) {
            RGBA base = danger ? mixc(pal_.danger, rgb(255, 255, 255), 0.12f) : pal_.accent;
            RGBA base2 = danger ? pal_.danger : pal_.accent2;
            c.softShadow(bx, by, bw, bh, 21.0f, 12.0f, 1.2f, alphaOf(danger ? pal_.danger : pal_.accent, 96));
            ui::roundVGrad(c, bx, by, bw, bh, 21.0f, base, base2);
            c.strokeRoundRect(bx + 0.5f, by + 0.5f, bw - 1.0f, bh - 1.0f, 20.5f, 1.6f,
                              danger ? alphaOf(pal_.danger, 230) : alphaOf(pal_.accent, 180));
        } else {
            RGBA fill = danger ? RGBA{pal_.danger.r, pal_.danger.g, pal_.danger.b, 52}
                               : (pal_.dark ? rgba255(255, 255, 255, 24) : alphaOf(pal_.text, 20));
            c.fillRoundRect(bx, by, bw, bh, 21.0f, fill);
            c.strokeRoundRect(bx + 0.5f, by + 0.5f, bw - 1.0f, bh - 1.0f, 20.5f, 1.0f,
                              danger ? alphaOf(pal_.danger, 140)
                                     : (pal_.dark ? rgba255(255, 255, 255, 76) : alphaOf(pal_.text, 80)));
        }
        RGBA ink = pal_.text;
        if (focused && enabled) {
            if (danger) {
                // Pick readable ink for the red gradient: bright red danger
                // colours (macOS/Vita) take dark text, classic Win98 red takes
                // white text (contrast ~5:1 instead of ~3:1).
                auto lin = [](uint8_t v) {
                    const float c = static_cast<float>(v) / 255.0f;
                    return c <= 0.03928f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
                };
                const RGBA bg = pal_.danger;
                const float lum = 0.2126f * lin(bg.r) + 0.7152f * lin(bg.g) + 0.0722f * lin(bg.b);
                ink = (lum + 0.05f) / 0.05f > 1.05f / (lum + 0.05f) ? rgb(38, 8, 14) : rgb(255, 255, 255);
            } else {
                ink = pal_.onAccent;
            }
        } else if (danger) {
            ink = mixc(pal_.danger, rgb(255, 255, 255), pal_.dark ? 0.30f : 0.08f);
        }
        TextStyle bts{FontWeight::SemiBold, 14.0f, ink};
        textVC(c, bx + bw * 0.5f, by, bh, bts, text_.ellipsize(bw - 28.0f, bts, label));
        if (enabled) addHit(action, bx, by, bw, bh);
    };
    if (host) {
        const float closeW = 190.0f;
        const float retW = 360.0f;
        const float gap = 12.0f;
        const float bxClose = px + 34.0f;
        const float bxRet = px + pw - 34.0f - retW;
        (void)gap;
        drawButton(bxClose, closeW, tr("Закрыть", "Close"), netHelpFocus_ == 0, false, true, "nethelp:close");
        drawButton(bxRet, retW, tr("Вернуться в системный лаунчер", "Return to system launcher"),
                   netHelpFocus_ == 1, true, true, "nethelp:return");
    } else {
        const float closeW = 220.0f;
        const float bxClose = (kW - closeW) * 0.5f;
        drawButton(bxClose, closeW, tr("Закрыть", "Close"), true, false, true, "nethelp:close");
    }
    TextStyle hs{FontWeight::Regular, 11.5f, pal_.textFaint};
    const std::string hint = host ? tr("A — выбрать · ← → — кнопки · B — закрыть",
                                       "A select · ← → buttons · B close")
                                  : tr("A или B — закрыть", "A or B - close");
    textVR(c, px + pw - 34.0f, by + bh + 5.0f, 18.0f, hs, hint);
}

// ---------------------------------------------------------------------------
// Wallpaper picker (built-in wallpapers + gallery screenshots)
// ---------------------------------------------------------------------------

void App::drawWallpapersOverlay(Canvas &c) {
    drawScrim(c, rgba255(4, 7, 16, 150));
    addHit("wp:outside", 0.0f, 0.0f, kW, kH);
    const float pw = 1136.0f, ph = 530.0f;
    const float px = (kW - pw) * 0.5f, py = (kH - ph) * 0.5f;
    drawGlass(c, px, py, pw, ph, 28.0f, true, true);
    drawTrafficLights(c, px + 34.0f, py + 35.0f);
    addHit("wp:panel", px, py, pw, ph);

    std::string currentWp = "aurora";
    std::string deskName = tr("Основной", "Default");
    if (!config_.desktops.empty()) {
        const int di = std::clamp(config_.activeDesktop, 0, static_cast<int>(config_.desktops.size()) - 1);
        currentWp = config_.desktops[static_cast<size_t>(di)].wallpaper;
        deskName = config_.desktops[static_cast<size_t>(di)].name;
    }

    const float headX = px + (pal_.chrome == ThemeChrome::MacOS ? 96.0f : 32.0f);
    TextStyle ts{FontWeight::SemiBold, 23.0f, pal_.text};
    textVL(c, headX, py + 18.0f, 34.0f, ts, tr("Обои стола", "Desktop wallpaper"));
    TextStyle sub{FontWeight::Regular, 13.5f, pal_.textDim};
    const std::string subLine = std::string(tr("Стол: ", "Desktop: ")) + deskName + " · " +
                                tr("встроенные обои и скриншоты из галереи", "built-in wallpapers and gallery screenshots");
    textVL(c, headX, py + 52.0f, 22.0f, sub,
           text_.ellipsize(pw - (headX - px) - 32.0f - 330.0f, sub, subLine));

    // Tabs (top right).
    std::string tabLabels[2];
    tabLabels[0] = std::string(tr("Встроенные", "Built-in")) + " " + std::to_string(wallpaperDefs().size());
    tabLabels[1] = tr("Галерея", "Gallery");
    if (!wpicker_.shots.empty()) tabLabels[1] += " " + std::to_string(wpicker_.shots.size());
    TextStyle tabTs{FontWeight::SemiBold, 13.5f, pal_.text};
    const float tabH = 34.0f, tabY = py + 24.0f;
    float tabW[2], tabX[2];
    float right = px + pw - 32.0f;
    for (int t = 1; t >= 0; --t) {
        tabW[t] = text_.width(tabTs, tabLabels[t]) + 34.0f;
        tabX[t] = right - tabW[t];
        right = tabX[t] - 8.0f;
    }
    for (int t = 0; t < 2; ++t) {
        const bool active = (wpicker_.tab == t);
        if (active) {
            ui::roundVGrad(c, tabX[t], tabY, tabW[t], tabH, tabH * 0.5f, pal_.accent, pal_.accent2);
            if (pal_.chrome == ThemeChrome::Glass || pal_.chrome == ThemeChrome::MacOS ||
                pal_.chrome == ThemeChrome::Socoma)
                c.strokeRoundRect(tabX[t] + 0.5f, tabY + 0.5f, tabW[t] - 1.0f, tabH - 1.0f, tabH * 0.5f - 0.5f, 1.0f,
                                  rgba255(255, 255, 255, 80));
            TextStyle ats = tabTs;
            ats.color = pal_.onAccent;
            textVC(c, tabX[t] + tabW[t] * 0.5f, tabY, tabH, ats, tabLabels[t]);
        } else {
            c.fillRoundRect(tabX[t], tabY, tabW[t], tabH, tabH * 0.5f, pal_.chip);
            c.strokeRoundRect(tabX[t] + 0.5f, tabY + 0.5f, tabW[t] - 1.0f, tabH - 1.0f, tabH * 0.5f - 0.5f, 1.0f,
                              pal_.stroke);
            TextStyle its = tabTs;
            its.color = pal_.textDim;
            textVC(c, tabX[t] + tabW[t] * 0.5f, tabY, tabH, its, tabLabels[t]);
        }
        addHit("wp:tab:" + std::to_string(t), tabX[t], tabY, tabW[t], tabH);
    }
    c.fillRect(px + 28.0f, py + 86.0f, pw - 56.0f, 1.0f, pal_.stroke);

    const int tab = std::clamp(wpicker_.tab, 0, 1);
    const int count = tab == 0 ? static_cast<int>(wallpaperDefs().size())
                               : static_cast<int>(wpicker_.shots.size());
    const float contentY = py + 102.0f;
    const float gapX = 16.0f, gapY = 14.0f;
    const float cw = (pw - 64.0f - gapX * 3.0f) / 4.0f;
    const float prevH = 144.0f;
    const float tileH = prevH + 26.0f;
    const float fp = focusPhase();

    if (tab == 1 && count == 0) {
        const float cx = px + pw * 0.5f;
        const float cy = contentY + 132.0f;
        c.fillCircle(cx, cy, 36.0f, alphaOf(pal_.accent, 26));
        c.strokeCircle(cx, cy, 36.0f, 1.4f, alphaOf(pal_.accent, 110));
        drawIcon(c, Icon::Folder, cx, cy, 32.0f, pal_.accent);
        TextStyle ets{FontWeight::SemiBold, 17.0f, pal_.text};
        textVC(c, cx, cy + 52.0f, 26.0f, ets, tr("В галерее пока нет скриншотов", "No screenshots in the gallery yet"));
        TextStyle eds{FontWeight::Regular, 13.5f, pal_.textDim};
        textVC(c, cx, cy + 82.0f, 22.0f, eds,
               tr("Скриншоты должны лежать на SD-карте: sdmc:/Nintendo/Album или sdmc:/switch/DeskNX/media (JPG/PNG).",
                  "Screenshots must be stored on the SD card: sdmc:/Nintendo/Album or sdmc:/switch/DeskNX/media (JPG/PNG)."));
        TextStyle eps{FontWeight::Regular, 12.5f, pal_.textFaint};
        textVC(c, cx, cy + 106.0f, 20.0f, eps, "sdmc:/Nintendo/Album · sdmc:/switch/DeskNX/media");
    } else if (count > 0) {
        const int topRow = std::clamp(wpicker_.topRow[tab], 0, std::max(0, (count + 3) / 4 - 2));
        for (int i = topRow * 4; i < count && i < (topRow + 2) * 4; ++i) {
            const int col = i % 4;
            const int vrow = i / 4 - topRow;
            const float x = px + 32.0f + static_cast<float>(col) * (cw + gapX);
            const float y = contentY + static_cast<float>(vrow) * (tileH + gapY);
            const bool focused = (i == wpicker_.focus[tab]);
            std::string itemId, itemName;
            if (tab == 0) {
                const WallpaperDef &w = wallpaperDefs()[static_cast<size_t>(i)];
                itemId = w.id;
                itemName = ru() ? w.nameRu : w.nameEn;
            } else {
                const AlbumScreenshot &sh = wpicker_.shots[static_cast<size_t>(i)];
                itemId = "album:" + sh.path;
                itemName = sh.name;
            }
            const bool selected = (itemId == currentWp);
            if (focused) {
                c.softShadow(x - 2.0f, y - 2.0f, cw + 4.0f, prevH + 4.0f, 16.0f, 16.0f, 3.0f,
                             alphaOf(pal_.accent, static_cast<uint8_t>(std::clamp(120.0f * fp, 0.0f, 255.0f))));
            }
            const float rad = 14.0f;
            if (tab == 0) {
                drawWallpaperPreview(c, itemId, x, y, cw, prevH, rad, 1.0f);
            } else {
                const uint8_t tstate = static_cast<size_t>(i) < wpicker_.thumbState.size()
                                           ? wpicker_.thumbState[static_cast<size_t>(i)]
                                           : 3;
                if (tstate == 2 && static_cast<size_t>(i) < wpicker_.thumbs.size() &&
                    wpicker_.thumbs[static_cast<size_t>(i)].valid()) {
                    c.drawImageCover(wpicker_.thumbs[static_cast<size_t>(i)], x, y, cw, prevH, rad, 1.0f);
                } else {
                    c.fillRoundRect(x, y, cw, prevH, rad, alphaOf(pal_.text, 18));
                    if (tstate == 0) {
                        drawSpinner(c, x + cw * 0.5f, y + prevH * 0.5f - 8.0f, 12.0f, 3.0f, animTime_ * 5.0f,
                                    pal_.textDim);
                        TextStyle lt{FontWeight::Medium, 12.5f, pal_.textDim};
                        textVC(c, x + cw * 0.5f, y + prevH * 0.5f + 14.0f, 20.0f, lt, tr("Загрузка…", "Loading…"));
                    } else {
                        drawIcon(c, Icon::Warning, x + cw * 0.5f, y + prevH * 0.5f - 10.0f, 22.0f, pal_.textFaint);
                        TextStyle lt{FontWeight::Medium, 12.5f, pal_.textDim};
                        textVC(c, x + cw * 0.5f, y + prevH * 0.5f + 14.0f, 20.0f, lt,
                               tr("Нет превью", "No preview"));
                    }
                }
            }
            if (focused) {
                c.strokeRoundRect(x - 2.0f, y - 2.0f, cw + 4.0f, prevH + 4.0f, 16.0f, 2.6f, pal_.accent);
            } else if (selected) {
                c.strokeRoundRect(x + 0.5f, y + 0.5f, cw - 1.0f, prevH - 1.0f, rad - 0.5f, 2.0f, pal_.accent);
            } else {
                c.strokeRoundRect(x + 0.5f, y + 0.5f, cw - 1.0f, prevH - 1.0f, rad - 0.5f, 1.0f, pal_.strokeStrong);
            }
            if (selected) {
                const float bx = x + cw - 18.0f, by = y + 18.0f;
                c.fillCircle(bx, by, 12.5f, pal_.accent);
                c.strokeCircle(bx, by, 12.5f, 1.2f, rgba255(255, 255, 255, 90));
                drawIcon(c, Icon::Check, bx, by, 13.0f, pal_.onAccent);
            }
            TextStyle nts{focused ? FontWeight::SemiBold : FontWeight::Medium, 14.0f, pal_.text};
            const float lh = text_.lineHeight(nts.weight, nts.size);
            text_.drawEllipsized(c, x + 2.0f, y + prevH + 6.0f + (20.0f - lh) * 0.5f, cw - 4.0f, nts, itemName);
            addHit("wp:tile:" + std::to_string(i), x, y, cw, tileH);
        }
        const int totalRows = (count + 3) / 4;
        if (totalRows > 2) {
            TextStyle pts{FontWeight::Medium, 12.0f, pal_.textFaint};
            const std::string page = std::to_string(topRow + 1) + "–" + std::to_string(std::min(totalRows, topRow + 2)) +
                                     " / " + std::to_string(totalRows);
            textVR(c, px + pw - 34.0f, contentY + 2.0f * (tileH + gapY) + 2.0f, 18.0f, pts, page);
        }
    }

    const float hy = py + ph - 41.0f;
    float hx = px + 32.0f;
    drawKeyHint(c, hx, hy, "A", tr("Выбрать", "Select"));
    hx += keyHintWidth("A", tr("Выбрать", "Select")) + 18.0f;
    drawKeyHint(c, hx, hy, "L/R", tr("Вкладка", "Tab"));
    hx += keyHintWidth("L/R", tr("Вкладка", "Tab")) + 18.0f;
    drawKeyHint(c, hx, hy, "D-Pad", tr("Выбор", "Navigate"));
    hx += keyHintWidth("D-Pad", tr("Выбор", "Navigate")) + 18.0f;
    drawKeyHint(c, hx, hy, "B", tr("Закрыть", "Close"));
    addHit("wp:close", px + 20.0f, py + ph - 58.0f, 440.0f, 48.0f);
}

// ---------------------------------------------------------------------------
// Context menu
// ---------------------------------------------------------------------------

void App::drawMenuOverlay(Canvas &c) {
    drawScrim(c, rgba255(4, 7, 16, 128));
    addHit("menu:outside", 0, 0, kW, kH);

    const int n = static_cast<int>(menu_.items.size());
    if (n == 0) return;

    std::string title = menu_.title;
    if (title.empty()) {
        switch (menu_.purpose) {
        case MenuPurpose::CardContext: title = tr("Плитка", "Tile"); break;
        case MenuPurpose::CardSize: title = tr("Размер плитки", "Tile size"); break;
        case MenuPurpose::CardCover: title = tr("Обложка", "Cover"); break;
        case MenuPurpose::CardMove: title = tr("Переместить на стол", "Move to desktop"); break;
        case MenuPurpose::LibItemMenu: title = tr("Действия", "Actions"); break;
        case MenuPurpose::AddToDesktop: title = tr("На рабочий стол", "Add to desktop"); break;
        default: break;
        }
    }

    TextStyle ts;
    ts.weight = FontWeight::SemiBold;
    ts.size = 13.0f;
    ts.color = pal_.textDim;

    // Measure item hints to size the panel.
    TextStyle hs;
    hs.weight = FontWeight::Regular;
    hs.size = 12.0f;
    float maxHintW = 0.0f;
    for (const MenuItem &mi : menu_.items) {
        if (!mi.hint.empty()) maxHintW = std::max(maxHintW, text_.width(hs, mi.hint));
    }
    TextStyle ls;
    ls.weight = FontWeight::SemiBold; // focused items use SemiBold; measure the wider face
    ls.size = 14.5f;
    float maxLabelW = 0.0f;
    for (const MenuItem &mi : menu_.items) maxLabelW = std::max(maxLabelW, text_.width(ls, mi.label));

    const float padX = 10.0f, topPad = 10.0f, bottomPad = 10.0f;
    const float titleH = title.empty() ? 0.0f : 34.0f;
    const float rowH = 44.0f;
    // Label starts after the icon column and a right-side reserve is kept for
    // hints/current check, so size the panel from the actual text widths plus
    // a small safety margin (float rounding and the focused SemiBold face).
    const float neededW = maxLabelW + 108.0f + (maxHintW > 0 ? maxHintW + 14.0f : 0.0f);
    float pw = std::clamp(std::max(neededW, 252.0f), 252.0f, 480.0f);
    float ph = topPad + titleH + static_cast<float>(n) * rowH + bottomPad;

    float px, py;
    if (menu_.anchored) {
        px = menu_.ax;
        py = menu_.ay;
        if (px + pw > kW - 16.0f) px = std::max(16.0f, kW - 16.0f - pw);
        if (py + ph > kH - 20.0f) py = menu_.ay - ph - 44.0f;
    } else {
        px = (kW - pw) * 0.5f;
        py = (kH - ph) * 0.5f - 10.0f;
    }
    px = std::clamp(px, 16.0f, kW - 16.0f - pw);
    py = std::clamp(py, 84.0f, kH - 16.0f - ph);

    drawOverlayPanel(c, px, py, pw, ph, 20.0f, rgba255(31, 37, 68, 250), rgba255(14, 17, 34, 250),
                     rgba255(0, 0, 0, 150));
    addHit("swallow", px, py, pw, ph);

    float iy = py + topPad;
    if (!title.empty()) {
        textVL(c, px + padX + 12.0f, iy, titleH, ts, title);
        c.fillRect(px + padX + 10.0f, iy + titleH - 3.0f, pw - (padX + 10.0f) * 2.0f, 1.0f, rgba255(255, 255, 255, 22));
        iy += titleH;
    }

    for (int i = 0; i < n; ++i) {
        const MenuItem &mi = menu_.items[static_cast<size_t>(i)];
        const bool focused = (i == menu_.index) && mi.enabled;
        const float rx = px + padX, rw = pw - padX * 2.0f;
        const float ry = iy + static_cast<float>(i) * rowH;
        const float rh = rowH - 4.0f;
        const float cy = ry + rh * 0.5f;

        RGBA ink, hintInk;
        if (focused) {
            if (mi.danger) {
                RGBA red = pal_.danger;
                c.fillRoundRect(rx, ry, rw, rh, 13.0f, red);
                c.strokeRoundRect(rx + 0.5f, ry + 0.5f, rw - 1.0f, rh - 1.0f, 12.5f, 1.0f,
                                  rgba255(255, 255, 255, 60));
                ink = rgb(38, 8, 14);
                hintInk = rgba255(38, 8, 14, 180);
            } else {
                c.softShadow(rx, ry + 2.0f, rw, rh, 13.0f, 10.0f, 1.0f, alphaOf(pal_.accent, 95));
                ui::roundVGrad(c, rx, ry, rw, rh, 13.0f, pal_.accent, pal_.accent2);
                c.strokeRoundRect(rx + 0.5f, ry + 0.5f, rw - 1.0f, rh - 1.0f, 12.5f, 1.0f,
                                  rgba255(255, 255, 255, 84));
                ink = pal_.onAccent;
                hintInk = alphaOf(pal_.onAccent, 176);
            }
        } else {
            ink = mi.enabled ? (mi.danger ? mixc(pal_.danger, rgb(255, 255, 255), 0.28f) : pal_.text) : pal_.textFaint;
            hintInk = mi.enabled ? pal_.textFaint : rgba255(255, 255, 255, 64);
        }

        const float ix = rx + 16.0f;
        if (mi.hasIcon) {
            RGBA icol = focused ? ink : (mi.danger ? ink : (mi.current ? pal_.accent : pal_.textDim));
            drawIcon(c, mi.icon, ix + 9.0f, cy, 18.0f, icol);
        } else if (mi.current) {
            drawIcon(c, Icon::Check, ix + 9.0f, cy, 17.0f, focused ? ink : pal_.accent);
        }

        TextStyle lts;
        lts.weight = focused ? FontWeight::SemiBold : FontWeight::Medium;
        lts.size = 14.5f;
        lts.color = ink;
        float labelX = ix + 28.0f;
        float hintW = mi.hint.empty() ? 0.0f : text_.width(hs, mi.hint);
        float labelMaxW = rx + rw - 14.0f - labelX - (hintW > 0.0f ? hintW + 14.0f : (mi.current && !mi.hasIcon ? 0.0f : 22.0f));
        labelMaxW += 1.0f; // guard against float rounding in labelMaxW vs text width
        float lh = text_.lineHeight(lts.weight, lts.size);
        text_.drawEllipsized(c, labelX, ry + (rh - lh) * 0.5f, std::max(40.0f, labelMaxW), lts, mi.label);

        if (!mi.hint.empty()) {
            TextStyle hts = hs;
            hts.color = hintInk;
            float hlh = text_.lineHeight(hts.weight, hts.size);
            text_.drawRight(c, rx + rw - 14.0f, ry + (rh - hlh) * 0.5f, hts, mi.hint);
        } else if (mi.current && mi.hasIcon) {
            drawIcon(c, Icon::Check, rx + rw - 26.0f, cy, 16.0f, focused ? ink : pal_.accent);
        }

        addHit("menu:" + std::to_string(i), rx, ry, rw, rh);
    }
}

// ---------------------------------------------------------------------------
// Item details
// ---------------------------------------------------------------------------

void App::drawDetailsOverlay(Canvas &c) {
    drawScrim(c, rgba255(4, 7, 16, 156));
    addHit("overlay:outside", 0, 0, kW, kH);

    const LibraryItem *it = nullptr;
    {
        auto f = items_.find(inspectId_);
        if (f != items_.end()) it = &f->second;
    }

    const float pw = 780.0f, ph = 556.0f;
    const float px = (kW - pw) * 0.5f, py = (kH - ph) * 0.5f - 6.0f;
    drawOverlayPanel(c, px, py, pw, ph, 26.0f, rgba255(30, 36, 66, 250), rgba255(13, 16, 32, 250),
                     rgba255(0, 0, 0, 160));
    addHit("swallow", px, py, pw, ph);

    if (!it) {
        TextStyle ts;
        ts.weight = FontWeight::SemiBold;
        ts.size = 20.0f;
        ts.color = pal_.text;
        textVC(c, px + pw * 0.5f, py + ph * 0.5f - 24.0f, 30.0f, ts, tr("Объект не найден", "Item not found"));
        const float bw = 180.0f, bh = 44.0f, bx = px + (pw - bw) * 0.5f, by = py + ph * 0.5f + 20.0f;
        c.fillRoundRect(bx, by, bw, bh, 22.0f, rgba255(255, 255, 255, 30));
        c.strokeRoundRect(bx + 0.5f, by + 0.5f, bw - 1.0f, bh - 1.0f, 21.5f, 1.0f, rgba255(255, 255, 255, 70));
        TextStyle bs;
        bs.weight = FontWeight::SemiBold;
        bs.size = 15.0f;
        bs.color = pal_.text;
        textVC(c, px + pw * 0.5f, by, bh, bs, tr("Закрыть", "Close"));
        addHit("details:close", bx, by, bw, bh);
        return;
    }

    const LibraryItem &item = *it;
    auto stIt = config_.items.find(item.id);
    const bool fav = stIt != config_.items.end() && stIt->second.favorite;
    const bool pending = item.pending;
    const bool unavailable = !pending && !item.available;
    const bool isWidget = item.type == ObjType::Widget;

    // ----- cover preview -----
    const float cvx = px + 24.0f, cvy = py + 24.0f, cvw = 264.0f, cvh = 152.0f, cvr = 16.0f;
    if (isWidget) {
        Card tc;
        tc.itemId = item.id;
        tc.snapshotType = ObjType::Widget;
        RectF area{cvx, cvy, cvw, cvh};
        // Keep the widget preview inside its own clipped area.
        Canvas tmp(static_cast<int>(cvw), static_cast<int>(cvh));
        tmp.clear(RGBA{0, 0, 0, 0});
        RectF local{0.0f, 0.0f, cvw, cvh};
        drawWidget(tmp, &item, tc, local, 1.0f);
        c.blit(tmp, cvx, cvy, 1.0f);
        (void)area;
        c.strokeRoundRect(cvx + 0.5f, cvy + 0.5f, cvw - 1.0f, cvh - 1.0f, cvr - 0.5f, 1.0f, rgba255(255, 255, 255, 64));
    } else {
        Card tc;
        tc.itemId = item.id;
        tc.snapshotType = item.type;
        tc.snapshotTitle = item.title;
        RectF area{cvx, cvy, cvw, cvh};
        drawCardCover(c, tc, &item, area, cvr, 1.0f, false);
        c.strokeRoundRect(cvx + 0.5f, cvy + 0.5f, cvw - 1.0f, cvh - 1.0f, cvr - 0.5f, 1.0f, rgba255(255, 255, 255, 64));
    }
    if (!isWidget && (unavailable || pending)) {
        c.fillRoundRect(cvx, cvy, cvw, cvh, cvr, rgba255(6, 8, 15, pending ? 110 : 140));
        std::string lbl = pending ? tr("Проверка…", "Checking…") : tr("Недоступно", "Unavailable");
        TextStyle wts;
        wts.weight = FontWeight::SemiBold;
        wts.size = 13.0f;
        wts.color = rgb(255, 255, 255);
        float tw = text_.width(wts, lbl);
        float cw = 42.0f + tw + 16.0f, ch = 34.0f;
        float cx0 = cvx + (cvw - cw) * 0.5f, cy0 = cvy + (cvh - ch) * 0.5f;
        c.fillRoundRect(cx0, cy0, cw, ch, 17.0f, rgba255(10, 13, 24, 228));
        c.strokeRoundRect(cx0 + 0.5f, cy0 + 0.5f, cw - 1.0f, ch - 1.0f, 16.5f, 1.2f, alphaOf(pal_.warning, 140));
        if (pending) drawSpinner(c, cx0 + 19.0f, cy0 + ch * 0.5f, 6.0f, 3.2f, animTime_ * 5.0f, rgba255(255, 255, 255, 205));
        else drawIcon(c, Icon::Warning, cx0 + 19.0f, cy0 + ch * 0.5f, 16.0f, pal_.warning);
        textVL(c, cx0 + 34.0f, cy0, ch, wts, lbl);
    }

    // ----- title & chips (right of the preview) -----
    const float rx = cvx + cvw + 22.0f;
    const float rw = px + pw - 24.0f - rx;
    float ty = cvy;
    TextStyle tts;
    tts.weight = FontWeight::SemiBold;
    tts.size = 21.0f;
    tts.color = pal_.text;
    float tlh = text_.lineHeight(tts.weight, tts.size);
    auto titleLines = text_.wrap(rw, tts, displayTitle(item), 2);
    if (titleLines.empty()) titleLines.push_back("");
    for (size_t i = 0; i < titleLines.size(); ++i) {
        text_.draw(c, rx, ty + static_cast<float>(i) * tlh, tts, titleLines[i]);
    }
    ty += static_cast<float>(titleLines.size()) * tlh + 8.0f;

    // Chips: type + favorite.
    {
        std::string tl = typeName(item.type);
        TextStyle cts;
        cts.weight = FontWeight::SemiBold;
        cts.size = 12.0f;
        cts.color = pal_.text;
        float tw = text_.width(cts, tl);
        float cw = 14.0f + 16.0f + 6.0f + tw + 12.0f, ch = 26.0f;
        c.fillRoundRect(rx, ty, cw, ch, 13.0f, rgba255(255, 255, 255, 22));
        c.strokeRoundRect(rx + 0.5f, ty + 0.5f, cw - 1.0f, ch - 1.0f, 12.5f, 1.0f, rgba255(255, 255, 255, 44));
        RGBA dot = item.type == ObjType::Homebrew ? pal_.warning : (isWidget ? pal_.success : pal_.accent);
        c.fillCircle(rx + 15.0f, ty + ch * 0.5f, 3.2f, dot);
        textVL(c, rx + 24.0f, ty, ch, cts, tl);

        float fx = rx + cw + 8.0f;
        std::string fl = fav ? tr("В избранном", "Favorite") : tr("Не в избранном", "Not favorite");
        TextStyle fts = cts;
        fts.weight = FontWeight::Medium;
        fts.color = fav ? pal_.text : pal_.textDim;
        float fw = 12.0f + 16.0f + 6.0f + text_.width(fts, fl) + 12.0f;
        c.fillRoundRect(fx, ty, fw, ch, 13.0f, fav ? alphaOf(pal_.warning, 34) : rgba255(255, 255, 255, 14));
        c.strokeRoundRect(fx + 0.5f, ty + 0.5f, fw - 1.0f, ch - 1.0f, 12.5f, 1.0f,
                          fav ? alphaOf(pal_.warning, 110) : rgba255(255, 255, 255, 34));
        drawIcon(c, fav ? Icon::StarFilled : Icon::Star, fx + 16.0f, ty + ch * 0.5f, 14.0f,
                 fav ? pal_.warning : pal_.textDim);
        textVL(c, fx + 28.0f, ty, ch, fts, fl);
        ty += ch + 10.0f;
    }

    // Meta line (author · version) or widget note.
    {
        TextStyle ms;
        ms.weight = FontWeight::Medium;
        ms.size = 13.5f;
        ms.color = pal_.textDim;
        std::string meta;
        if (isWidget) {
            meta = tr("Виджет рабочего стола", "Desktop widget");
        } else {
            std::string a = item.author, v = versionLabel(item.version);
            if (!a.empty() && !v.empty()) meta = a + " · " + v;
            else if (!a.empty()) meta = a;
            else if (!v.empty()) meta = v;
            else meta = tr("Автор и версия не указаны", "Author and version not specified");
        }
        text_.drawEllipsized(c, rx, ty, rw, ms, meta);
    }

    // ----- info rows -----
    const float lx = px + 28.0f, vx = px + 196.0f, vw = pw - 196.0f - 28.0f;
    float ry = py + 24.0f + 152.0f + 14.0f;
    const float rowH = 26.0f;

    TextStyle lts;
    lts.weight = FontWeight::Regular;
    lts.size = 12.5f;
    lts.color = pal_.textFaint;
    TextStyle vts;
    vts.weight = FontWeight::Medium;
    vts.size = 13.5f;
    vts.color = pal_.text;

    auto infoRow = [&](const char *label, const std::string &value, RGBA valCol) {
        if (ry + rowH > py + ph - 74.0f) return;
        textVL(c, lx, ry, rowH, lts, label);
        TextStyle s = vts;
        s.color = valCol;
        float lh = text_.lineHeight(s.weight, s.size);
        text_.drawEllipsized(c, vx, ry + (rowH - lh) * 0.5f, vw, s, value);
        c.fillRect(lx, ry + rowH - 1.0f, pw - lx - px - 28.0f, 1.0f, rgba255(255, 255, 255, 14));
        ry += rowH;
    };

    auto deskList = [&]() {
        std::string out;
        for (size_t i = 0; i < config_.desktops.size(); ++i) {
            const Desktop &d = config_.desktops[i];
            if (findCardIndex(d, item.id) >= 0) {
                if (!out.empty()) out += ", ";
                out += d.name;
            }
        }
        return out.empty() ? std::string(tr("Нет ни на одном столе", "Not on any desktop")) : out;
    };

    RGBA dimCol = pal_.textDim;
    if (isWidget) {
        infoRow(tr("Тип", "Type"), typeName(item.type), pal_.text);
        infoRow(tr("Виджет", "Widget"), widgetName(item.widget), pal_.text);
        infoRow(tr("Состояние", "State"), tr("Доступно", "Available"), pal_.success);
        infoRow(tr("Избранное", "Favorite"), fav ? tr("Да", "Yes") : tr("Нет", "No"), fav ? pal_.warning : dimCol);
        infoRow(tr("На рабочих столах", "On desktops"), deskList(), pal_.text);
        infoRow(tr("Описание", "About"), widgetDescription(item.widget), pal_.textDim);
    } else {
        infoRow(tr("Тип", "Type"), typeName(item.type), pal_.text);
        infoRow(tr("Автор", "Author"), item.author.empty() ? "—" : item.author, item.author.empty() ? dimCol : pal_.text);
        infoRow(tr("Версия", "Version"), item.version.empty() ? "—" : versionLabel(item.version),
                item.version.empty() ? dimCol : pal_.text);
        infoRow(tr("Размер", "Size"), item.sizeKnown ? formatSize(item.sizeBytes) : tr("Нет данных", "No data"),
                item.sizeKnown ? pal_.text : dimCol);
        std::string stateStr;
        RGBA stateCol = pal_.text;
        if (pending) {
            stateStr = tr("Проверка…", "Checking…");
            stateCol = dimCol;
        } else if (!item.available) {
            stateStr = item.unavailableReason.empty() ? std::string(tr("Недоступно", "Unavailable")) : item.unavailableReason;
            stateCol = pal_.warning;
        } else {
            stateStr = tr("Доступно", "Available");
            stateCol = pal_.success;
        }
        infoRow(tr("Состояние", "State"), stateStr, stateCol);
        if (item.type == ObjType::Homebrew) {
            infoRow(tr("Путь", "Path"), item.path.empty() ? "—" : item.path, pal_.text);
        } else {
            infoRow(tr("ID", "ID"), item.id, dimCol);
        }
        infoRow(tr("Избранное", "Favorite"), fav ? tr("Да", "Yes") : tr("Нет", "No"), fav ? pal_.warning : dimCol);
        infoRow(tr("На рабочих столах", "On desktops"), deskList(), pal_.text);
        std::string lastStr = tr("Ещё не запускалось", "Never launched");
        if (stIt != config_.items.end() && stIt->second.lastPlayed > 0) {
            // Convert the stored UTC timestamp into local time using the current offset.
            long long offsetSec = 0;
            if (now_.valid) {
                long long localPseudo = daysFromCivil(now_.year, static_cast<unsigned>(now_.month),
                                                      static_cast<unsigned>(now_.day)) *
                                            86400LL +
                                        now_.hour * 3600LL + now_.minute * 60LL + now_.second;
                uint64_t unixNow = platform_.unixTime();
                if (unixNow > 0) {
                    offsetSec = localPseudo - static_cast<long long>(unixNow);
                    offsetSec = (offsetSec + 450) / 900 * 900;
                    if (offsetSec < -14 * 3600 || offsetSec > 14 * 3600) offsetSec = 0;
                }
            }
            lastStr = formatTimestamp(stIt->second.lastPlayed, offsetSec);
        }
        infoRow(tr("Последний запуск", "Last launched"), lastStr, dimCol);
    }

    // ----- actions -----
    const float bh = 44.0f, by = py + ph - 22.0f - bh;
    drawKeyHint(c, px + 26.0f, by + (bh - 22.0f) * 0.5f, "B", tr("Закрыть", "Close"));
    const float bw = 170.0f, bx = px + pw - 24.0f - bw;
    c.softShadow(bx, by, bw, bh, 22.0f, 12.0f, 1.0f, alphaOf(pal_.accent, 70));
    ui::roundVGrad(c, bx, by, bw, bh, 22.0f, pal_.accent, pal_.accent2);
    c.strokeRoundRect(bx + 0.5f, by + 0.5f, bw - 1.0f, bh - 1.0f, 21.5f, 1.0f, rgba255(255, 255, 255, 84));
    TextStyle bts;
    bts.weight = FontWeight::SemiBold;
    bts.size = 15.0f;
    bts.color = pal_.onAccent;
    textVC(c, bx + bw * 0.5f, by, bh, bts, tr("Закрыть", "Close"));
    addHit("details:close", bx, by, bw, bh);
}

// ---------------------------------------------------------------------------
// Desktop manager
// ---------------------------------------------------------------------------

void App::drawDesktopManager(Canvas &c) {
    drawScrim(c, rgba255(4, 7, 16, 158));
    addHit("overlay:outside", 0, 0, kW, kH);

    const float px = 110.0f, py = 76.0f, pw = 1060.0f, ph = 596.0f;
    drawOverlayPanel(c, px, py, pw, ph, 26.0f, rgba255(30, 36, 66, 250), rgba255(12, 15, 30, 250),
                     rgba255(0, 0, 0, 170));
    drawTrafficLights(c, px + 36.0f, py + 34.0f);
    addHit("swallow", px, py, pw, ph);

    const int n = static_cast<int>(config_.desktops.size());
    const int active = config_.desktops.empty() ? 0 : std::clamp(config_.activeDesktop, 0, n - 1);
    const float headX = px + (pal_.chrome == ThemeChrome::MacOS ? 96.0f : 28.0f);

    TextStyle ts;
    ts.weight = FontWeight::SemiBold;
    ts.size = 24.0f;
    ts.color = pal_.text;
    textVL(c, headX, py + 16.0f, 34.0f, ts, tr("Рабочие столы", "Desktops"));

    TextStyle sub;
    sub.weight = FontWeight::Medium;
    sub.size = 12.5f;
    sub.color = pal_.textDim;
    std::string cnt = (ru() ? "Столов: " : "Desktops: ") + std::to_string(n) + " / " + std::to_string(kMaxDesktops);
    textVL(c, headX, py + 48.0f, 20.0f, sub, cnt);

    TextStyle leg;
    leg.weight = FontWeight::Regular;
    leg.size = 12.5f;
    leg.color = pal_.textFaint;
    textVR(c, px + pw - 78.0f, py + 48.0f, 20.0f, leg,
           tr("A открыть · X удалить · Y имя · B закрыть", "A open · X delete · Y rename · B close"));

    // Close button.
    {
        const float cx = px + pw - 44.0f, cy = py + 40.0f;
        c.fillCircle(cx, cy, 18.0f, rgba255(255, 255, 255, 22));
        c.strokeCircle(cx, cy, 18.0f, 1.0f, rgba255(255, 255, 255, 54));
        drawIcon(c, Icon::Close, cx, cy, 14.0f, pal_.text);
        addHit("dm:close", cx - 20.0f, cy - 20.0f, 40.0f, 40.0f);
    }

    const float gx = px + 28.0f, gy = py + 80.0f;
    const float gap = 14.0f;
    const float tw = (pw - 56.0f - gap * 3.0f) / 4.0f;
    const float th = (ph - 80.0f - 22.0f - gap * 2.0f) / 3.0f;
    const int total = n + (n < kMaxDesktops ? 1 : 0);
    const int focus = std::clamp(dmFocus_, 0, std::max(0, total - 1));

    for (int i = 0; i < total; ++i) {
        const float tx = gx + static_cast<float>(i % 4) * (tw + gap);
        const float ty = gy + static_cast<float>(i / 4) * (th + gap);
        const bool focused = (i == focus);

        if (i == n) {
            // "Add desktop" tile.
            if (focused) {
                c.softShadow(tx, ty, tw, th, 18.0f, 18.0f, 3.0f, alphaOf(pal_.accent, 105));
                c.fillRoundRect(tx, ty, tw, th, 18.0f, alphaOf(pal_.accent, 34));
            } else {
                c.fillRoundRect(tx, ty, tw, th, 18.0f, rgba255(255, 255, 255, 14));
            }
            c.strokeRoundRect(tx + 0.5f, ty + 0.5f, tw - 1.0f, th - 1.0f, 17.5f, focused ? 2.6f : 1.6f,
                              focused ? pal_.accent : rgba255(255, 255, 255, 70));
            if (focused) {
                c.strokeRoundRect(tx + 5.0f, ty + 5.0f, tw - 10.0f, th - 10.0f, 14.0f, 1.0f,
                                  rgba255(255, 255, 255, 56));
            }
            const float ccx = tx + tw * 0.5f, ccy = ty + th * 0.5f - 20.0f;
            c.fillCircle(ccx, ccy, 24.0f, alphaOf(pal_.accent, focused ? 70 : 44));
            c.strokeCircle(ccx, ccy, 24.0f, 1.2f, alphaOf(pal_.accent, 130));
            drawIcon(c, Icon::Plus, ccx, ccy, 20.0f, focused ? pal_.text : pal_.accent);
            TextStyle ats;
            ats.weight = FontWeight::SemiBold;
            ats.size = 15.5f;
            ats.color = pal_.text;
            textVC(c, ccx, ccy + 34.0f, 22.0f, ats, tr("Новый стол", "New desktop"));
            TextStyle bts;
            bts.weight = FontWeight::Regular;
            bts.size = 12.0f;
            bts.color = pal_.textDim;
            textVC(c, ccx, ccy + 56.0f, 18.0f, bts,
                   tr("Свободно мест: ", "Free slots: ") + std::to_string(kMaxDesktops - n));
            addHit("dm:add", tx, ty, tw, th);
            continue;
        }

        const Desktop &d = config_.desktops[static_cast<size_t>(i)];
        if (focused) {
            c.softShadow(tx, ty, tw, th, 18.0f, 20.0f, 3.0f, alphaOf(pal_.accent, 120));
        } else {
            c.softShadow(tx, ty + 5.0f, tw, th, 18.0f, 14.0f, 1.5f, rgba255(0, 0, 0, 110));
        }
        // Wallpaper preview fills the tile.
        drawWallpaperPreview(c, d.wallpaper, tx, ty, tw, th, 18.0f, 1.0f);
        c.fillRoundRect(tx, ty, tw, th, 18.0f, rgba255(6, 9, 20, 36));
        ui::roundVGrad(c, tx, ty, tw, th, 18.0f, rgba255(5, 8, 18, 0), rgba255(5, 8, 18, 214), 0.38f, 1.0f);

        // Active chip.
        if (i == active) {
            std::string al = tr("Активный", "Active");
            TextStyle ats;
            ats.weight = FontWeight::SemiBold;
            ats.size = 11.5f;
            float aw = text_.width(ats, al) + 26.0f, ah = 24.0f;
            ui::roundVGrad(c, tx + 12.0f, ty + 12.0f, aw, ah, 12.0f, pal_.accent, pal_.accent2);
            c.strokeRoundRect(tx + 12.5f, ty + 12.5f, aw - 1.0f, ah - 1.0f, 11.5f, 1.0f, rgba255(255, 255, 255, 80));
            ats.color = pal_.onAccent;
            textVC(c, tx + 12.0f + aw * 0.5f, ty + 12.0f, ah, ats, al);
        }

        // Name + card count.
        TextStyle nts;
        nts.weight = FontWeight::SemiBold;
        nts.size = 16.0f;
        nts.color = rgb(255, 255, 255);
        text_.drawEllipsized(c, tx + 14.0f, ty + th - 46.0f, tw - 28.0f, nts, d.name);
        TextStyle cts;
        cts.weight = FontWeight::Regular;
        cts.size = 12.0f;
        cts.color = rgba255(255, 255, 255, 176);
        text_.drawEllipsized(c, tx + 14.0f, ty + th - 25.0f, tw - 28.0f, cts, cardsCountText(static_cast<int>(d.cards.size()), ru()));

        // Border.
        c.strokeRoundRect(tx + 0.5f, ty + 0.5f, tw - 1.0f, th - 1.0f, 17.5f, focused ? 3.0f : 1.2f,
                          focused ? pal_.accent : rgba255(255, 255, 255, 64));
        if (focused) {
            c.strokeRoundRect(tx + 4.0f, ty + 4.0f, tw - 8.0f, th - 8.0f, 14.0f, 1.0f, rgba255(255, 255, 255, 70));
        }

        addHit("dm:" + std::to_string(i), tx, ty, tw, th);

        // Per-tile actions only on the focused tile, so touch acts on what is highlighted.
        if (focused) {
            const float b1x = tx + tw - 30.0f, b2x = tx + tw - 64.0f, by = ty + 28.0f;
            c.fillCircle(b1x, by, 15.0f, rgba255(8, 11, 22, 205));
            c.strokeCircle(b1x, by, 15.0f, 1.0f, rgba255(255, 255, 255, 76));
            drawIcon(c, Icon::Edit, b1x, by, 14.0f, rgb(255, 255, 255, 236));
            addHit("dm:rename", b1x - 16.0f, by - 16.0f, 32.0f, 32.0f);

            const bool canDelete = n > 1;
            c.fillCircle(b2x, by, 15.0f, rgba255(8, 11, 22, 205));
            c.strokeCircle(b2x, by, 15.0f, 1.0f, rgba255(255, 255, 255, 76));
            RGBA delInk = canDelete ? mixc(pal_.danger, rgb(255, 255, 255), 0.30f) : rgba255(255, 255, 255, 90);
            drawIcon(c, Icon::Trash, b2x, by, 14.0f, delInk);
            addHit("dm:delete", b2x - 16.0f, by - 16.0f, 32.0f, 32.0f);
        }
    }
}

// ---------------------------------------------------------------------------
// Confirm dialog
// ---------------------------------------------------------------------------

void App::drawConfirmOverlay(Canvas &c) {
    drawScrim(c, rgba255(4, 7, 16, 172));
    addHit("overlay:outside", 0, 0, kW, kH);

    const float pw = 560.0f;
    const float pad = 30.0f;
    TextStyle tts;
    tts.weight = FontWeight::SemiBold;
    tts.size = 20.0f;
    tts.color = pal_.text;
    TextStyle mts;
    mts.weight = FontWeight::Regular;
    mts.size = 14.0f;
    mts.color = pal_.textDim;
    auto lines = text_.wrap(pw - pad * 2.0f - 44.0f, mts, confirm_.message, 6);
    const float lh = 21.0f;
    const float bodyTop = 22.0f + 34.0f + 16.0f;
    const float buttonsTop = bodyTop + static_cast<float>(lines.size()) * lh + 22.0f;
    const float ph = buttonsTop + 44.0f + 40.0f;
    const float px = (kW - pw) * 0.5f, py = (kH - ph) * 0.5f - 12.0f;

    drawOverlayPanel(c, px, py, pw, ph, 24.0f, rgba255(31, 37, 68, 252), rgba255(13, 16, 32, 252),
                     rgba255(0, 0, 0, 170));
    addHit("swallow", px, py, pw, ph);

    // Header: icon tile + title.
    const bool danger = confirm_.destructive;
    {
        const float ix = px + pad, iy = py + 22.0f;
        RGBA ic = danger ? pal_.danger : pal_.accent;
        c.fillCircle(ix + 17.0f, iy + 17.0f, 17.0f, alphaOf(ic, 44));
        c.strokeCircle(ix + 17.0f, iy + 17.0f, 17.0f, 1.2f, alphaOf(ic, 120));
        drawIcon(c, danger ? Icon::Warning : Icon::Info, ix + 17.0f, iy + 17.0f, 18.0f, ic);
        textVL(c, ix + 46.0f, iy - 2.0f, 38.0f, tts, text_.ellipsize(pw - pad * 2.0f - 46.0f, tts, confirm_.title));
    }

    // Message.
    {
        float my = py + bodyTop;
        for (const auto &l : lines) {
            text_.draw(c, px + pad, my, mts, l);
            my += lh;
        }
    }

    // Buttons: confirm on the left, cancel on the right (when shown).
    const float gap = 12.0f;
    const float by = py + buttonsTop, bh = 44.0f;
    const bool showCancel = confirm_.showCancel;
    const float bw = showCancel ? (pw - pad * 2.0f - gap) * 0.5f : (pw - pad * 2.0f);
    const bool okFocus = (confirm_.focus == 0) || !showCancel;
    const bool cancelFocus = showCancel && (confirm_.focus != 0);

    {
        const float bx = px + pad;
        if (okFocus) c.softShadow(bx, by, bw, bh, 22.0f, 14.0f, 1.5f, alphaOf(danger ? pal_.danger : pal_.accent, 105));
        if (danger) {
            RGBA red = pal_.danger;
            if (okFocus) {
                ui::roundVGrad(c, bx, by, bw, bh, 22.0f, mixc(red, rgb(255, 255, 255), 0.12f), red);
                c.strokeRoundRect(bx + 0.5f, by + 0.5f, bw - 1.0f, bh - 1.0f, 21.5f, okFocus ? 2.0f : 1.0f,
                                  okFocus ? rgb(255, 255, 255) : alphaOf(red, 110));
            } else {
                c.fillRoundRect(bx, by, bw, bh, 22.0f, RGBA{red.r, red.g, red.b, 52});
                c.strokeRoundRect(bx + 0.5f, by + 0.5f, bw - 1.0f, bh - 1.0f, 21.5f, 1.0f, alphaOf(red, 120));
            }
        } else {
            if (okFocus) {
                ui::roundVGrad(c, bx, by, bw, bh, 22.0f, pal_.accent, pal_.accent2);
                c.strokeRoundRect(bx + 0.5f, by + 0.5f, bw - 1.0f, bh - 1.0f, 21.5f, 2.0f, rgba255(255, 255, 255, 150));
            } else {
                c.fillRoundRect(bx, by, bw, bh, 22.0f, alphaOf(pal_.accent, 76));
                c.strokeRoundRect(bx + 0.5f, by + 0.5f, bw - 1.0f, bh - 1.0f, 21.5f, 1.0f, alphaOf(pal_.accent, 150));
            }
        }
        TextStyle bts;
        bts.weight = FontWeight::SemiBold;
        bts.size = 15.0f;
        bts.color = okFocus ? (danger ? rgb(38, 8, 14) : pal_.onAccent)
                            : (danger ? mixc(pal_.danger, rgb(255, 255, 255), 0.30f) : pal_.text);
        textVC(c, bx + bw * 0.5f, by, bh, bts,
               text_.ellipsize(bw - 28.0f, bts, confirm_.confirmLabel.empty() ? tr("Подтвердить", "Confirm") : confirm_.confirmLabel));
        addHit("confirm:ok", bx, by, bw, bh);
    }
    if (showCancel) {
        const float bx = px + pad + bw + gap;
        if (cancelFocus) {
            c.softShadow(bx, by, bw, bh, 22.0f, 12.0f, 1.0f, rgba255(0, 0, 0, 90));
            c.fillRoundRect(bx, by, bw, bh, 22.0f, rgb(240, 243, 250));
            c.strokeRoundRect(bx + 0.5f, by + 0.5f, bw - 1.0f, bh - 1.0f, 21.5f, 2.0f, rgba255(255, 255, 255, 220));
        } else {
            c.fillRoundRect(bx, by, bw, bh, 22.0f, rgba255(255, 255, 255, 26));
            c.strokeRoundRect(bx + 0.5f, by + 0.5f, bw - 1.0f, bh - 1.0f, 21.5f, 1.0f, rgba255(255, 255, 255, 70));
        }
        TextStyle bts;
        bts.weight = FontWeight::SemiBold;
        bts.size = 15.0f;
        bts.color = cancelFocus ? rgb(18, 22, 38) : pal_.text;
        textVC(c, bx + bw * 0.5f, by, bh, bts,
               text_.ellipsize(bw - 28.0f, bts, confirm_.cancelLabel.empty() ? tr("Отмена", "Cancel") : confirm_.cancelLabel));
        addHit("confirm:cancel", bx, by, bw, bh);
    }

    // Focus hints under the buttons? Small caption centered: "A — подтвердить · B — отмена".
    TextStyle hs;
    hs.weight = FontWeight::Regular;
    hs.size = 12.0f;
    hs.color = pal_.textFaint;
    textVC(c, px + pw * 0.5f, by + bh + 6.0f, 18.0f, hs,
           isAlbumPrompt() ? tr("R + A открыть · B отмена", "R + A open · B cancel") :
           showCancel ? (cancelFocus ? tr("A / B — отмена", "A / B — cancel")
                                     : tr("A подтвердить · B отмена", "A confirm · B cancel"))
                      : tr("A или B — закрыть", "A or B — close"));
}

// ---------------------------------------------------------------------------
// Error dialog
// ---------------------------------------------------------------------------

void App::drawErrorOverlay(Canvas &c) {
    drawScrim(c, rgba255(4, 7, 16, 184));
    addHit("overlay:outside", 0, 0, kW, kH);

    const float pw = 580.0f, pad = 34.0f;
    TextStyle tts;
    tts.weight = FontWeight::SemiBold;
    tts.size = 21.0f;
    tts.color = pal_.text;
    TextStyle mts;
    mts.weight = FontWeight::Regular;
    mts.size = 14.0f;
    mts.color = pal_.textDim;
    auto lines = text_.wrap(pw - pad * 2.0f - 20.0f, mts, errorMessage_, 6);
    const float lh = 21.0f;
    const float msgTop = 130.0f;
    const float btnTop = msgTop + static_cast<float>(lines.size()) * lh + 20.0f;
    const float ph = btnTop + 44.0f + 26.0f;
    const float px = (kW - pw) * 0.5f, py = (kH - ph) * 0.5f - 10.0f;
    const float cx = px + pw * 0.5f;

    drawOverlayPanel(c, px, py, pw, ph, 24.0f, rgba255(33, 30, 58, 252), rgba255(14, 14, 30, 252),
                     rgba255(0, 0, 0, 175));
    addHit("swallow", px, py, pw, ph);

    // Warning icon.
    {
        const float ic = px + pw * 0.5f, iy = py + 28.0f + 28.0f;
        c.softShadow(ic - 28.0f, iy - 28.0f, 56.0f, 56.0f, 28.0f, 16.0f, 2.0f, alphaMul(pal_.warning, 0.34f));
        c.fillCircle(ic, iy, 28.0f, alphaOf(pal_.warning, 44));
        c.strokeCircle(ic, iy, 28.0f, 1.4f, alphaOf(pal_.warning, 140));
        drawIcon(c, Icon::Warning, ic, iy, 28.0f, pal_.warning);
    }

    textVC(c, cx, py + 90.0f, 30.0f, tts, text_.ellipsize(pw - pad * 2.0f, tts, errorTitle_.empty() ? tr("Ошибка", "Error") : errorTitle_));

    float my = py + msgTop;
    for (const auto &l : lines) {
        textVC(c, cx, my, lh, mts, l);
        my += lh;
    }

    // "Got it" button.
    {
        const float bw = 190.0f, bh = 44.0f, bx = cx - bw * 0.5f, by = py + btnTop;
        c.softShadow(bx, by, bw, bh, 22.0f, 12.0f, 1.0f, alphaOf(pal_.accent, 85));
        ui::roundVGrad(c, bx, by, bw, bh, 22.0f, pal_.accent, pal_.accent2);
        c.strokeRoundRect(bx + 0.5f, by + 0.5f, bw - 1.0f, bh - 1.0f, 21.5f, 1.0f, rgba255(255, 255, 255, 90));
        TextStyle bts;
        bts.weight = FontWeight::SemiBold;
        bts.size = 15.0f;
        bts.color = pal_.onAccent;
        textVC(c, cx, by, bh, bts, tr("Понятно", "Got it"));
        addHit("error:ok", bx, by, bw, bh);
    }
}

// ---------------------------------------------------------------------------
// Launching overlay
// ---------------------------------------------------------------------------

void App::drawLaunchingOverlay(Canvas &c) {
    c.fillRect(0, 0, kW, kH, rgba255(5, 8, 18, 255));

    const float cx = kW * 0.5f, cy = 322.0f;
    // Soft glow behind the spinner.
    ui::roundGlow(c, cx - 120.0f, cy - 120.0f, 240.0f, 240.0f, 120.0f, cx, cy, 120.0f, alphaOf(pal_.accent, 46));
    c.fillCircle(cx, cy, 46.0f, rgba255(255, 255, 255, 16));
    c.strokeCircle(cx, cy, 46.0f, 1.0f, rgba255(255, 255, 255, 34));
    drawSpinner(c, cx, cy, 32.0f, 8.0f, animTime_ * 5.4f, pal_.accent);

    TextStyle ts;
    ts.weight = FontWeight::SemiBold;
    ts.size = 23.0f;
    ts.color = rgb(255, 255, 255);
    std::string title = launchTitle_.empty() ? std::string(tr("Запуск…", "Launching…")) : launchTitle_;
    textVC(c, cx, 386.0f, 34.0f, ts, text_.ellipsize(860.0f, ts, title));

    TextStyle ls;
    ls.weight = FontWeight::Medium;
    ls.size = 14.0f;
    ls.color = pal_.textDim;
    textVC(c, cx, 424.0f, 22.0f, ls, tr("Запуск…", "Launching…"));

    TextStyle ns;
    ns.weight = FontWeight::Regular;
    ns.size = 13.0f;
    ns.color = pal_.textFaint;
    std::string note = launchType_ == ObjType::Homebrew
                           ? tr("DeskNX закроется и запустит выбранную программу", "DeskNX will close and start the selected app")
                           : tr("Игра запустится через системное меню консоли", "The game will launch through the console system menu");
    textVC(c, cx, 466.0f, 20.0f, ns, note);
}
