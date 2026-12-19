// GitHub release updater overlay + settings helpers (serial status text).
#include "app.h"
#include "icons.h"
#include "ui_draw.h"
#include "update_util.h"
#include "version.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {

// "Significant" changes are applied immediately (phase/revision/errors/data
// that change what the dialog means). downloaded/speedBps are progress-only
// and are applied at 20 Hz in pollUpdate() so a fast transfer cannot force a
// full software redraw every 60 Hz frame.
bool updateSnapshotsDiffer(const UpdateSnapshot &a, const UpdateSnapshot &b) {
    return a.phase != b.phase || a.currentVersion != b.currentVersion || a.latestVersion != b.latestVersion ||
           a.releaseUrl != b.releaseUrl || a.notes != b.notes || a.error != b.error || a.errorCode != b.errorCode ||
           a.total != b.total || a.revision != b.revision || a.hasNro != b.hasNro || a.hasNsp != b.hasNsp ||
           a.updateAvailable != b.updateAvailable || a.updatedNro != b.updatedNro || a.updatedNsp != b.updatedNsp ||
           a.updatedHbmenu != b.updatedHbmenu || a.updatedQlaunch != b.updatedQlaunch;
}

bool updateBusy(UpdatePhase p) {
    return p == UpdatePhase::Checking || p == UpdatePhase::Downloading || p == UpdatePhase::Installing;
}

} // namespace

std::string App::updateSettingValue() const {
    if (update_.phase == UpdatePhase::Available ||
        (update_.updateAvailable && !update_.latestVersion.empty())) {
        const std::string label = desknx::update::versionLabel(update_.latestVersion);
        return std::string(tr("Доступно ", "Available ")) + (label.empty() ? update_.latestVersion : label);
    }
    if (update_.phase == UpdatePhase::Done) return tr("Обновлено", "Updated");
    return tr("Проверить", "Check");
}

std::string App::serialStatusValue() const {
    const std::string &disp = sysInfo_.serialDisplay;
    switch (sysInfo_.serialStatus) {
    case desknx::serial::Status::Ok:
        return disp.empty() ? std::string(tr("В порядке", "OK")) : std::string(tr("В порядке · ", "OK · ")) + disp;
    case desknx::serial::Status::Blanked:
        return disp.empty() ? std::string(tr("Затёрт (пусто)", "Blanked (empty)"))
                            : std::string(tr("Затёрт · ", "Blanked · ")) + disp;
    case desknx::serial::Status::Invalid:
        return disp.empty() ? std::string(tr("Некорректный", "Invalid"))
                            : std::string(tr("Некорректный · ", "Invalid · ")) + disp;
    case desknx::serial::Status::Unknown:
    default:
        return tr("Недоступно", "Unavailable");
    }
}

bool App::serialStatusWarn() const {
    return sysInfo_.serialStatus == desknx::serial::Status::Blanked ||
           sysInfo_.serialStatus == desknx::serial::Status::Invalid;
}

