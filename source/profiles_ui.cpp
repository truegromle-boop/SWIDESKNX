#include "app.h"
#include "icons.h"
#include "log.h"
#include "ui_draw.h"

#include <algorithm>
#include <cmath>

void App::loadProfiles() {
    profiles_ = platform_.listProfiles();
    if (profiles_.empty()) {
        config_.selectedProfileUid.clear();
        return;
    }
    bool found = false;
    for (const ConsoleProfile &p : profiles_) {
        if (p.uid == config_.selectedProfileUid) {
            found = true;
            break;
        }
    }
    if (!found) {
        const std::string def = platform_.defaultProfileUid();
        if (!def.empty()) config_.selectedProfileUid = def;
        found = false;
        for (const ConsoleProfile &p : profiles_) {
            if (p.uid == config_.selectedProfileUid) {
                found = true;
                break;
            }
        }
        if (!found) config_.selectedProfileUid = profiles_.front().uid;
    }
    LOG_INFO("app: profiles loaded count=%zu selected=%s applies=%d", profiles_.size(),
             config_.selectedProfileUid.c_str(), platform_.profileSelectionApplies() ? 1 : 0);
}

const ConsoleProfile *App::selectedProfile() const {
    for (const ConsoleProfile &p : profiles_) {
        if (p.uid == config_.selectedProfileUid) return &p;
    }
    return nullptr;
}

void App::openProfilePicker() {
    if (profiles_.empty()) {
        loadProfiles();
        if (profiles_.empty()) {
            showToast(tr("Профили консоли недоступны", "Console profiles are unavailable"), 0);
            return;
        }
    }
    profileIndex_ = 0;
    for (int i = 0; i < static_cast<int>(profiles_.size()); ++i) {
        if (profiles_[static_cast<size_t>(i)].uid == config_.selectedProfileUid) {
            profileIndex_ = i;
            break;
        }
    }
    overlay_ = Overlay::Profiles;
    editMode_ = false;
    heldCard_ = -1;
    dirty_ = true;
}

void App::selectProfile(int index) {
    if (index < 0 || index >= static_cast<int>(profiles_.size())) return;
    const ConsoleProfile &p = profiles_[static_cast<size_t>(index)];
    config_.selectedProfileUid = p.uid;
    profileIndex_ = index;
    saveConfig();
    topbarCacheValid_ = false;
    overlay_ = Overlay::None;
    dirty_ = true;
    showToast((ru() ? "Профиль: " : "Profile: ") + p.nickname, 1);
    LOG_INFO("app: profile selected index=%d", index);
}

void App::navigateProfiles(uint32_t p) {
    if (p & Btn::Back) {
        overlay_ = Overlay::None;
        dirty_ = true;
        return;
    }
    if (p & Btn::Confirm) {
        selectProfile(profileIndex_);
        return;
    }
    int dy = (p & Btn::Down ? 1 : 0) - (p & Btn::Up ? 1 : 0);
    if (dy && !profiles_.empty()) {
        const int n = static_cast<int>(profiles_.size());
        profileIndex_ = ((profileIndex_ + dy) % n + n) % n;
        dirty_ = true;
    }
}

