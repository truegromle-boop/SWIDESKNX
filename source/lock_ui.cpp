// Lock screen: boot/wake/manual lock with an optional 4..8 press D-pad
// gesture password (salted SHA-256 in config). Each DeskNX theme gets its own
// layout inspired by that platform's account sign-in look, drawn with the
// native software renderer.
#include "app.h"
#include "icons.h"
#include "lock_check.h"
#include "log.h"
#include "ui_draw.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace {

constexpr float kLockIdleSleepSec = 20.0f;

const char *dirArrow(char d) {
    switch (d) {
    case 'U': return "↑";
    case 'D': return "↓";
    case 'L': return "←";
    case 'R': return "→";
    default: return "•";
    }
}

struct LockLayoutColors {
    RGBA ink;
    RGBA dim;
    RGBA keyBg;
    RGBA keyStroke;
    RGBA arrowFill;
    RGBA arrowStroke;
    RGBA arrowInk;
    RGBA empty;
    RGBA emptyStroke;
};

} // namespace

bool App::lockPasswordSet() const {
    return desknx::lock::credentialValid(config_.lockSalt, config_.lockHash,
                                         static_cast<size_t>(std::max(0, config_.lockLength)));
}

void App::lockNow(const char *reason) {
    locked_ = true;
    lockExitActive_ = false;
    lockExitBaseValid_ = false;
    transActive_ = false;
    lockSetup_ = false;
    lockMode_ = LockEntryMode::Unlock;
    lockPresses_.clear();
    lockFirst_.clear();
    lockNote_.clear();
    lockWrong_ = 0.0f;
    lockAnim_ = 0.0f;
    lockIdle_ = 0.0f;
    lockSleepTried_ = false;
    lockTouchArmed_ = false;
    lockSecond_ = -1;
    for (int i = 0; i < 4; ++i) {
        holdTime_[i] = 0.0f;
        nextRepeat_[i] = 0.38f;
    }
    touchTapPending_ = false;
    touchDragging_ = false;
    desktopTouchPending_ = false;
    desktopTouchIndex_ = -1;
    desktopSwipeTracking_ = false;
    desktopSwipeActive_ = false;
    editTouchDrag_ = false;
    editTouchMoved_ = false;
    editTouchTapCandidate_ = false;
    heldCard_ = -1;
    heldOrigDesktop_ = -1;
    LOG_INFO("app: lock screen locked reason=%s", reason ? reason : "manual");
    dirty_ = true;
}

void App::startLockPasswordSetup() {
    locked_ = true;
    lockExitActive_ = false;
    lockExitBaseValid_ = false;
    transActive_ = false;
    lockSetup_ = true;
    lockMode_ = LockEntryMode::Make;
    lockPresses_.clear();
    lockFirst_.clear();
    lockNote_.clear();
    lockWrong_ = 0.0f;
    lockAnim_ = 0.0f;
    lockIdle_ = 0.0f;
    lockSleepTried_ = false;
    lockTouchArmed_ = false;
    lockSecond_ = -1;
    for (int i = 0; i < 4; ++i) {
        holdTime_[i] = 0.0f;
        nextRepeat_[i] = 0.38f;
    }
    touchTapPending_ = false;
    touchDragging_ = false;
    desktopTouchPending_ = false;
    desktopTouchIndex_ = -1;
    desktopSwipeTracking_ = false;
    desktopSwipeActive_ = false;
    editTouchDrag_ = false;
    editTouchMoved_ = false;
    editTouchTapCandidate_ = false;
    heldCard_ = -1;
    heldOrigDesktop_ = -1;
    overlay_ = Overlay::None;
    screen_ = Screen::Settings;
    settingsSection_ = 2;
    settingsRow_ = 9;
    ensureSettingsRowVisible();
    LOG_INFO("app: lock password setup begin");
    dirty_ = true;
}

void App::finishLockSetup() {
    locked_ = false;
    lockSetup_ = false;
    lockMode_ = LockEntryMode::Unlock;
    lockPresses_.clear();
    lockFirst_.clear();
    lockNote_.clear();
    lockWrong_ = 0.0f;
    lockIdle_ = 0.0f;
    lockSleepTried_ = false;
    screen_ = Screen::Settings;
    settingsSection_ = 2;
    settingsRow_ = 9;
    overlay_ = Overlay::None;
    focusArea_ = FocusArea::Content;
    ensureSettingsRowVisible();
    saveConfig();
    flushConfigSave();
    showToast(tr("Пароль установлен", "Password set"), 1);
    LOG_INFO("app: lock password set length=%d", config_.lockLength);
    dirty_ = true;
}

void App::unlockNow(const char *reason) {
    const bool wasSetup = lockSetup_;
    locked_ = false;
    lockSetup_ = false;
    lockMode_ = LockEntryMode::Unlock;
    lockPresses_.clear();
    lockFirst_.clear();
    lockNote_.clear();
    lockWrong_ = 0.0f;
    lockIdle_ = 0.0f;
    lockSleepTried_ = false;
    lockTouchArmed_ = false;
    if (wasSetup) {
        screen_ = Screen::Settings;
        settingsSection_ = 2;
        settingsRow_ = 9;
        overlay_ = Overlay::None;
        focusArea_ = FocusArea::Content;
        ensureSettingsRowVisible();
        LOG_INFO("app: lock password setup cancelled");
    } else {
        LOG_INFO("app: unlocked reason=%s", reason ? reason : "unknown");
    }
    dirty_ = true;
}

void App::toggleLockScreen() {
    config_.lockScreen = !config_.lockScreen;
    saveConfig();
    dirty_ = true;
    LOG_INFO("app: lock screen enabled=%d password=%d", config_.lockScreen ? 1 : 0, lockPasswordSet() ? 1 : 0);
    showToast(config_.lockScreen ? tr("Экран блокировки включён", "Lock screen on")
                                 : tr("Экран блокировки выключен", "Lock screen off"),
              0);
}

void App::clearLockPassword() {
    if (!lockPasswordSet()) {
        showToast(tr("Пароль не задан", "No password is set"), 0);
        return;
    }
    config_.lockSalt.clear();
    config_.lockHash.clear();
    config_.lockLength = 0;
    saveConfig();
    dirty_ = true;
    LOG_INFO("app: lock password cleared");
    showToast(tr("Пароль экрана блокировки сброшен", "Lock-screen password cleared"), 1);
}

void App::pressLockDir(char dir) {
    if (!desknx::lock::isPatternChar(dir)) return;
    lockNote_.clear();
    if (lockMode_ == LockEntryMode::Unlock) {
        if (!lockPasswordSet()) return;
        if (lockPresses_.size() >= static_cast<size_t>(config_.lockLength)) return;
        lockPresses_.push_back(dir);
        dirty_ = true;
        if (lockPresses_.size() == static_cast<size_t>(config_.lockLength)) {
            if (desknx::lock::verify(config_.lockSalt, config_.lockHash,
                                     static_cast<size_t>(config_.lockLength), lockPresses_)) {
                unlockNow("password");
            } else {
                lockWrong_ = 1.0f;
                lockNote_ = tr("Неверный пароль", "Wrong password");
                lockPresses_.clear();
                LOG_INFO("app: lock password wrong");
                dirty_ = true;
            }
        }
    } else if (lockMode_ == LockEntryMode::Make) {
        if (lockPresses_.size() >= desknx::lock::MaxPresses) return;
        lockPresses_.push_back(dir);
        dirty_ = true;
    } else { // Again
        if (lockFirst_.empty() || lockPresses_.size() >= lockFirst_.size()) return;
        lockPresses_.push_back(dir);
        dirty_ = true;
        if (lockPresses_.size() == lockFirst_.size()) {
            if (lockPresses_ == lockFirst_) {
                ++lockSaltCounter_;
                const std::string salt =
                    desknx::lock::makeSalt(platform_.unixTime(), lockSaltCounter_);
                const std::string hash = desknx::lock::hashPattern(salt, lockFirst_);
                config_.lockSalt = salt;
                config_.lockHash = hash;
                config_.lockLength = static_cast<int>(lockFirst_.size());
                config_.lockScreen = true;
                finishLockSetup();
            } else {
                lockWrong_ = 1.0f;
                lockNote_ = tr("Пароли не совпали — введите заново", "Passwords did not match — try again");
                lockMode_ = LockEntryMode::Make;
                lockFirst_.clear();
                lockPresses_.clear();
                LOG_INFO("app: lock password mismatch");
                dirty_ = true;
            }
        }
    }
}