std::string App::updateErrorText() const {
    const std::string &code = update_.errorCode;
    if (code == "cancelled") return tr("Обновление отменено", "Update cancelled");
    if (code == "network") return tr("Нет связи с GitHub. Проверьте подключение к сети.", "Could not reach GitHub. Check the network connection.");
    if (code == "timeout") return tr("GitHub не ответил вовремя. Повторите попытку.", "GitHub timed out. Try again.");
    if (code == "rate_limited") return tr("GitHub временно ограничил запросы. Повторите позже.", "GitHub rate limit reached. Try again later.");
    if (code == "http_error") return tr("GitHub вернул ошибку HTTP.", "GitHub returned an HTTP error.");
    if (code == "parse") return tr("Не удалось разобрать ответ GitHub.", "Invalid GitHub release response.");
    if (code == "unsupported_url") return tr("Релиз содержит недопустимую ссылку на файл.", "The release contains an unsupported asset URL.");
    if (code == "too_large") return tr("Файл обновления слишком большой.", "The update file is too large.");
    if (code == "download_failed") return tr("Не удалось скачать файл обновления.", "Could not download the update file.");
    if (code == "size_mismatch") return tr("Размер скачанного файла не совпал.", "Downloaded file size mismatch.");
    if (code == "digest_mismatch") return tr("Контрольная сумма SHA-256 не совпала — файл отклонён.", "SHA-256 digest mismatch — file rejected.");
    if (code == "invalid_nro") return tr("Скачанный NRO повреждён или не является DeskNX.", "Downloaded NRO is invalid or not DeskNX.");
    if (code == "invalid_nsp") return tr("Скачанный NSP повреждён.", "Downloaded NSP is invalid.");
    if (code == "write_failed") return tr("Не удалось записать файлы на SD-карту.", "Could not write files to the SD card.");
    if (code == "worker_start_failed") return tr("Не удалось запустить фоновое обновление.", "Could not start the update worker.");
    if (code == "unsupported") return tr("Обновление недоступно на этой платформе.", "Updates are unavailable on this platform.");
    if (!update_.error.empty()) return update_.error;
    return tr("Не удалось выполнить обновление.", "The update failed.");
}

void App::openUpdateOverlay() {
    overlay_ = Overlay::Update;
    focusArea_ = FocusArea::Content;
    update_ = UpdateSnapshot{};
    update_.currentVersion = DESKNX_VERSION;
    update_.phase = UpdatePhase::Checking;
    platform_.updateCheck();
    update_ = platform_.updatePoll();
    updatePollAccum_ = 0.0f;
    dirty_ = true;
}

void App::closeUpdateOverlay() {
    if (updateBusy(update_.phase)) {
        platform_.updateCancel();
        update_ = platform_.updatePoll();
    }
    updatePollAccum_ = 0.0f;
    overlay_ = Overlay::None;
    dirty_ = true;
}

void App::navigateUpdate(uint32_t p) {
    if (p & (Btn::Back | Btn::Context)) {
        closeUpdateOverlay();
        return;
    }
    if (p & Btn::Confirm) activateUpdateAction();
}

void App::pollUpdate(float dt) {
    if (overlay_ != Overlay::Update) return;
    const UpdateSnapshot snap = platform_.updatePoll();
    if (updateSnapshotsDiffer(snap, update_)) {
        update_ = snap;
        updatePollAccum_ = 0.0f;
        dirty_ = true;
        return;
    }
    if (!updateBusy(update_.phase)) return;
    // Busy spinner/progress refresh at 20 Hz instead of every 60 Hz frame:
    // the full software overlay frame costs ~20-25 ms on Switch, and the old
    // every-frame dirty flag kept the main CPU saturated (and starved the
    // update worker sharing core 0). Input and phase/error changes still
    // redraw immediately.
    updatePollAccum_ += dt;
    if (updatePollAccum_ >= 0.05f) {
        updatePollAccum_ = 0.0f;
        update_ = snap;
        dirty_ = true;
    }
}

void App::activateUpdateAction() {
    switch (update_.phase) {
    case UpdatePhase::Available:
        platform_.updateInstall();
        update_ = platform_.updatePoll();
        updatePollAccum_ = 0.0f;
        dirty_ = true;
        break;
    case UpdatePhase::UpToDate:
        update_.phase = UpdatePhase::Checking;
        platform_.updateCheck();
        update_ = platform_.updatePoll();
        updatePollAccum_ = 0.0f;
        dirty_ = true;
        break;
    case UpdatePhase::Error:
        update_.error.clear();
        update_.errorCode.clear();
        if (update_.updateAvailable) platform_.updateInstall();
        else platform_.updateCheck();
        update_ = platform_.updatePoll();
        updatePollAccum_ = 0.0f;
        dirty_ = true;
        break;
    case UpdatePhase::Done:
        overlay_ = Overlay::None;
        updatePollAccum_ = 0.0f;
        dirty_ = true;
        break;
    default:
        break;
    }
}