void App::drawProfilesOverlay(Canvas &c) {
    c.fillRect(0.0f, 0.0f, kW, kH, pal_.dark ? rgba255(4, 7, 16, 178) : rgba255(10, 16, 30, 96));
    const int rowCount = std::clamp(static_cast<int>(profiles_.size()), 0, 5);
    const bool applies = platform_.profileSelectionApplies();
    const float pw = 640.0f;
    float ph = rowCount == 0 ? 310.0f : (168.0f + static_cast<float>(rowCount) * 74.0f);
    if (rowCount > 0 && !applies) ph += 84.0f; // reserve space for the title-override note
    const float px = (kW - pw) * 0.5f, py = (kH - ph) * 0.5f;
    addHit("profile:outside", 0.0f, 0.0f, kW, kH);
    drawGlass(c, px, py, pw, ph, 28.0f, true, true);
    drawTrafficLights(c, px + 34.0f, py + 35.0f);
    addHit("profile:panel", px, py, pw, ph);

    const float headX = px + (pal_.chrome == ThemeChrome::MacOS ? 96.0f : 30.0f);
    TextStyle ts{FontWeight::SemiBold, 22.0f, pal_.text};
    textVL(c, headX, py + 20.0f, 32.0f, ts, tr("Профили консоли", "Console profiles"));
    TextStyle sub{FontWeight::Regular, 13.5f, pal_.textDim};
    textVL(c, headX, py + 56.0f, 22.0f, sub,
           applies ? tr("Игры запускаются через выбранный профиль",
                        "Games launch with the selected profile")
                   : tr("Выбор сохранится для запуска DeskNX из Галереи",
                        "Your choice is kept for launching DeskNX from the Album"));
    c.fillRect(px + 26.0f, py + 86.0f, pw - 52.0f, 1.0f, pal_.stroke);

    if (profiles_.empty()) {
        TextStyle msg{FontWeight::Medium, 16.0f, pal_.textDim};
        const auto lines = text_.wrap(pw - 120.0f, msg,
                                      tr("Профили недоступны. Проверьте аккаунты в системных настройках консоли.",
                                         "Profiles unavailable. Check accounts in the console system settings."),
                                      3);
        float ly = py + 230.0f;
        for (const std::string &line : lines) {
            textVC(c, px + pw * 0.5f, ly, 28.0f, msg, line);
            ly += 28.0f;
        }
        drawKeyHint(c, px + 30.0f, py + ph - 52.0f, "B", tr("Закрыть", "Close"));
        addHit("profile:close", px + 20.0f, py + ph - 66.0f, 220.0f, 48.0f);
        return;
    }

    const int n = static_cast<int>(profiles_.size());
    const float rowH = 66.0f, gap = 8.0f;
    const float listY = py + 102.0f;
    const int maxRows = std::min(n, 5);
    const int first = std::clamp(profileIndex_ - maxRows / 2, 0, std::max(0, n - maxRows));
    for (int i = 0; i < maxRows && first + i < n; ++i) {
        const int idx = first + i;
        const ConsoleProfile &p = profiles_[static_cast<size_t>(idx)];
        const float ry = listY + static_cast<float>(i) * (rowH + gap);
        const bool sel = (idx == profileIndex_);
        const bool active = (p.uid == config_.selectedProfileUid);
        const bool w98 = pal_.chrome == ThemeChrome::Win98;
        const bool soc = pal_.chrome == ThemeChrome::Socoma;
        const bool lightSel = sel && !pal_.dark && !w98 && !soc;
        RGBA rowFill;
        if (sel) {
            rowFill = w98 ? rgb(0, 0, 128)
                          : (soc ? rgba255(58, 58, 60, 255)
                                 : (lightSel ? pal_.accent : rgba255(48, 58, 100, 215)));
        } else {
            rowFill = w98 ? rgb(223, 223, 223) : (soc ? rgba255(44, 44, 46, 235) : alphaOf(pal_.text, pal_.dark ? 14 : 22));
        }
        c.fillRoundRect(px + 30.0f, ry, pw - 60.0f, rowH, 18.0f, rowFill);
        if (sel) c.strokeRoundRect(px + 30.5f, ry + 0.5f, pw - 61.0f, rowH - 1.0f, 17.5f, 1.8f, pal_.accent);
        const float ax = px + 72.0f, ay = ry + rowH * 0.5f;
        if (p.avatarValid && p.avatar.valid()) {
            c.drawImageCover(p.avatar, ax - 21.0f, ay - 21.0f, 42.0f, 42.0f, 21.0f, 1.0f);
            c.strokeCircle(ax, ay, 21.5f, 1.2f, alphaOf(pal_.text, 60));
        } else {
            ui::roundVGrad(c, ax - 21.0f, ay - 21.0f, 42.0f, 42.0f, 21.0f, pal_.accent, pal_.accent2);
            std::string initial = "?";
            auto cps = utf8Decode(p.nickname);
            if (!cps.empty()) {
                uint32_t cp = cps.front();
                if (cp >= 'a' && cp <= 'z') cp = cp - 'a' + 'A';
                else if (cp >= 0x0430 && cp <= 0x044F) cp = cp - 0x0430 + 0x0410;
                initial = utf8Encode(cp);
            }
            TextStyle its{FontWeight::Bold, 18.0f, pal_.onAccent};
            textVC(c, ax, ay - 13.0f, 26.0f, its, initial);
        }
        const bool selLightText = (sel && w98) || lightSel;
        TextStyle nameTs{FontWeight::SemiBold, 18.0f, selLightText ? rgb(255, 255, 255) : pal_.text};
        textVL(c, px + 112.0f, ry + 8.0f, 26.0f, nameTs, text_.ellipsize(pw - 290.0f, nameTs, p.nickname));
        TextStyle roleTs{FontWeight::Regular, 12.5f,
                        selLightText ? rgba255(238, 245, 255, 224) : pal_.textDim};
        textVL(c, px + 112.0f, ry + 35.0f, 20.0f, roleTs,
               active ? (applies ? tr("Выбран для запуска игр", "Selected for game launches")
                                 : tr("Выбранный профиль", "Selected profile"))
                      : tr("Нажмите A, чтобы выбрать", "Press A to select"));
        if (active) {
            c.fillCircle(px + pw - 68.0f, ay, 14.0f, lightSel ? rgba255(255, 255, 255, 58) : alphaOf(pal_.accent, 230));
            drawIcon(c, Icon::Check, px + pw - 68.0f, ay, 14.0f, lightSel ? rgb(255, 255, 255) : pal_.onAccent);
        }
        addHit("profile:" + std::to_string(idx), px + 30.0f, ry, pw - 60.0f, rowH);
    }

    if (!applies) {
        const float listBottom = listY + static_cast<float>(maxRows) * rowH + static_cast<float>(maxRows - 1) * gap;
        const float nx = px + 30.0f, ny = listBottom + 12.0f, nw = pw - 60.0f, nh = 70.0f;
        c.fillRoundRect(nx, ny, nw, nh, 14.0f, alphaOf(pal_.warning, pal_.dark ? 26 : 36));
        c.strokeRoundRect(nx + 0.5f, ny + 0.5f, nw - 1.0f, nh - 1.0f, 13.5f, 1.2f, alphaOf(pal_.warning, 120));
        drawIcon(c, Icon::Warning, nx + 24.0f, ny + nh * 0.5f, 18.0f, pal_.warning);
        TextStyle note{FontWeight::Regular, 12.0f, pal_.text};
        const auto lines = text_.wrap(nw - 62.0f, note,
                                      tr("DeskNX запущен поверх игры: в этом режиме система не даёт сменить пользователя при запуске. Игра откроется под текущим профилем; выбор применится при запуске DeskNX из «Альбома».",
                                         "DeskNX is running as a title override: in this mode the system does not let launchers pick the user. The game opens under the current profile; your choice applies when DeskNX starts from the Album applet."),
                                      3);
        float ly = ny + (lines.size() == 1 ? 20.0f : (lines.size() == 2 ? 11.0f : 4.0f));
        for (const std::string &line : lines) {
            textVL(c, nx + 44.0f, ly, 17.0f, note, line);
            ly += 17.0f;
        }
    }

    float hx = px + 30.0f;
    const float hy = py + ph - 52.0f;
    drawKeyHint(c, hx, hy, "A", tr("Выбрать", "Select"));
    hx += keyHintWidth("A", tr("Выбрать", "Select")) + 18.0f;
    drawKeyHint(c, hx, hy, "↑↓", tr("Профиль", "Profile"));
    hx += keyHintWidth("↑↓", tr("Профиль", "Profile")) + 18.0f;
    drawKeyHint(c, hx, hy, "B", tr("Закрыть", "Close"));
    addHit("profile:close", px + 20.0f, py + ph - 66.0f, 260.0f, 48.0f);
}