void App::lockConfirmKey() {
    if (!lockSetup_) {
        if (!lockPasswordSet()) unlockNow("confirm");
        return;
    }
    if (lockMode_ == LockEntryMode::Make) {
        if (lockPresses_.size() < desknx::lock::MinPresses) {
            lockWrong_ = 1.0f;
            lockNote_ = tr("Нужно минимум 4 нажатия", "At least 4 presses");
            dirty_ = true;
            return;
        }
        lockFirst_ = lockPresses_;
        lockPresses_.clear();
        lockMode_ = LockEntryMode::Again;
        lockNote_.clear();
        lockWrong_ = 0.0f;
        dirty_ = true;
    }
}

void App::lockBackKey() {
    if (lockSetup_) {
        if (lockPresses_.empty()) {
            unlockNow("setup-cancel");
            return;
        }
        lockPresses_.clear();
        lockNote_.clear();
        lockWrong_ = 0.0f;
        dirty_ = true;
        return;
    }
    if (!lockPasswordSet()) return;
    if (!lockPresses_.empty()) {
        lockPresses_.clear();
        lockNote_.clear();
        lockWrong_ = 0.0f;
        dirty_ = true;
    }
}

bool App::handleLockAction(const std::string &action) {
    lockIdle_ = 0.0f;
    lockSleepTried_ = false;
    if (action == "unlock") {
        if (!lockPasswordSet() && !lockSetup_) unlockNow("tap");
        return true;
    }
    if (action == "ok") {
        lockConfirmKey();
        return true;
    }
    if (action == "back") {
        lockBackKey();
        return true;
    }
    if (action.rfind("dir:", 0) == 0 && action.size() == 5) {
        pressLockDir(action[4]);
        return true;
    }
    return true;
}

void App::updateLock(float dt, const RawInput &input, bool swallowInput) {
    const float animDur = (config_.animations && !config_.reduceMotion) ? 0.34f : 0.01f;
    lockAnim_ = std::min(1.0f, lockAnim_ + dt / animDur);
    if (lockWrong_ > 0.0f) lockWrong_ = std::max(0.0f, lockWrong_ - dt);
    if (now_.second != lockSecond_) {
        lockSecond_ = now_.second;
        dirty_ = true;
    }
    if (lockAnim_ < 1.0f || lockWrong_ > 0.0f) dirty_ = true;
    if (!lockSetup_) {
        lockIdle_ += dt;
        if (lockIdle_ >= kLockIdleSleepSec && !lockSleepTried_) {
            lockSleepTried_ = true;
            LOG_INFO("app: lock screen idle auto-sleep");
            if (!platform_.requestSleep()) LOG_INFO("app: sleep request not supported here");
        }
    }
    // Edge-only button input: holding a D-pad direction must insert exactly one
    // password press (addNav would repeat after 0.38 s). On a lifecycle swallow
    // frame (e.g. the wake frame that re-locks) stale held buttons are ignored,
    // but prevHeld_ is still synchronised; touchDown is always armed below so a
    // fresh tap that starts on the wake frame still unlocks on its touchUp.
    const uint32_t rawPressed = input.held & ~prevHeld_;
    prevHeld_ = input.held;
    const uint32_t pressed = swallowInput ? 0u : rawPressed;
    // Default lock screen without a password: any pressed button unlocks, in
    // addition to tapping anywhere on the screen.
    if (!lockSetup_ && !lockPasswordSet() && pressed != 0) {
        unlockNow("button");
        return;
    }
    bool activity = false;
    const struct {
        uint32_t bit;
        char dir;
    } dirs[] = {{Btn::Up, 'U'}, {Btn::Down, 'D'}, {Btn::Left, 'L'}, {Btn::Right, 'R'}};
    for (const auto &d : dirs) {
        if (pressed & d.bit) {
            pressLockDir(d.dir);
            activity = true;
        }
    }
    if (pressed & Btn::Confirm) {
        lockConfirmKey();
        activity = true;
    }
    if (pressed & Btn::Back) {
        lockBackKey();
        activity = true;
    }
    if (input.touchDown) {
        // A finger that is newly down on the wake frame is fresh input: arm the
        // tap so its release next frame can unlock. A finger already resting on
        // the screen through sleep only produces touchHeld (no touchDown) and
        // therefore never arms an unlock.
        lockTouchArmed_ = true;
        activity = true;
    }
    if (input.touchHeld) activity = true;
    if (input.touchUp) {
        const bool armed = lockTouchArmed_;
        lockTouchArmed_ = false;
        if (armed) {
            activity = true;
            const bool handled = handleTap(input.touchX, input.touchY);
            if (!handled && !lockSetup_ && !lockPasswordSet()) unlockNow("tap");
        }
    }
    if (activity) {
        lockIdle_ = 0.0f;
        lockSleepTried_ = false;
    }
}

void App::drawLockBackdrop(Canvas &c, const std::string &wpId) {
    const std::string key = wpId + "|" + config_.theme + (config_.wallpaperEffects ? "|fx" : "|plain");
    if (!lockBgCacheValid_ || lockBgCache_.w != c.w || lockBgCache_.h != c.h || lockBgKey_ != key) {
        lockBgCache_.resize(c.w, c.h);
        drawWallpaper(lockBgCache_, wpId, 0, 0, static_cast<float>(c.w), static_cast<float>(c.h), 1.0f);
        lockBgKey_ = key;
        lockBgCacheValid_ = true;
    }
    if (lockBgCache_.px.size() == c.px.size())
        std::memcpy(c.px.data(), lockBgCache_.px.data(), c.px.size() * sizeof(RGBA));
}

void App::drawLockAvatar(Canvas &c, float cx, float cy, float r, RGBA fallbackA, RGBA fallbackB, bool ring,
                         RGBA ringCol) {
    const ConsoleProfile *p = selectedProfile();
    if (p && p->avatarValid && p->avatar.valid()) {
        c.drawImageCover(p->avatar, cx - r, cy - r, r * 2.0f, r * 2.0f, r, 1.0f);
    } else {
        c.fillCircle(cx, cy, r, fallbackA);
        c.fillCircle(cx + r * 0.2f, cy + r * 0.15f, r * 0.78f, fallbackB);
        std::string initial = "?";
        if (p) {
            auto cps = utf8Decode(p->nickname);
            if (!cps.empty()) {
                uint32_t cp = cps.front();
                if (cp >= 'a' && cp <= 'z') cp = cp - 'a' + 'A';
                else if (cp >= 0x0430 && cp <= 0x044F) cp = cp - 0x0430 + 0x0410;
                initial = utf8Encode(cp);
            }
        }
        TextStyle its{FontWeight::Bold, std::max(16.0f, r * 0.62f), rgb(255, 255, 255)};
        textVC(c, cx, cy - r * 0.55f, r * 1.1f, its, initial);
    }
    c.strokeCircle(cx, cy, r + 0.8f, ring ? 2.4f : 1.2f, ring ? ringCol : rgba255(255, 255, 255, 80));
}