void App::drawUpdateOverlay(Canvas &c) {
    RGBA scrim = rgba255(4, 7, 16, 172);
    if (pal_.chrome == ThemeChrome::Win98) scrim = rgba255(0, 0, 0, 118);
    else if (pal_.chrome == ThemeChrome::Socoma) scrim = rgba255(0, 0, 0, 152);
    c.fillRect(0.0f, 0.0f, kW, kH, scrim);
    addHit("update:outside", 0.0f, 0.0f, kW, kH);
    const float pw = 760.0f, ph = 468.0f;
    const float px = (kW - pw) * 0.5f, py = (kH - ph) * 0.5f;
    drawGlass(c, px, py, pw, ph, 28.0f, true, true);
    drawTrafficLights(c, px + 34.0f, py + 33.0f);
    addHit("update:panel", px, py, pw, ph);

    const float headX = px + (pal_.chrome == ThemeChrome::MacOS ? 96.0f : 30.0f);
    TextStyle ts{FontWeight::SemiBold, 22.0f, pal_.text};
    textVL(c, headX, py + 16.0f, 32.0f, ts, tr("Обновление из GitHub", "Update from GitHub"));
    TextStyle sub{FontWeight::Regular, 12.5f, pal_.textDim};
    const std::string curV = desknx::update::versionLabel(DESKNX_VERSION);
    textVL(c, headX, py + 48.0f, 20.0f, sub, std::string("DeskNX ") + curV);
    // Close control (touch).
    c.fillCircle(px + pw - 32.0f, py + 34.0f, 14.0f, alphaOf(pal_.text, pal_.dark ? 22 : 16));
    c.strokeCircle(px + pw - 32.0f, py + 34.0f, 14.0f, 1.0f, pal_.stroke);
    drawIcon(c, Icon::Close, px + pw - 32.0f, py + 34.0f, 12.0f, pal_.textDim);
    addHit("update:close", px + pw - 50.0f, py + 16.0f, 40.0f, 40.0f);
    c.fillRect(px + 26.0f, py + 76.0f, pw - 52.0f, 1.0f, pal_.stroke);

    const float cx = px + pw * 0.5f;
    const float innerW = pw - 120.0f;
    bool showClose = true;
    bool showPrimary = false;
    std::string primaryLabel;
    std::string closeLabel = tr("Закрыть", "Close");

    if (update_.phase == UpdatePhase::Checking || update_.phase == UpdatePhase::Downloading ||
        update_.phase == UpdatePhase::Installing) {
        drawSpinner(c, cx, py + 166.0f, 30.0f, 6.0f, animTime_ * 5.0f, pal_.accent);
        TextStyle sts{FontWeight::SemiBold, 18.0f, pal_.text};
        TextStyle dts{FontWeight::Regular, 13.5f, pal_.textDim};
        if (update_.phase == UpdatePhase::Checking) {
            textVC(c, cx, py + 214.0f, 28.0f, sts, tr("Проверка обновлений…", "Checking for updates…"));
            textVC(c, cx, py + 248.0f, 24.0f, dts, tr("Запрос последнего релиза на GitHub", "Querying GitHub for the latest release"));
        } else if (update_.phase == UpdatePhase::Downloading) {
            const bool verifying = update_.total > 0 && update_.downloaded >= update_.total;
            std::string line;
            if (verifying) {
                line = tr("Проверка файлов…", "Verifying files…");
            } else {
                line = tr("Скачивание обновления…", "Downloading update…");
                if (update_.total > 0) {
                    const int pct = static_cast<int>(std::min<uint64_t>(100, update_.downloaded * 100 / update_.total));
                    line += " " + std::to_string(pct) + "%";
                }
            }
            textVC(c, cx, py + 214.0f, 28.0f, sts, line);
            const float bx = cx - innerW * 0.5f, by = py + 258.0f, bw = innerW, bh = 10.0f;
            c.fillRoundRect(bx, by, bw, bh, 5.0f, alphaOf(pal_.text, pal_.dark ? 28 : 22));
            if (update_.total > 0 && update_.downloaded > 0) {
                const float fillW = std::clamp(static_cast<float>(update_.downloaded) / static_cast<float>(update_.total), 0.0f, 1.0f) * bw;
                c.fillRoundRect(bx, by, std::max(10.0f, fillW), bh, 5.0f, pal_.accent);
            }
            std::string detail;
            if (verifying) {
                detail = formatSize(update_.downloaded);
                if (update_.total > 0) detail += " / " + formatSize(update_.total);
                detail += tr(" · проверка целостности", " · verifying integrity");
            } else if (update_.downloaded == 0) {
                detail = tr("Соединение с GitHub…", "Connecting to GitHub…");
            } else {
                detail = formatSize(update_.downloaded);
                if (update_.total > 0) detail += " / " + formatSize(update_.total);
                if (update_.speedBps > 0) {
                    detail += " · " + formatSize(update_.speedBps) + "/s";
                    if (update_.total > update_.downloaded && update_.speedBps >= 1024) {
                        const uint64_t remSec =
                            (update_.total - update_.downloaded + update_.speedBps - 1) / update_.speedBps;
                        if (remSec < 3600) {
                            if (remSec >= 60) {
                                const uint64_t mins = (remSec + 59) / 60;
                                detail += std::string(" · ~") + std::to_string(mins) + (ru() ? " мин" : " min");
                            } else {
                                detail += std::string(" · ~") + std::to_string(remSec) + (ru() ? " с" : " s");
                            }
                        }
                    }
                }
            }
            textVC(c, cx, py + 282.0f, 22.0f, dts, detail);
        } else {
            textVC(c, cx, py + 214.0f, 28.0f, sts, tr("Установка обновления…", "Installing update…"));
            textVC(c, cx, py + 248.0f, 24.0f, dts,
                   tr("Проверка файлов и запись на SD-карту", "Verifying files and writing to the SD card"));
        }
        primaryLabel.clear();
        showPrimary = false;
        closeLabel = tr("Отмена", "Cancel");
    } else if (update_.phase == UpdatePhase::UpToDate) {
        c.fillCircle(cx, py + 142.0f, 34.0f, alphaOf(pal_.success, 38));
        c.strokeCircle(cx, py + 142.0f, 34.0f, 1.4f, alphaOf(pal_.success, 130));
        drawIcon(c, Icon::Check, cx, py + 142.0f, 30.0f, pal_.success);
        TextStyle sts{FontWeight::SemiBold, 19.0f, pal_.text};
        textVC(c, cx, py + 194.0f, 28.0f, sts, tr("Установлена последняя версия", "You have the latest version"));
        TextStyle dts{FontWeight::Regular, 13.5f, pal_.textDim};
        const std::string latest = desknx::update::versionLabel(update_.latestVersion);
        textVC(c, cx, py + 230.0f, 24.0f, dts,
               std::string("DeskNX ") + curV + (latest.empty() || latest == curV ? "" : " · GitHub: " + latest));
        textVC(c, cx, py + 262.0f, 22.0f, dts, tr("Новых релизов на GitHub нет.", "No newer release on GitHub."));
        showPrimary = true;
        primaryLabel = tr("Проверить снова", "Check again");
    } else if (update_.phase == UpdatePhase::Available) {
        c.fillCircle(cx, py + 136.0f, 34.0f, alphaOf(pal_.accent, 38));
        c.strokeCircle(cx, py + 136.0f, 34.0f, 1.4f, alphaOf(pal_.accent, 130));
        drawIcon(c, Icon::Sparkles, cx, py + 136.0f, 30.0f, pal_.accent);
        TextStyle sts{FontWeight::SemiBold, 19.0f, pal_.text};
        textVC(c, cx, py + 188.0f, 28.0f, sts, tr("Доступно обновление", "Update available"));
        TextStyle ver{FontWeight::SemiBold, 16.0f, pal_.text};
        const std::string latest = desknx::update::versionLabel(update_.latestVersion);
        textVC(c, cx, py + 224.0f, 24.0f, ver, curV + "  →  " + (latest.empty() ? update_.latestVersion : latest));
        TextStyle dts{FontWeight::Regular, 13.0f, pal_.textDim};
        float fy = py + 258.0f;
        if (update_.hasNro) {
            std::string line = "desknx.nro";
            if (update_.total > 0 && !update_.hasNsp) line += " · " + formatSize(update_.total);
            textVC(c, cx, fy, 21.0f, dts, line);
            fy += 20.0f;
        }
        if (update_.hasNsp) {
            textVC(c, cx, fy, 21.0f, dts, "desknx_qlaunch.nsp");
            fy += 20.0f;
        }
        TextStyle note{FontWeight::Regular, 12.5f, pal_.textDim};
        const auto lines = text_.wrap(innerW, note,
                                      platform_.isHomeMenuHost()
                                          ? tr("После установки перезагрузите консоль, чтобы запустить новую версию HOME-меню.",
                                               "After installing, reboot the console to start the new HOME-menu version.")
                                          : tr("После установки закройте DeskNX и запустите его снова, чтобы использовать новую версию.",
                                               "After installing, close DeskNX and start it again to use the new version."),
                                      2);
        float ly = fy + 8.0f;
        for (const std::string &l : lines) {
            textVC(c, cx, ly, 19.0f, note, l);
            ly += 18.0f;
        }
        showPrimary = true;
        primaryLabel = tr("Установить", "Install");
    } else if (update_.phase == UpdatePhase::Error) {
        c.fillCircle(cx, py + 134.0f, 34.0f, alphaOf(pal_.warning, 36));
        c.strokeCircle(cx, py + 134.0f, 34.0f, 1.4f, alphaOf(pal_.warning, 130));
        drawIcon(c, Icon::Warning, cx, py + 134.0f, 32.0f, pal_.warning);
        TextStyle sts{FontWeight::SemiBold, 19.0f, pal_.text};
        textVC(c, cx, py + 186.0f, 28.0f, sts,
               update_.errorCode == "cancelled" ? tr("Обновление отменено", "Update cancelled")
                                                : tr("Не удалось выполнить обновление", "Update failed"));
        TextStyle dts{FontWeight::Regular, 13.5f, pal_.textDim};
        const auto lines = text_.wrap(innerW, dts, updateErrorText(), 3);
        float ly = py + 226.0f;
        for (const std::string &l : lines) {
            textVC(c, cx, ly, 22.0f, dts, l);
            ly += 21.0f;
        }
        if (update_.errorCode != "cancelled") {
            TextStyle note{FontWeight::Regular, 12.2f, pal_.textDim};
            textVC(c, cx, py + 304.0f, 20.0f, note,
                   update_.updateAvailable ? tr("Файлы на SD-карте могли обновиться частично — повторите установку.",
                                                "Files on the SD card may be partially updated — try installing again.")
                                           : tr("Проверьте подключение к сети и повторите проверку.",
                                                "Check the network connection and try checking again."));
        }
        showPrimary = update_.errorCode != "cancelled";
        primaryLabel = tr("Повторить", "Retry");
    } else if (update_.phase == UpdatePhase::Done) {
        c.fillCircle(cx, py + 132.0f, 34.0f, alphaOf(pal_.success, 38));
        c.strokeCircle(cx, py + 132.0f, 34.0f, 1.4f, alphaOf(pal_.success, 130));
        drawIcon(c, Icon::Check, cx, py + 132.0f, 30.0f, pal_.success);
        TextStyle sts{FontWeight::SemiBold, 19.0f, pal_.text};
        textVC(c, cx, py + 184.0f, 28.0f, sts, tr("Обновление установлено", "Update installed"));
        TextStyle dts{FontWeight::Regular, 13.5f, pal_.textDim};
        const std::string latest = desknx::update::versionLabel(update_.latestVersion);
        textVC(c, cx, py + 218.0f, 24.0f, dts,
               std::string("DeskNX ") + (latest.empty() ? curV : latest) + tr(" установлен", " installed"));
        float ly = py + 254.0f;
        auto doneLine = [&](bool flag, const char *ruText, const char *enText) {
            if (!flag) return;
            TextStyle its{FontWeight::Medium, 13.2f, pal_.text};
            textVC(c, cx, ly, 21.0f, its, tr(ruText, enText));
            ly += 21.0f;
        };
        doneLine(update_.updatedNro, "desknx.nro обновлён", "desknx.nro updated");
        doneLine(update_.updatedHbmenu, "hbmenu.nro обновлён", "hbmenu.nro updated");
        doneLine(update_.updatedNsp, "desknx_qlaunch.nsp обновлён", "desknx_qlaunch.nsp updated");
        doneLine(update_.updatedQlaunch, "HOME-меню обновлено", "HOME menu updated");
        TextStyle note{FontWeight::Regular, 12.3f, pal_.textDim};
        const auto lines = text_.wrap(innerW, note,
                                      platform_.isHomeMenuHost()
                                          ? tr("Перезагрузите консоль, чтобы запустить новую версию HOME-меню.",
                                               "Reboot the console to start the new HOME-menu version.")
                                          : tr("Закройте DeskNX и запустите его снова, чтобы использовать новую версию.",
                                               "Close DeskNX and start it again to use the new version."),
                                      2);
        ly = std::max(ly + 6.0f, py + 318.0f);
        for (const std::string &l : lines) {
            textVC(c, cx, ly, 19.0f, note, l);
            ly += 18.0f;
        }
        showPrimary = true;
        primaryLabel = tr("Закрыть", "Close");
        showClose = false;
    } else {
        // Idle placeholder: treat like checking.
        drawSpinner(c, cx, py + 166.0f, 30.0f, 6.0f, animTime_ * 5.0f, pal_.accent);
        showClose = false;
    }

    const float hy = py + ph - 42.0f;
    if (showPrimary) {
        const float bw = 210.0f, bh = 42.0f;
        float bx = showClose ? cx - 116.0f - bw * 0.5f : cx - bw * 0.5f;
        const float by = py + ph - 94.0f;
        ui::roundVGrad(c, bx, by, bw, bh, 21.0f, pal_.accent, pal_.accent2);
        c.strokeRoundRect(bx + 0.5f, by + 0.5f, bw - 1.0f, bh - 1.0f, 20.5f, 1.4f, rgba255(255, 255, 255, 120));
        TextStyle bts{FontWeight::SemiBold, 14.2f, pal_.onAccent};
        textVC(c, bx + bw * 0.5f, by, bh, bts, text_.ellipsize(bw - 24.0f, bts, primaryLabel));
        addHit("update:action", bx, by, bw, bh);
        if (showClose) {
            const float cbx = cx + 116.0f - bw * 0.5f;
            c.fillRoundRect(cbx, by, bw, bh, 21.0f, rgba255(255, 255, 255, 22));
            c.strokeRoundRect(cbx + 0.5f, by + 0.5f, bw - 1.0f, bh - 1.0f, 20.5f, 1.0f, rgba255(255, 255, 255, 70));
            TextStyle cts{FontWeight::SemiBold, 14.2f, pal_.text};
            textVC(c, cbx + bw * 0.5f, by, bh, cts, closeLabel);
            addHit("update:close", cbx, by, bw, bh);
        }
        if (showClose) {
            float hx = px + 30.0f;
            drawKeyHint(c, hx, hy, "A", primaryLabel);
            hx += keyHintWidth("A", primaryLabel) + 16.0f;
            drawKeyHint(c, hx, hy, "B", closeLabel);
        } else {
            drawKeyHint(c, cx - keyHintWidth("A", tr("Закрыть", "Close")) * 0.5f, hy, "A", tr("Закрыть", "Close"));
        }
    } else {
        drawKeyHint(c, cx - keyHintWidth("B", closeLabel) * 0.5f, hy, "B", closeLabel);
    }
}