void App::drawLockScreen(Canvas &c) {
    const ThemeChrome chrome = pal_.chrome;
    std::string wpId = "aurora";
    if (!config_.desktops.empty()) {
        const int di = std::clamp(config_.activeDesktop, 0, static_cast<int>(config_.desktops.size()) - 1);
        wpId = config_.desktops[static_cast<size_t>(di)].wallpaper;
    } else {
        wpId = config_.theme;
        if (wpId == "sunset") wpId = "dusk";
        else if (wpId == "mint") wpId = "forest";
    }
    const float anim = config_.animations && !config_.reduceMotion ? ui::easeOutCubic(lockAnim_) : 1.0f;
    const float rise = (1.0f - anim) * 18.0f;
    const float shake = lockWrong_ > 0.0f ? std::sin(lockWrong_ * 34.0f) * 9.0f * lockWrong_ : 0.0f;
    const bool hasPassword = lockPasswordSet();
    const bool wrong = lockWrong_ > 0.0f && !lockNote_.empty();

    const ConsoleProfile *profile = selectedProfile();
    const std::string name =
        profile ? profile->nickname : (sysInfo_.nicknameKnown && !sysInfo_.nickname.empty() ? sysInfo_.nickname : "DeskNX");
    const std::string timeStr = formatTime(now_, false);
    const std::string dateStr = formatDateLong(now_);
    const std::string battStr = sysInfo_.batteryKnown ? (std::to_string(sysInfo_.batteryPercent) + "%") : "--";

    std::string prompt, hint;
    if (lockSetup_) {
        if (lockMode_ == LockEntryMode::Make)
            prompt = wrong ? lockNote_ : tr("Придумайте пароль", "Create a password");
        else
            prompt = wrong ? lockNote_ : tr("Повторите пароль", "Repeat the password");
        hint = tr("Стрелки D-Pad: 4–8 нажатий · A — готово · B — отмена",
                  "D-pad arrows: 4–8 presses · A — done · B — cancel");
    } else if (hasPassword) {
        prompt = wrong ? lockNote_ : tr("Введите пароль", "Enter password");
        hint = tr("Стрелки D-Pad · B — стереть", "D-pad arrows · B — clear");
    } else {
        prompt = tr("Нажмите на экран или любую кнопку", "Tap the screen or press any button");
        hint = tr("Экран блокировки DeskNX", "DeskNX lock screen");
    }

    auto drawPips = [&](Canvas &c, float cx, float cy, RGBA fill, RGBA ink, RGBA emptyFill, RGBA emptyStroke,
                        float alpha = 1.0f) {
        uint32_t slots = 4;
        if (lockMode_ == LockEntryMode::Again)
            slots = static_cast<uint32_t>(std::max<size_t>(1, lockFirst_.size()));
        else if (lockSetup_)
            slots = static_cast<uint32_t>(std::max<size_t>(desknx::lock::MinPresses, lockPresses_.size()));
        else if (hasPassword)
            slots = static_cast<uint32_t>(std::max(4, config_.lockLength));
        slots = std::clamp(slots, 4u, static_cast<uint32_t>(desknx::lock::MaxPresses));
        const float sw = 36.0f, sh = 34.0f, gap = 8.0f;
        const float total = static_cast<float>(slots) * sw + static_cast<float>(slots - 1) * gap;
        float x = cx - total * 0.5f + shake;
        for (uint32_t i = 0; i < slots; ++i) {
            const bool filled = i < lockPresses_.size();
            if (filled) {
                c.fillRoundRect(x, cy - sh * 0.5f, sw, sh, 11.0f, fade(fill, alpha));
                c.strokeRoundRect(x + 0.5f, cy - sh * 0.5f + 0.5f, sw - 1.0f, sh - 1.0f, 10.5f, 1.2f,
                                  fade(rgba255(255, 255, 255, 90), alpha));
                TextStyle ats{FontWeight::Bold, 17.0f, fade(ink, alpha)};
                textVC(c, x + sw * 0.5f, cy - sh * 0.5f, sh, ats, dirArrow(lockPresses_[i]));
            } else {
                c.fillRoundRect(x, cy - sh * 0.5f, sw, sh, 11.0f, fade(emptyFill, alpha));
                c.strokeRoundRect(x + 0.5f, cy - sh * 0.5f + 0.5f, sw - 1.0f, sh - 1.0f, 10.5f, 1.2f,
                                  fade(emptyStroke, alpha));
                c.fillCircle(x + sw * 0.5f, cy, 4.0f, fade(emptyStroke, alpha));
            }
            x += sw + gap;
        }
    };

    auto drawArrowPad = [&](Canvas &c, float cx, float cy, const LockLayoutColors &col, float alpha = 1.0f) {
        const float bw = 50.0f, bh = 40.0f, gap = 8.0f;
        const float total = 4.0f * bw + 3.0f * gap;
        float x = cx - total * 0.5f + shake;
        const char dirs[4] = {'U', 'D', 'L', 'R'};
        for (int i = 0; i < 4; ++i) {
            c.fillRoundRect(x, cy - bh * 0.5f, bw, bh, 12.0f, fade(col.arrowFill, alpha));
            c.strokeRoundRect(x + 0.5f, cy - bh * 0.5f + 0.5f, bw - 1.0f, bh - 1.0f, 11.5f, 1.2f,
                              fade(col.arrowStroke, alpha));
            TextStyle ats{FontWeight::Bold, 17.0f, fade(col.arrowInk, alpha)};
            textVC(c, x + bw * 0.5f, cy - bh * 0.5f, bh, ats, dirArrow(dirs[i]));
            addHit(std::string("lock:dir:") + dirs[i], x, cy - bh * 0.5f, bw, bh);
            x += bw + gap;
        }
    };

    auto drawKey = [&](Canvas &c, float &x, float y, const std::string &key, const std::string &label, RGBA keyBg,
                       RGBA keyStroke, RGBA keyInk, RGBA labelInk) {
        TextStyle ks{FontWeight::Bold, 10.4f, keyInk};
        const float kw = std::max(24.0f, text_.width(ks, key) + 14.0f);
        c.fillRoundRect(x, y, kw, 22.0f, 6.0f, keyBg);
        c.strokeRoundRect(x + 0.5f, y + 0.5f, kw - 1.0f, 21.0f, 5.5f, 1.0f, keyStroke);
        textVC(c, x + kw * 0.5f, y, 22.0f, ks, key);
        TextStyle ls{FontWeight::Medium, 12.2f, labelInk};
        textVL(c, x + kw + 6.0f, y, 22.0f, ls, label);
        x += kw + 6.0f + text_.width(ls, label) + 16.0f;
    };

    auto drawHintLine = [&](Canvas &c, float centerX, float y, RGBA keyBg, RGBA keyStroke, RGBA keyInk,
                            RGBA labelInk) {
        // Measure and draw centered.
        struct Item { std::string key, label; };
        std::vector<Item> items;
        if (lockSetup_) {
            items.push_back({"A", tr("Готово", "Done")});
            items.push_back({"B", tr("Отмена", "Cancel")});
        } else if (hasPassword) {
            items.push_back({"D-Pad", tr("Ввод", "Enter")});
            items.push_back({"B", tr("Стереть", "Clear")});
        } else {
            items.push_back({tr("Любая", "Any"), tr("кнопка / тап", "button / tap")});
        }
        TextStyle ks{FontWeight::Bold, 10.4f, keyInk};
        TextStyle ls{FontWeight::Medium, 12.2f, labelInk};
        float total = 0.0f;
        for (const auto &it : items) {
            const float kw = std::max(24.0f, text_.width(ks, it.key) + 14.0f);
            total += kw + 6.0f + text_.width(ls, it.label) + 16.0f;
        }
        total -= 16.0f;
        float x = centerX - total * 0.5f;
        for (const auto &it : items) {
            const float startX = x;
            const float kw = std::max(24.0f, text_.width(ks, it.key) + 14.0f);
            const float itemW = kw + 6.0f + text_.width(ls, it.label);
            drawKey(c, x, y, it.key, it.label, keyBg, keyStroke, keyInk, labelInk);
            std::string action;
            if (it.key == "A") action = lockSetup_ ? "ok" : "unlock";
            else if (it.key == "B") action = "back";
            if (!action.empty()) addHit("lock:" + action, startX - 4.0f, y - 6.0f, itemW + 8.0f, 34.0f);
        }
    };

    auto drawPrimary = [&](Canvas &c, float x, float y, float w, float h, const std::string &label,
                           const std::string &action, RGBA a, RGBA b, RGBA ink, RGBA stroke, bool gradient) {
        if (gradient) ui::roundVGrad(c, x, y, w, h, h * 0.5f, a, b);
        else c.fillRoundRect(x, y, w, h, h * 0.5f, a);
        c.strokeRoundRect(x + 0.5f, y + 0.5f, w - 1.0f, h - 1.0f, h * 0.5f - 0.5f, 1.2f, stroke);
        TextStyle ts{FontWeight::SemiBold, 14.2f, ink};
        textVC(c, x + w * 0.5f, y, h, ts, text_.ellipsize(w - 24.0f, ts, label));
        addHit("lock:" + action, x, y, w, h);
    };

    auto drawSecondary = [&](Canvas &c, float x, float y, float w, float h, const std::string &label,
                             const std::string &action, RGBA fill, RGBA stroke, RGBA ink) {
        c.fillRoundRect(x, y, w, h, h * 0.5f, fill);
        c.strokeRoundRect(x + 0.5f, y + 0.5f, w - 1.0f, h - 1.0f, h * 0.5f - 0.5f, 1.2f, stroke);
        TextStyle ts{FontWeight::SemiBold, 13.6f, ink};
        textVC(c, x + w * 0.5f, y, h, ts, text_.ellipsize(w - 20.0f, ts, label));
        addHit("lock:" + action, x, y, w, h);
    };

    auto drawWinButton = [&](Canvas &c, float x, float y, float w, float h, const std::string &label,
                             const std::string &action, bool primary) {
        c.fillRect(x, y, w, h, rgb(192, 192, 192));
        c.fillRect(x, y, w, 2.0f, rgb(255, 255, 255));
        c.fillRect(x, y, 2.0f, h, rgb(255, 255, 255));
        c.fillRect(x, y + h - 2.0f, w, 2.0f, rgb(64, 64, 64));
        c.fillRect(x + w - 2.0f, y, 2.0f, h, rgb(64, 64, 64));
        c.fillRect(x + 2.0f, y + 2.0f, w - 4.0f, 1.0f, rgb(223, 223, 223));
        c.fillRect(x + 2.0f, y + 2.0f, 1.0f, h - 4.0f, rgb(223, 223, 223));
        c.fillRect(x + 2.0f, y + h - 3.0f, w - 4.0f, 1.0f, rgb(128, 128, 128));
        c.fillRect(x + w - 3.0f, y + 2.0f, 1.0f, h - 4.0f, rgb(128, 128, 128));
        if (primary) c.strokeRoundRect(x + 2.5f, y + 2.5f, w - 5.0f, h - 5.0f, 0.0f, 2.0f, rgb(0, 0, 110));
        TextStyle ts{FontWeight::SemiBold, 13.0f, rgb(0, 0, 0)};
        textVC(c, x + w * 0.5f, y, h, ts, label);
        addHit("lock:" + action, x, y, w, h);
    };

    // ------------------------------------------------------------------ Glass
    if (chrome == ThemeChrome::Glass) {
        drawLockBackdrop(c, wpId);
        c.fillVGradient(0, 0, kW, kH, rgba255(5, 8, 22, 135), rgba255(5, 8, 22, 205));
        c.fillCircle(140, 120, 330, rgba255(79, 227, 193, 16));
        // Left: clock, date, battery, brand.
        TextStyle brand{FontWeight::SemiBold, 13.0f, rgba255(255, 255, 255, 185)};
        c.fillCircle(112.0f, 78.0f, 14.0f, alphaOf(pal_.accent, 60));
        c.strokeCircle(112.0f, 78.0f, 14.0f, 1.2f, alphaOf(pal_.accent, 150));
        drawIcon(c, Icon::Moon, 112.0f, 78.0f, 14.0f, pal_.accent);
        textVL(c, 134.0f, 64.0f, 28.0f, brand, "DeskNX");
        TextStyle cts{FontWeight::Bold, 96.0f, rgb(255, 255, 255)};
        textVL(c, 96.0f, 132.0f + rise, 112.0f, cts, timeStr);
        TextStyle dts{FontWeight::Medium, 21.0f, rgba255(235, 240, 255, 185)};
        textVL(c, 102.0f, 248.0f + rise, 30.0f, dts, dateStr);
        c.fillRoundRect(102.0f, 304.0f + rise, 150.0f, 40.0f, 20.0f, rgba255(255, 255, 255, 22));
        c.strokeRoundRect(102.5f, 304.5f + rise, 149.0f, 39.0f, 19.5f, 1.0f, rgba255(255, 255, 255, 54));
        drawBatteryGlyph(c, 120.0f, 324.0f + rise, 0.95f, sysInfo_.batteryKnown, sysInfo_.batteryPercent,
                         sysInfo_.charging);
        TextStyle bts{FontWeight::SemiBold, 13.5f, rgba255(255, 255, 255, 210)};
        textVL(c, 176.0f, 314.0f + rise, 20.0f, bts, battStr);

        // Right: frosted account card.
        const float cw = 410.0f, ch = 540.0f, cx = kW - 96.0f - cw, cy = (kH - ch) * 0.5f + rise;
        drawGlass(c, cx, cy, cw, ch, 28.0f, true, true);
        drawLockAvatar(c, cx + cw * 0.5f, cy + 92.0f, 54.0f, pal_.accent, pal_.accent2, true, alphaOf(pal_.accent, 190));
        TextStyle nts{FontWeight::SemiBold, 20.0f, pal_.text};
        textVC(c, cx + cw * 0.5f, cy + 158.0f, 28.0f, nts, text_.ellipsize(cw - 60.0f, nts, name));
        TextStyle sts{FontWeight::Regular, 12.5f, pal_.textDim};
        textVC(c, cx + cw * 0.5f, cy + 186.0f, 22.0f, sts,
               hasPassword ? tr("Вход в DeskNX", "Sign in to DeskNX")
                           : tr("Экран блокировки DeskNX", "DeskNX lock screen"));
        const LockLayoutColors col{rgb(255, 255, 255), pal_.textDim, alphaOf(pal_.text, pal_.dark ? 24 : 18),
                                   alphaOf(pal_.text, 60), alphaOf(pal_.accent, 235), alphaOf(pal_.accent, 180),
                                   pal_.onAccent, alphaOf(pal_.text, 16), alphaOf(pal_.text, 56)};
        if (hasPassword || lockSetup_) {
            drawPips(c, cx + cw * 0.5f, cy + 248.0f, pal_.accent, pal_.onAccent, col.empty, col.emptyStroke);
            TextStyle pts{FontWeight::Medium, 13.5f, wrong ? pal_.danger : pal_.text};
            textVC(c, cx + cw * 0.5f, cy + 278.0f, 24.0f, pts, text_.ellipsize(cw - 50.0f, pts, prompt));
            drawArrowPad(c, cx + cw * 0.5f, cy + 352.0f, col);
            if (lockSetup_) {
                drawSecondary(c, cx + 44.0f, cy + 408.0f, 150.0f, 42.0f, tr("Отмена", "Cancel"), "back",
                              rgba255(255, 255, 255, 22), rgba255(255, 255, 255, 64), pal_.text);
                drawPrimary(c, cx + cw - 44.0f - 150.0f, cy + 408.0f, 150.0f, 42.0f, tr("Готово", "Done"), "ok",
                            pal_.accent, pal_.accent2, pal_.onAccent, rgba255(255, 255, 255, 120), true);
            }
        } else {
            drawPrimary(c, cx + cw * 0.5f - 110.0f, cy + 248.0f, 220.0f, 46.0f, tr("Войти", "Sign in"), "unlock",
                        pal_.accent, pal_.accent2, pal_.onAccent, rgba255(255, 255, 255, 120), true);
            TextStyle pts{FontWeight::Regular, 12.8f, pal_.textDim};
            textVC(c, cx + cw * 0.5f, cy + 318.0f, 22.0f, pts, prompt);
        }
        TextStyle hts{FontWeight::Regular, 11.5f, pal_.textFaint};
        textVC(c, cx + cw * 0.5f, cy + ch - 34.0f, 20.0f, hts, text_.ellipsize(cw - 44.0f, hts, hint));
        drawHintLine(c, cx + cw * 0.5f, cy + ch - 68.0f, alphaOf(pal_.text, 22), pal_.stroke, pal_.text, pal_.textDim);
        return;
    }

    // ------------------------------------------------------------------ macOS
    if (chrome == ThemeChrome::MacOS) {
        drawLockBackdrop(c, wpId);
        c.fillVGradient(0, 0, kW, kH, rgba255(10, 14, 30, 118), rgba255(4, 6, 14, 178));
        // Menu bar.
        c.fillRect(0, 0, kW, 36.0f, rgba255(255, 255, 255, 28));
        TextStyle mts{FontWeight::SemiBold, 13.0f, rgb(255, 255, 255)};
        textVL(c, 24.0f, 7.0f, 22.0f, mts, "DeskNX");
        textVR(c, kW - 24.0f, 7.0f, 22.0f, mts, timeStr + "  ·  " + battStr);
        const float cx = kW * 0.5f + shake;
        drawLockAvatar(c, cx, 196.0f + rise, 64.0f, rgb(86, 146, 255), rgb(244, 153, 196), true,
                       rgba255(255, 255, 255, 150));
        TextStyle nts{FontWeight::SemiBold, 26.0f, rgb(255, 255, 255)};
        textVC(c, cx, 284.0f + rise, 36.0f, nts, text_.ellipsize(600.0f, nts, name));
        const LockLayoutColors col{rgb(255, 255, 255), rgba255(255, 255, 255, 190), rgba255(255, 255, 255, 36),
                                   rgba255(255, 255, 255, 95), rgba255(255, 255, 255, 52), rgba255(255, 255, 255, 105),
                                   rgb(255, 255, 255), rgba255(255, 255, 255, 22), rgba255(255, 255, 255, 80)};
        if (hasPassword || lockSetup_) {
            const float fx = cx - 190.0f, fy = 352.0f + rise, fw = 380.0f, fh = 54.0f;
            c.fillRoundRect(fx, fy, fw, fh, fh * 0.5f, rgba255(255, 255, 255, 42));
            c.strokeRoundRect(fx + 0.5f, fy + 0.5f, fw - 1.0f, fh - 1.0f, fh * 0.5f - 0.5f, 1.2f,
                              rgba255(255, 255, 255, 110));
            drawPips(c, cx, fy + fh * 0.5f, pal_.accent, rgb(255, 255, 255), col.empty, col.emptyStroke);
            TextStyle pts{FontWeight::Medium, 14.0f, wrong ? rgb(255, 138, 128) : rgba255(255, 255, 255, 224)};
            textVC(c, cx, 420.0f + rise, 24.0f, pts, text_.ellipsize(680.0f, pts, prompt));
            drawArrowPad(c, cx, 486.0f + rise, col);
            if (lockSetup_) {
                drawSecondary(c, cx - 178.0f, 534.0f + rise, 168.0f, 42.0f, tr("Отмена", "Cancel"), "back",
                              rgba255(255, 255, 255, 44), rgba255(255, 255, 255, 100), rgb(255, 255, 255));
                drawPrimary(c, cx + 10.0f, 534.0f + rise, 168.0f, 42.0f, tr("Готово", "Done"), "ok", pal_.accent,
                            pal_.accent2, pal_.onAccent, rgba255(255, 255, 255, 170), true);
            }
        } else {
            TextStyle pts{FontWeight::Medium, 15.0f, rgba255(255, 255, 255, 214)};
            textVC(c, cx, 360.0f + rise, 26.0f, pts, prompt);
            drawPrimary(c, cx - 120.0f, 412.0f + rise, 240.0f, 48.0f, tr("Войти", "Sign in"), "unlock", pal_.accent,
                        pal_.accent2, pal_.onAccent, rgba255(255, 255, 255, 150), true);
        }
        TextStyle hts{FontWeight::Regular, 11.8f, rgba255(255, 255, 255, 165)};
        textVC(c, cx, 664.0f, 20.0f, hts, text_.ellipsize(760.0f, hts, hint));
        drawHintLine(c, kW * 0.5f, 686.0f, rgba255(255, 255, 255, 46), rgba255(255, 255, 255, 100), rgb(255, 255, 255),
                     rgba255(255, 255, 255, 205));
        return;
    }

    // ------------------------------------------------------------------ SOCOMA
    if (chrome == ThemeChrome::Socoma) {
        drawLockBackdrop(c, wpId);
        c.fillVGradient(0, 0, kW, kH, rgba255(0, 0, 0, 165), rgba255(0, 0, 0, 215));
        TextStyle dts{FontWeight::Medium, 19.0f, rgba255(255, 255, 255, 175)};
        textVC(c, kW * 0.5f, 66.0f + rise, 28.0f, dts, dateStr);
        TextStyle cts{FontWeight::Bold, 80.0f, rgb(255, 255, 255)};
        textVC(c, kW * 0.5f, 96.0f + rise, 96.0f, cts, timeStr);
        c.fillRoundRect(kW - 154.0f, 54.0f, 118.0f, 38.0f, 19.0f, rgba255(255, 255, 255, 22));
        c.strokeRoundRect(kW - 153.5f, 54.5f, 117.0f, 37.0f, 18.5f, 1.0f, rgba255(255, 255, 255, 52));
        drawBatteryGlyph(c, kW - 136.0f, 73.0f, 0.88f, sysInfo_.batteryKnown, sysInfo_.batteryPercent, sysInfo_.charging);
        TextStyle bts{FontWeight::SemiBold, 13.0f, rgba255(255, 255, 255, 220)};
        textVL(c, kW - 82.0f, 63.0f, 20.0f, bts, battStr);

        const float cw = 520.0f, ch = 384.0f;
        const float cx = (kW - cw) * 0.5f + shake, cy = 288.0f + rise;
        drawGlass(c, cx, cy, cw, ch, 32.0f, true, true);
        const float mcx = cx + cw * 0.5f;
        drawLockAvatar(c, mcx, cy + 48.0f, 44.0f, pal_.accent, pal_.accent2, true, alphaOf(pal_.accent, 200));
        TextStyle nts{FontWeight::SemiBold, 20.0f, pal_.text};
        textVC(c, mcx, cy + 98.0f, 28.0f, nts, text_.ellipsize(cw - 60.0f, nts, name));
        const LockLayoutColors col{pal_.accent, pal_.textDim, alphaOf(pal_.text, 24), alphaOf(pal_.text, 64),
                                   rgba255(255, 255, 255, 36), rgba255(255, 255, 255, 95), pal_.text,
                                   rgba255(255, 255, 255, 18), rgba255(255, 255, 255, 60)};
        if (hasPassword || lockSetup_) {
            drawPips(c, mcx, cy + 150.0f, pal_.accent, pal_.onAccent, col.empty, col.emptyStroke);
            TextStyle pts{FontWeight::Medium, 13.5f, wrong ? pal_.danger : pal_.textDim};
            textVC(c, mcx, cy + 180.0f, 24.0f, pts, text_.ellipsize(cw - 48.0f, pts, prompt));
            drawArrowPad(c, mcx, cy + 238.0f, col);
            if (lockSetup_) {
                drawSecondary(c, mcx - 190.0f, cy + 288.0f, 180.0f, 42.0f, tr("Отмена", "Cancel"), "back",
                              rgba255(255, 255, 255, 24), rgba255(255, 255, 255, 70), pal_.text);
                drawPrimary(c, mcx + 10.0f, cy + 288.0f, 180.0f, 42.0f, tr("Готово", "Done"), "ok", pal_.accent,
                            pal_.accent2, pal_.onAccent, rgba255(255, 255, 255, 110), false);
            }
        } else {
            drawPrimary(c, mcx - 110.0f, cy + 146.0f, 220.0f, 46.0f, tr("Войти", "Sign in"), "unlock", pal_.accent,
                        pal_.accent2, pal_.onAccent, rgba255(255, 255, 255, 100), false);
            TextStyle pts{FontWeight::Regular, 13.0f, pal_.textDim};
            textVC(c, mcx, cy + 210.0f, 24.0f, pts, prompt);
        }
        drawHintLine(c, kW * 0.5f, 690.0f, rgba255(255, 255, 255, 26), rgba255(255, 255, 255, 66), rgb(255, 255, 255),
                     rgba255(255, 255, 255, 190));
        return;
    }

    // ------------------------------------------------------------------ Win98
    if (chrome == ThemeChrome::Win98) {
        drawLockBackdrop(c, wpId);
        c.fillRect(0, 0, kW, kH, rgba255(0, 0, 0, 70));
        // Taskbar.
        c.fillRect(0, 686.0f, kW, 34.0f, rgb(192, 192, 192));
        c.fillRect(0, 686.0f, kW, 2.0f, rgb(255, 255, 255));
        c.fillRect(20.0f, 692.0f, 118.0f, 23.0f, rgb(192, 192, 192));
        c.fillRect(20.0f, 692.0f, 118.0f, 2.0f, rgb(255, 255, 255));
        c.fillRect(20.0f, 692.0f, 2.0f, 23.0f, rgb(255, 255, 255));
        c.fillRect(20.0f, 713.0f, 118.0f, 2.0f, rgb(64, 64, 64));
        c.fillRect(136.0f, 692.0f, 2.0f, 23.0f, rgb(64, 64, 64));
        TextStyle start{FontWeight::Bold, 12.0f, rgb(0, 0, 0)};
        textVL(c, 34.0f, 692.0f, 23.0f, start, "DeskNX");
        textVR(c, kW - 18.0f, 692.0f, 23.0f, start, timeStr);

        const float dw = 600.0f, dh = 462.0f;
        const float dx = (kW - dw) * 0.5f + shake, dy = 132.0f + rise;
        drawGlass(c, dx, dy, dw, dh, 0.0f, true, true);
        // Title bar.
        c.fillRect(dx + 4.0f, dy + 4.0f, dw - 8.0f, 28.0f, rgb(0, 0, 128));
        TextStyle tts{FontWeight::Bold, 13.0f, rgb(255, 255, 255)};
        textVL(c, dx + 14.0f, dy + 4.0f, 28.0f, tts, tr("DeskNX — Вход в систему", "DeskNX — Sign in"));
        c.fillRect(dx + dw - 30.0f, dy + 8.0f, 22.0f, 20.0f, rgb(192, 192, 192));
        c.fillRect(dx + dw - 30.0f, dy + 8.0f, 22.0f, 2.0f, rgb(255, 255, 255));
        c.fillRect(dx + dw - 30.0f, dy + 8.0f, 2.0f, 20.0f, rgb(255, 255, 255));
        c.fillRect(dx + dw - 30.0f, dy + 26.0f, 22.0f, 2.0f, rgb(64, 64, 64));
        c.fillRect(dx + dw - 10.0f, dy + 8.0f, 2.0f, 20.0f, rgb(64, 64, 64));

        // Account block.
        const float ax = dx + 42.0f, ay = dy + 68.0f;
        c.fillRect(ax - 4.0f, ay - 4.0f, 104.0f, 104.0f, rgb(255, 255, 255));
        c.fillRect(ax - 4.0f, ay - 4.0f, 104.0f, 2.0f, rgb(128, 128, 128));
        c.fillRect(ax - 4.0f, ay - 4.0f, 2.0f, 104.0f, rgb(128, 128, 128));
        c.fillRect(ax - 4.0f, ay + 98.0f, 104.0f, 2.0f, rgb(223, 223, 223));
        c.fillRect(ax + 98.0f, ay - 4.0f, 2.0f, 104.0f, rgb(223, 223, 223));
        drawLockAvatar(c, ax + 48.0f, ay + 48.0f, 44.0f, rgb(0, 84, 168), rgb(0, 0, 128), false, rgb(0, 0, 0));
        TextStyle nts{FontWeight::Bold, 20.0f, rgb(0, 0, 0)};
        textVL(c, ax + 118.0f, ay + 6.0f, 28.0f, nts, text_.ellipsize(360.0f, nts, name));
        TextStyle pts{FontWeight::Medium, 13.5f, rgb(0, 0, 0)};
        textVL(c, ax + 118.0f, ay + 42.0f, 24.0f, pts, text_.ellipsize(360.0f, pts, prompt));
        TextStyle sts{FontWeight::Regular, 11.5f, rgb(64, 64, 64)};
        textVL(c, ax + 118.0f, ay + 66.0f, 20.0f, sts, text_.ellipsize(360.0f, sts, hint));

        if (hasPassword || lockSetup_) {
            const float fx = dx + 42.0f, fy = dy + 198.0f, fw = dw - 84.0f, fh = 54.0f;
            c.fillRect(fx, fy, fw, fh, rgb(255, 255, 255));
            c.fillRect(fx, fy, fw, 2.0f, rgb(128, 128, 128));
            c.fillRect(fx, fy, 2.0f, fh, rgb(128, 128, 128));
            c.fillRect(fx, fy + fh - 2.0f, fw, 2.0f, rgb(223, 223, 223));
            c.fillRect(fx + fw - 2.0f, fy, 2.0f, fh, rgb(223, 223, 223));
            drawPips(c, dx + dw * 0.5f, fy + fh * 0.5f, rgb(0, 0, 128), rgb(255, 255, 255), rgb(255, 255, 255),
                     rgb(128, 128, 128));
            // Beveled arrow keys.
            const float bw = 54.0f, bh = 38.0f, gap = 10.0f;
            const float total = 4.0f * bw + 3.0f * gap;
            float bx = dx + dw * 0.5f - total * 0.5f;
            const char dirs[4] = {'U', 'D', 'L', 'R'};
            for (int i = 0; i < 4; ++i) {
                drawWinButton(c, bx, dy + 276.0f, bw, bh, dirArrow(dirs[i]),
                              std::string("dir:") + dirs[i], false);
                bx += bw + gap;
            }
            if (lockSetup_) {
                drawWinButton(c, dx + dw - 42.0f - 112.0f, dy + 392.0f, 112.0f, 36.0f, tr("Отмена", "Cancel"), "back",
                              false);
                drawWinButton(c, dx + dw - 42.0f - 112.0f - 12.0f - 112.0f, dy + 392.0f, 112.0f, 36.0f,
                              tr("Готово", "Done"), "ok", true);
            }
        } else {
            drawWinButton(c, dx + dw - 42.0f - 120.0f, dy + 206.0f, 120.0f, 36.0f, tr("Войти", "Sign in"), "unlock",
                          true);
            TextStyle nts2{FontWeight::Regular, 11.5f, rgb(64, 64, 64)};
            textVL(c, dx + 42.0f, dy + 212.0f, 24.0f, nts2,
                   tr("Пароль не задан — нажмите на экран или любую кнопку.",
                      "No password is set — tap the screen or press any button."));
        }
        return;
    }

    // ------------------------------------------------------------------ PSP
    if (chrome == ThemeChrome::PSP) {
        drawLockBackdrop(c, wpId);
        c.fillVGradient(0, 0, kW, kH, rgba255(2, 10, 38, 150), rgba255(1, 4, 18, 205));
        for (int w = 0; w < 3; ++w) {
            const float baseY = 420.0f + static_cast<float>(w) * 42.0f;
            float px = 0.0f, py = baseY;
            for (float x = 16.0f; x <= kW; x += 16.0f) {
                const float y = baseY + std::sin(x * 0.0075f + static_cast<float>(w) * 0.9f + animTime_ * 0.15f) * 26.0f;
                c.line(px, py, x, y, 1.6f, rgba255(110, 185, 255, static_cast<uint8_t>(54 - w * 12)));
                px = x;
                py = y;
            }
        }
        TextStyle brand{FontWeight::SemiBold, 14.0f, rgba255(206, 228, 255, 205)};
        textVL(c, 92.0f, 74.0f, 24.0f, brand, "DeskNX");
        TextStyle cts{FontWeight::Bold, 74.0f, rgb(245, 250, 255)};
        textVL(c, 92.0f, 104.0f + rise, 92.0f, cts, timeStr);
        TextStyle dts{FontWeight::Medium, 17.0f, rgba255(206, 228, 255, 190)};
        textVL(c, 96.0f, 198.0f + rise, 26.0f, dts, dateStr);
        drawLockAvatar(c, 144.0f, 330.0f + rise, 50.0f, pal_.accent, pal_.accent2, true, rgba255(140, 205, 255, 200));
        TextStyle nts{FontWeight::SemiBold, 20.0f, rgb(245, 250, 255)};
        textVL(c, 210.0f, 302.0f + rise, 28.0f, nts, text_.ellipsize(230.0f, nts, name));
        TextStyle sts{FontWeight::Regular, 12.5f, rgba255(206, 228, 255, 180)};
        textVL(c, 210.0f, 328.0f + rise, 22.0f, sts, tr("Вход в систему", "System sign in"));
        TextStyle bts{FontWeight::SemiBold, 14.0f, rgba255(235, 246, 255, 230)};
        textVR(c, kW - 64.0f, 54.0f, 24.0f, bts, battStr);
        drawBatteryGlyph(c, kW - 144.0f, 66.0f, 0.9f, sysInfo_.batteryKnown, sysInfo_.batteryPercent, sysInfo_.charging);

        const float cw = 600.0f, ch = 416.0f;
        const float cx = kW - 92.0f - cw + shake, cy = 178.0f + rise;
        drawGlass(c, cx, cy, cw, ch, 12.0f, true, true);
        c.fillRect(cx + 22.0f, cy + 20.0f, cw - 44.0f, 2.0f, rgba255(120, 195, 255, 140));
        const float mcx = cx + cw * 0.5f;
        const LockLayoutColors col{rgb(245, 250, 255), pal_.textDim, rgba255(255, 255, 255, 20), rgba255(130, 200, 255, 90),
                                   rgba255(60, 140, 230, 210), rgba255(140, 205, 255, 180), rgb(255, 255, 255),
                                   rgba255(255, 255, 255, 14), rgba255(130, 200, 255, 80)};
        if (hasPassword || lockSetup_) {
            TextStyle pts{FontWeight::Medium, 15.0f, wrong ? rgb(255, 128, 128) : rgb(235, 245, 255)};
            textVC(c, mcx, cy + 48.0f, 26.0f, pts, text_.ellipsize(cw - 60.0f, pts, prompt));
            drawPips(c, mcx, cy + 128.0f, pal_.accent, rgb(255, 255, 255), col.empty, col.emptyStroke);
            drawArrowPad(c, mcx, cy + 206.0f, col);
            if (lockSetup_) {
                drawSecondary(c, mcx - 200.0f, cy + 280.0f, 190.0f, 42.0f, tr("Отмена", "Cancel"), "back",
                              rgba255(255, 255, 255, 20), rgba255(130, 200, 255, 110), rgb(240, 248, 255));
                drawPrimary(c, mcx + 10.0f, cy + 280.0f, 190.0f, 42.0f, tr("Готово", "Done"), "ok", pal_.accent,
                            pal_.accent2, pal_.onAccent, rgba255(160, 215, 255, 180), true);
            }
        } else {
            drawPrimary(c, mcx - 110.0f, cy + 108.0f, 220.0f, 46.0f, tr("Войти", "Sign in"), "unlock", pal_.accent,
                        pal_.accent2, pal_.onAccent, rgba255(160, 215, 255, 180), true);
            TextStyle pts{FontWeight::Regular, 13.5f, pal_.textDim};
            textVC(c, mcx, cy + 172.0f, 24.0f, pts, prompt);
        }
        TextStyle hts2{FontWeight::Regular, 11.8f, rgba255(200, 224, 255, 165)};
        textVC(c, mcx, cy + ch - 36.0f, 20.0f, hts2, text_.ellipsize(cw - 48.0f, hts2, hint));
        drawHintLine(c, kW * 0.5f, 686.0f, rgba255(255, 255, 255, 22), rgba255(130, 200, 255, 110), rgb(240, 248, 255),
                     rgba255(206, 228, 255, 200));
        return;
    }

    // ------------------------------------------------------------------ SwitchHome
    if (chrome == ThemeChrome::SwitchHome) {
        drawLockBackdrop(c, wpId);
        c.fillVGradient(0, 0, kW, kH, rgba255(0, 0, 0, 118), rgba255(0, 0, 0, 168));
        c.fillRoundRect(40.0f, 32.0f, 128.0f, 38.0f, 8.0f, rgba255(255, 255, 255, 22));
        c.strokeRoundRect(40.5f, 32.5f, 127.0f, 37.0f, 7.5f, 1.0f, rgba255(255, 255, 255, 62));
        drawBatteryGlyph(c, 58.0f, 51.0f, 0.88f, sysInfo_.batteryKnown, sysInfo_.batteryPercent, sysInfo_.charging);
        TextStyle bts{FontWeight::SemiBold, 13.0f, rgb(245, 245, 245)};
        textVL(c, 112.0f, 41.0f, 20.0f, bts, battStr);
        TextStyle dts{FontWeight::Regular, 15.0f, rgba255(232, 232, 232, 185)};
        textVR(c, kW - 38.0f, 22.0f, 22.0f, dts, dateStr);
        TextStyle cts{FontWeight::Bold, 32.0f, rgb(245, 245, 245)};
        textVR(c, kW - 38.0f, 42.0f, 40.0f, cts, timeStr);

        const float cw = 620.0f, ch = 512.0f;
        const float cx = (kW - cw) * 0.5f + shake, cy = 116.0f + rise;
        drawGlass(c, cx, cy, cw, ch, 10.0f, true, false);
        const float mcx = cx + cw * 0.5f;
        drawLockAvatar(c, mcx, cy + 86.0f, 58.0f, pal_.accent, pal_.accent2, true, rgba255(255, 255, 255, 120));
        TextStyle nts{FontWeight::SemiBold, 23.0f, pal_.text};
        textVC(c, mcx, cy + 156.0f, 32.0f, nts, text_.ellipsize(cw - 80.0f, nts, name));
        TextStyle sts{FontWeight::Regular, 13.0f, pal_.textDim};
        textVC(c, mcx, cy + 190.0f, 22.0f, sts, tr("DeskNX · профиль консоли", "DeskNX · console profile"));
        const LockLayoutColors col{rgb(245, 245, 245), pal_.textDim, rgba255(255, 255, 255, 20), rgba255(255, 255, 255, 70),
                                   rgba255(255, 255, 255, 32), rgba255(255, 255, 255, 82), rgb(245, 245, 245),
                                   rgba255(255, 255, 255, 14), rgba255(255, 255, 255, 52)};
        if (hasPassword || lockSetup_) {
            drawPips(c, mcx, cy + 248.0f, pal_.accent, pal_.onAccent, col.empty, col.emptyStroke);
            TextStyle pts{FontWeight::Medium, 14.0f, wrong ? pal_.danger : pal_.text};
            textVC(c, mcx, cy + 280.0f, 24.0f, pts, text_.ellipsize(cw - 60.0f, pts, prompt));
            drawArrowPad(c, mcx, cy + 344.0f, col);
            if (lockSetup_) {
                drawSecondary(c, mcx - 196.0f, cy + 406.0f, 186.0f, 42.0f, tr("Отмена", "Cancel"), "back",
                              rgba255(255, 255, 255, 20), rgba255(255, 255, 255, 70), pal_.text);
                drawPrimary(c, mcx + 10.0f, cy + 406.0f, 186.0f, 42.0f, tr("Готово", "Done"), "ok", pal_.accent,
                            pal_.accent2, pal_.onAccent, rgba255(255, 255, 255, 90), false);
            }
        } else {
            TextStyle pts{FontWeight::Medium, 14.5f, pal_.text};
            textVC(c, mcx, cy + 242.0f, 24.0f, pts, prompt);
            drawPrimary(c, mcx - 110.0f, cy + 286.0f, 220.0f, 46.0f, tr("Войти", "Sign in"), "unlock", pal_.accent,
                        pal_.accent2, pal_.onAccent, rgba255(255, 255, 255, 80), false);
        }
        TextStyle hts{FontWeight::Regular, 11.8f, pal_.textFaint};
        textVC(c, mcx, cy + ch - 32.0f, 20.0f, hts, text_.ellipsize(cw - 48.0f, hts, hint));
        drawHintLine(c, kW * 0.5f, 686.0f, rgba255(255, 255, 255, 24), rgba255(255, 255, 255, 72), rgb(245, 245, 245),
                     rgba255(235, 235, 235, 195));
        return;
    }

    // ------------------------------------------------------------------ PS Vita
    if (chrome == ThemeChrome::Vita) {
        drawLockBackdrop(c, wpId);
        c.fillVGradient(0, 0, kW, kH, rgba255(8, 40, 112, 70), rgba255(4, 18, 64, 120));
        TextStyle cts{FontWeight::Bold, 86.0f, rgb(255, 255, 255)};
        textVL(c, 74.0f, 48.0f + rise, 104.0f, cts, timeStr);
        TextStyle dts{FontWeight::Medium, 19.0f, rgba255(255, 255, 255, 224)};
        textVL(c, 80.0f, 150.0f + rise, 28.0f, dts, dateStr);
        TextStyle bts{FontWeight::SemiBold, 14.0f, rgb(255, 255, 255)};
        textVR(c, kW - 56.0f, 54.0f, 24.0f, bts, battStr);
        drawBatteryGlyph(c, kW - 136.0f, 66.0f, 0.9f, sysInfo_.batteryKnown, sysInfo_.batteryPercent, sysInfo_.charging);

        const float cw = 560.0f, ch = 396.0f;
        const float cx = (kW - cw) * 0.5f + shake, cy = 252.0f + rise;
        c.softShadow(cx, cy + 10.0f, cw, ch, 34.0f, 30.0f, 4.0f, rgba255(0, 20, 60, 90));
        c.fillRoundRect(cx, cy, cw, ch, 34.0f, rgba255(255, 255, 255, 226));
        c.strokeRoundRect(cx + 0.5f, cy + 0.5f, cw - 1.0f, ch - 1.0f, 33.5f, 1.4f, rgba255(255, 255, 255, 245));
        const float mcx = cx + cw * 0.5f;
        drawLockAvatar(c, mcx, cy + 10.0f, 50.0f, pal_.accent, pal_.accent2, true, rgba255(255, 255, 255, 235));
        TextStyle nts{FontWeight::SemiBold, 21.0f, rgb(20, 24, 44)};
        textVC(c, mcx, cy + 68.0f, 30.0f, nts, text_.ellipsize(cw - 70.0f, nts, name));
        const LockLayoutColors col{rgb(10, 132, 255), rgba255(20, 24, 44, 155), rgba255(255, 255, 255, 190),
                                   rgba255(20, 24, 44, 40), rgba255(255, 255, 255, 222), rgba255(255, 255, 255, 245),
                                   rgb(20, 24, 44), rgba255(20, 24, 44, 14), rgba255(20, 24, 44, 44)};
        if (hasPassword || lockSetup_) {
            TextStyle pts{FontWeight::Medium, 13.5f, wrong ? rgb(210, 40, 50) : rgba255(20, 24, 44, 180)};
            textVC(c, mcx, cy + 104.0f, 24.0f, pts, text_.ellipsize(cw - 60.0f, pts, prompt));
            drawPips(c, mcx, cy + 160.0f, pal_.accent, rgb(255, 255, 255), col.empty, col.emptyStroke);
            drawArrowPad(c, mcx, cy + 226.0f, col);
            if (lockSetup_) {
                drawSecondary(c, mcx - 190.0f, cy + 288.0f, 180.0f, 42.0f, tr("Отмена", "Cancel"), "back",
                              rgba255(20, 24, 44, 12), rgba255(20, 24, 44, 48), rgb(20, 24, 44));
                drawPrimary(c, mcx + 10.0f, cy + 288.0f, 180.0f, 42.0f, tr("Готово", "Done"), "ok", pal_.accent,
                            pal_.accent2, pal_.onAccent, rgba255(255, 255, 255, 180), false);
            }
        } else {
            drawPrimary(c, mcx - 110.0f, cy + 128.0f, 220.0f, 46.0f, tr("Войти", "Sign in"), "unlock", pal_.accent,
                        pal_.accent2, pal_.onAccent, rgba255(255, 255, 255, 180), false);
            TextStyle pts{FontWeight::Regular, 13.0f, rgba255(20, 24, 44, 160)};
            textVC(c, mcx, cy + 194.0f, 24.0f, pts, prompt);
        }
        TextStyle hts{FontWeight::Regular, 11.8f, rgba255(20, 24, 44, 130)};
        textVC(c, mcx, cy + ch - 32.0f, 20.0f, hts, text_.ellipsize(cw - 54.0f, hts, hint));
        drawHintLine(c, kW * 0.5f, 686.0f, rgba255(255, 255, 255, 62), rgba255(255, 255, 255, 130), rgb(255, 255, 255),
                     rgba255(255, 255, 255, 225));
        return;
    }

    // Fallback: Glass layout for any future chrome.
    drawLockBackdrop(c, wpId);
    c.fillVGradient(0, 0, kW, kH, rgba255(5, 8, 22, 135), rgba255(5, 8, 22, 205));
    const float cw = 560.0f, ch = 420.0f;
    const float cx = (kW - cw) * 0.5f + shake, cy = 150.0f + rise;
    drawGlass(c, cx, cy, cw, ch, 26.0f, true, true);
    drawLockAvatar(c, cx + cw * 0.5f, cy + 84.0f, 50.0f, pal_.accent, pal_.accent2, true, rgba255(255, 255, 255, 120));
    TextStyle nts{FontWeight::SemiBold, 21.0f, pal_.text};
    textVC(c, cx + cw * 0.5f, cy + 146.0f, 30.0f, nts, text_.ellipsize(cw - 60.0f, nts, name));
    TextStyle pts{FontWeight::Medium, 14.0f, wrong ? pal_.danger : pal_.text};
    textVC(c, cx + cw * 0.5f, cy + 186.0f, 24.0f, pts, text_.ellipsize(cw - 60.0f, pts, prompt));
    const LockLayoutColors col{rgb(255, 255, 255), pal_.textDim, alphaOf(pal_.text, 22), alphaOf(pal_.text, 60),
                               pal_.accent, pal_.accent2, pal_.onAccent, alphaOf(pal_.text, 16),
                               alphaOf(pal_.text, 56)};
    if (hasPassword || lockSetup_) {
        drawPips(c, cx + cw * 0.5f, cy + 230.0f, pal_.accent, pal_.onAccent, col.empty, col.emptyStroke);
        drawArrowPad(c, cx + cw * 0.5f, cy + 290.0f, col);
        drawPrimary(c, cx + cw * 0.5f - 100.0f, cy + 340.0f, 200.0f, 42.0f,
                    lockSetup_ ? tr("Готово", "Done") : tr("Стереть", "Clear"), lockSetup_ ? "ok" : "back",
                    pal_.accent, pal_.accent2, pal_.onAccent, rgba255(255, 255, 255, 110), true);
    } else {
        drawPrimary(c, cx + cw * 0.5f - 110.0f, cy + 236.0f, 220.0f, 46.0f, tr("Войти", "Sign in"), "unlock",
                    pal_.accent, pal_.accent2, pal_.onAccent, rgba255(255, 255, 255, 110), true);
    }
    TextStyle hts{FontWeight::Regular, 11.8f, pal_.textFaint};
    textVC(c, cx + cw * 0.5f, cy + ch - 32.0f, 20.0f, hts, text_.ellipsize(cw - 48.0f, hts, hint));
}
