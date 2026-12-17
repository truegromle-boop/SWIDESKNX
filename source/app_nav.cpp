#include "app.h"
#include "version.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace {

bool findResizeSpot(const Desktop &d, int ignoreIdx, int anchorCol, int anchorRow, int w, int h, int &outCol,
                    int &outRow) {
    if (anchorCol >= 0 && anchorRow >= 0 && cardFits(d, anchorCol, anchorRow, w, h, ignoreIdx)) {
        outCol = anchorCol;
        outRow = anchorRow;
        return true;
    }
    for (int r = 0; r + h <= kGridRows; ++r) {
        for (int c = 0; c + w <= kGridCols; ++c) {
            if (cardFits(d, c, r, w, h, ignoreIdx)) {
                outCol = c;
                outRow = r;
                return true;
            }
        }
    }
    return false;
}

void defaultSizeFor(const LibraryItem &it, int &w, int &h) {
    if (it.type == ObjType::Game) {
        w = 2;
        h = 2;
    } else if (it.type == ObjType::Homebrew) {
        w = 2;
        h = 1;
    } else {
        if (it.widget == WidgetKind::Clock || it.widget == WidgetKind::Memory) {
            w = 2;
            h = 2;
        } else {
            w = 2;
            h = 1;
        }
    }
}

std::string sizeLabelRuEn(int w, int h, bool ru) {
    std::string dim = std::to_string(w) + "×" + std::to_string(h) + " · ";
    if (w == 1 && h == 1) return dim + (ru ? "Ячейка" : "Cell");
    if (w == 2 && h == 1) return dim + (ru ? "Широкий" : "Wide");
    if (w == 3 && h == 1) return dim + (ru ? "Полоса" : "Strip");
    if (w == 2 && h == 2) return dim + (ru ? "Крупный" : "Large");
    if (w == 3 && h == 2) return dim + (ru ? "Панорама" : "Panorama");
    if (w == 2 && h == 3) return dim + (ru ? "Портрет" : "Portrait");
    return std::to_string(w) + "×" + std::to_string(h);
}

} // namespace

template <class F>
void App::buildMenu(MenuPurpose p, const std::string &subjectId, F fill, bool anchored, float ax, float ay) {
    menu_ = MenuState{};
    menu_.purpose = p;
    menu_.subjectId = subjectId;
    menu_.anchored = anchored;
    menu_.ax = ax;
    menu_.ay = ay;
    fill(menu_.items);
    menu_.index = 0;
    for (int i = 0; i < static_cast<int>(menu_.items.size()); ++i) {
        if (menu_.items[static_cast<size_t>(i)].enabled) {
            menu_.index = i;
            break;
        }
    }
    overlay_ = Overlay::Menu;
    dirty_ = true;
}

// ---------------------------------------------------------------------------
// Desktop navigation
// ---------------------------------------------------------------------------

void App::applyWallpaperNow(bool animate) {
    if (config_.desktops.empty()) return;
    int di = std::clamp(config_.activeDesktop, 0, static_cast<int>(config_.desktops.size()) - 1);
    std::string target = config_.desktops[static_cast<size_t>(di)].wallpaper;
    if (!animate || !config_.animations) {
        wpFrom_ = wpTo_ = target;
        wpFade_ = 1.0f;
        dirty_ = true;
        return;
    }
    if (target == wpTo_) {
        return;
    }
    wpFrom_ = wpTo_;
    wpTo_ = target;
    wpFade_ = 0.0f;
    dirty_ = true;
}

void App::onEnterDesktop() {
    if (config_.desktops.empty()) return;
    int di = std::clamp(config_.activeDesktop, 0, static_cast<int>(config_.desktops.size()) - 1);
    config_.activeDesktop = di;
    const Desktop &d = config_.desktops[static_cast<size_t>(di)];
    editMode_ = false;
    heldCard_ = -1;
    deskFocusIndex_ = d.cards.empty() ? -1 : 0;
    focusAnim_ = 1.0f;
    focusAnimActive_ = false;
    applyWallpaperNow(true);
    dirty_ = true;
}

void App::switchDesktop(int delta, bool wrap) {
    int n = static_cast<int>(config_.desktops.size());
    if (n <= 1) return;
    int idx = config_.activeDesktop + delta;
    if (wrap) {
        idx = ((idx % n) + n) % n;
    } else {
        idx = std::clamp(idx, 0, n - 1);
    }
    if (idx == config_.activeDesktop) return;
    config_.activeDesktop = idx;
    onEnterDesktop();
    saveConfig();
}

int App::cardAtCell(int col, int row) const {
    if (config_.desktops.empty()) return -1;
    const Desktop &d = config_.desktops[static_cast<size_t>(config_.activeDesktop)];
    for (int i = 0; i < static_cast<int>(d.cards.size()); ++i) {
        const Card &c = d.cards[static_cast<size_t>(i)];
        if (col >= c.col && col < c.col + c.w && row >= c.row && row < c.row + c.h) return i;
    }
    return -1;
}

void App::moveDesktopFocus(int dx, int dy) {
    if (config_.desktops.empty()) return;
    const Desktop &d = config_.desktops[static_cast<size_t>(config_.activeDesktop)];
    if (d.cards.empty()) {
        deskFocusIndex_ = -1;
        return;
    }
    if (deskFocusIndex_ < 0 || deskFocusIndex_ >= static_cast<int>(d.cards.size())) {
        deskFocusIndex_ = 0;
        focusAnim_ = 0.0f;
        focusAnimActive_ = config_.animations;
        dirty_ = true;
        return;
    }
    const int cur = deskFocusIndex_;
    const int ccx = 2 * d.cards[static_cast<size_t>(cur)].col + d.cards[static_cast<size_t>(cur)].w;
    const int ccy = 2 * d.cards[static_cast<size_t>(cur)].row + d.cards[static_cast<size_t>(cur)].h;
    int best = -1;
    float bestScore = 1.0e9f;
    for (int i = 0; i < static_cast<int>(d.cards.size()); ++i) {
        if (i == cur) continue;
        const Card &c = d.cards[static_cast<size_t>(i)];
        const int cx = 2 * c.col + c.w, cy = 2 * c.row + c.h;
        const int vx = cx - ccx, vy = cy - ccy;
        float score = 0.0f;
        bool ok = false;
        if (dx > 0 && vx > 0) {
            ok = true;
            score = static_cast<float>(vx) + 2.0f * std::fabs(static_cast<float>(vy));
        } else if (dx < 0 && vx < 0) {
            ok = true;
            score = static_cast<float>(-vx) + 2.0f * std::fabs(static_cast<float>(vy));
        } else if (dy > 0 && vy > 0) {
            ok = true;
            score = static_cast<float>(vy) + 2.0f * std::fabs(static_cast<float>(vx));
        } else if (dy < 0 && vy < 0) {
            ok = true;
            score = static_cast<float>(-vy) + 2.0f * std::fabs(static_cast<float>(vx));
        }
        if (ok && score < bestScore) {
            bestScore = score;
            best = i;
        }
    }
    if (best >= 0 && best != cur) {
        deskFocusIndex_ = best;
        focusAnim_ = 0.0f;
        focusAnimActive_ = config_.animations;
        dirty_ = true;
    }
}

void App::enterEditMode() {
    if (config_.desktops.empty()) return;
    editMode_ = true;
    heldCard_ = -1;
    const Desktop &d = config_.desktops[static_cast<size_t>(config_.activeDesktop)];
    if (deskFocusIndex_ >= 0 && deskFocusIndex_ < static_cast<int>(d.cards.size())) {
        editCursorCol_ = d.cards[static_cast<size_t>(deskFocusIndex_)].col;
        editCursorRow_ = d.cards[static_cast<size_t>(deskFocusIndex_)].row;
    } else {
        editCursorCol_ = 0;
        editCursorRow_ = 0;
    }
    overlay_ = Overlay::None;
    dirty_ = true;
}

void App::editCancelHeld() {
    if (heldCard_ >= 0 && !config_.desktops.empty()) {
        Desktop &d = config_.desktops[static_cast<size_t>(config_.activeDesktop)];
        if (heldCard_ < static_cast<int>(d.cards.size())) {
            Card &c = d.cards[static_cast<size_t>(heldCard_)];
            c.col = heldOrigCol_;
            c.row = heldOrigRow_;
        }
    }
    heldCard_ = -1;
    dirty_ = true;
}

void App::exitEditMode() {
    editCancelHeld();
    editMode_ = false;
    saveConfig();
    dirty_ = true;
}

void App::toggleEditMode() {
    if (editMode_) exitEditMode();
    else enterEditMode();
}

void App::editPickOrDrop() {
    if (config_.desktops.empty()) return;
    Desktop &d = config_.desktops[static_cast<size_t>(config_.activeDesktop)];
    if (heldCard_ >= 0 && heldCard_ < static_cast<int>(d.cards.size())) {
        Card &c = d.cards[static_cast<size_t>(heldCard_)];
        if (cardFits(d, editCursorCol_, editCursorRow_, c.w, c.h, heldCard_)) {
            c.col = editCursorCol_;
            c.row = editCursorRow_;
            deskFocusIndex_ = heldCard_;
            heldCard_ = -1;
            saveConfig();
            dirty_ = true;
        } else {
            showToast(tr("Сюда плитка не помещается", "The tile does not fit here"), 2);
        }
        return;
    }
    int idx = cardAtCell(editCursorCol_, editCursorRow_);
    if (idx >= 0) {
        const Card &c = d.cards[static_cast<size_t>(idx)];
        heldCard_ = idx;
        heldOrigCol_ = c.col;
        heldOrigRow_ = c.row;
        editCursorCol_ = c.col;
        editCursorRow_ = c.row;
        deskFocusIndex_ = idx;
        dirty_ = true;
    } else {
        showToast(tr("Здесь нет плитки", "There is no tile here"), 0);
    }
}

void App::editMoveHeld(int dx, int dy) {
    if (config_.desktops.empty()) return;
    const Desktop &d = config_.desktops[static_cast<size_t>(config_.activeDesktop)];
    if (heldCard_ >= 0 && heldCard_ < static_cast<int>(d.cards.size())) {
        const Card &c = d.cards[static_cast<size_t>(heldCard_)];
        editCursorCol_ = std::clamp(editCursorCol_ + dx, 0, kGridCols - c.w);
        editCursorRow_ = std::clamp(editCursorRow_ + dy, 0, kGridRows - c.h);
    } else {
        editCursorCol_ = std::clamp(editCursorCol_ + dx, 0, kGridCols - 1);
        editCursorRow_ = std::clamp(editCursorRow_ + dy, 0, kGridRows - 1);
        int idx = cardAtCell(editCursorCol_, editCursorRow_);
        deskFocusIndex_ = idx;
    }
    dirty_ = true;
}

void App::activateDesktop() {
    if (config_.desktops.empty()) return;
    const Desktop &d = config_.desktops[static_cast<size_t>(config_.activeDesktop)];
    if (deskFocusIndex_ < 0 || deskFocusIndex_ >= static_cast<int>(d.cards.size())) return;
    const Card &c = d.cards[static_cast<size_t>(deskFocusIndex_)];
    const LibraryItem *it = item(c.itemId);
    if ((it && it->type == ObjType::Widget) || c.snapshotType == ObjType::Widget) {
        RectF r = cardScreenRect(c);
        openCardSizeMenu(c.itemId, r.x + r.w * 0.55f, r.y + 40.0f, true);
        return;
    }
    requestLaunch(c.itemId);
}

void App::navigateDesktop(uint32_t p) {
    if (config_.desktops.empty()) return;

    if (editMode_) {
        if (p & Btn::Edit) {
            exitEditMode();
            return;
        }
        if (p & Btn::Back) {
            if (heldCard_ >= 0) editCancelHeld();
            else exitEditMode();
            return;
        }
        if (p & Btn::Confirm) {
            editPickOrDrop();
            return;
        }
        if (p & Btn::Context) {
            int idx = heldCard_ >= 0 ? heldCard_ : cardAtCell(editCursorCol_, editCursorRow_);
            const Desktop &d = config_.desktops[static_cast<size_t>(config_.activeDesktop)];
            if (idx >= 0 && idx < static_cast<int>(d.cards.size())) {
                const Card &c = d.cards[static_cast<size_t>(idx)];
                deskFocusIndex_ = idx;
                RectF r = editMode_ ? cellRect(editCursorCol_, editCursorRow_, c.w, c.h) : cardScreenRect(c);
                openCardSizeMenu(c.itemId, r.x + r.w * 0.55f, r.y + 40.0f, true);
            } else {
                showToast(tr("Здесь нет плитки", "There is no tile here"), 0);
            }
            return;
        }
        if (p & Btn::Favorite) {
            int idx = heldCard_ >= 0 ? heldCard_ : cardAtCell(editCursorCol_, editCursorRow_);
            const Desktop &d = config_.desktops[static_cast<size_t>(config_.activeDesktop)];
            if (idx >= 0 && idx < static_cast<int>(d.cards.size())) toggleFavorite(d.cards[static_cast<size_t>(idx)].itemId);
            return;
        }
        int dx = (p & Btn::Right ? 1 : 0) - (p & Btn::Left ? 1 : 0);
        int dy = (p & Btn::Down ? 1 : 0) - (p & Btn::Up ? 1 : 0);
        if (dx || dy) editMoveHeld(dx, dy);
        return;
    }

    if (p & Btn::Edit) {
        enterEditMode();
        return;
    }
    if (p & Btn::Prev) {
        switchDesktop(-1, true);
        return;
    }
    if (p & Btn::Next) {
        switchDesktop(1, true);
        return;
    }
    if (p & Btn::Minus) {
        settingsReturn_ = Screen::Desktop;
        settingsSection_ = 0;
        settingsRow_ = 0;
        screen_ = Screen::Settings;
        dirty_ = true;
        return;
    }
    if (p & Btn::Plus) {
        const Desktop &d = config_.desktops[static_cast<size_t>(config_.activeDesktop)];
        if (deskFocusIndex_ >= 0 && deskFocusIndex_ < static_cast<int>(d.cards.size())) {
            openCardDetails(d.cards[static_cast<size_t>(deskFocusIndex_)].itemId);
        } else {
            screen_ = Screen::Library;
            libFocus_ = LibFocus::Grid;
            dirty_ = true;
        }
        return;
    }
    if (p & Btn::Favorite) {
        const Desktop &d = config_.desktops[static_cast<size_t>(config_.activeDesktop)];
        if (deskFocusIndex_ >= 0 && deskFocusIndex_ < static_cast<int>(d.cards.size())) {
            toggleFavorite(d.cards[static_cast<size_t>(deskFocusIndex_)].itemId);
        }
        return;
    }
    if (p & Btn::Context) {
        const Desktop &d = config_.desktops[static_cast<size_t>(config_.activeDesktop)];
        if (deskFocusIndex_ >= 0 && deskFocusIndex_ < static_cast<int>(d.cards.size())) {
            RectF r = cardScreenRect(d.cards[static_cast<size_t>(deskFocusIndex_)]);
            openCardContext(deskFocusIndex_, r.x + r.w * 0.55f, r.y + 40.0f);
        }
        return;
    }
    if (p & Btn::Confirm) {
        if (deskFocusIndex_ < 0) {
            const Desktop &d = config_.desktops[static_cast<size_t>(config_.activeDesktop)];
            if (d.cards.empty()) {
                screen_ = Screen::Library;
                libFocus_ = LibFocus::Grid;
                dirty_ = true;
            }
        } else {
            activateDesktop();
        }
        return;
    }
    int dx = (p & Btn::Right ? 1 : 0) - (p & Btn::Left ? 1 : 0);
    int dy = (p & Btn::Down ? 1 : 0) - (p & Btn::Up ? 1 : 0);
    if (dx || dy) moveDesktopFocus(dx, dy);
}

void App::removeFocusedCard() {
    if (config_.desktops.empty()) return;
    Desktop &d = config_.desktops[static_cast<size_t>(config_.activeDesktop)];
    if (deskFocusIndex_ < 0 || deskFocusIndex_ >= static_cast<int>(d.cards.size())) {
        overlay_ = Overlay::None;
        return;
    }
    d.cards.erase(d.cards.begin() + deskFocusIndex_);
    if (d.cards.empty()) deskFocusIndex_ = -1;
    else if (deskFocusIndex_ >= static_cast<int>(d.cards.size())) deskFocusIndex_ = static_cast<int>(d.cards.size()) - 1;
    heldCard_ = -1;
    overlay_ = Overlay::None;
    focusAnim_ = 1.0f;
    focusAnimActive_ = false;
    saveConfig();
    dirty_ = true;
    showToast(tr("Убрано с рабочего стола", "Removed from desktop"), 0);
}

void App::moveCardToDesktop(int cardIndex, int targetDesktop) {
    if (config_.desktops.empty()) return;
    const int n = static_cast<int>(config_.desktops.size());
    Desktop &cur = config_.desktops[static_cast<size_t>(config_.activeDesktop)];
    if (cardIndex < 0 || cardIndex >= static_cast<int>(cur.cards.size()) || targetDesktop < 0 || targetDesktop >= n) {
        overlay_ = Overlay::None;
        return;
    }
    if (targetDesktop == config_.activeDesktop) {
        overlay_ = Overlay::None;
        dirty_ = true;
        showToast(tr("Карточка уже на этом столе", "The card is already on this desktop"), 0);
        return;
    }
    Desktop &dst = config_.desktops[static_cast<size_t>(targetDesktop)];
    Card c = cur.cards[static_cast<size_t>(cardIndex)];
    if (findCardIndex(dst, c.itemId) >= 0) {
        overlay_ = Overlay::None;
        dirty_ = true;
        showToast(tr("На этом столе уже есть такая карточка", "This desktop already has that card"), 2);
        return;
    }
    int col = -1, row = -1;
    if (cardFits(dst, c.col, c.row, c.w, c.h)) {
        col = c.col;
        row = c.row;
    }
    if (!placeCard(dst, c.itemId, c.snapshotType, c.snapshotTitle, c.w, c.h, col, row)) {
        overlay_ = Overlay::None;
        dirty_ = true;
        showToast(tr("На выбранном столе нет места", "There is no room on the selected desktop"), 2);
        return;
    }
    cur.cards.erase(cur.cards.begin() + cardIndex);
    if (cur.cards.empty()) deskFocusIndex_ = -1;
    else if (deskFocusIndex_ >= static_cast<int>(cur.cards.size())) deskFocusIndex_ = static_cast<int>(cur.cards.size()) - 1;
    heldCard_ = -1;
    overlay_ = Overlay::None;
    saveConfig();
    dirty_ = true;
    showToast((ru() ? "Перенесено на стол «" : "Moved to desktop \"") + dst.name + "»", 1);
}

// ---------------------------------------------------------------------------
// Library navigation
// ---------------------------------------------------------------------------

int App::detailActionCount(const LibraryItem &it) const {
    return it.type == ObjType::Widget ? 3 : 4;
}

void App::moveGridCursor(int delta) {
    if (visible_.empty()) return;
    int idx = selectedLibraryIndex();
    if (idx < 0) idx = 0;
    int nidx = std::clamp(idx + delta, 0, static_cast<int>(visible_.size()) - 1);
    if (nidx != idx) {
        libSelectedId_ = visible_[static_cast<size_t>(nidx)];
        libDetailAction_ = 0;
        ensureGridVisible();
    }
    dirty_ = true;
}

void App::moveGridVertical(int dir) {
    if (visible_.empty()) return;
    int idx = selectedLibraryIndex();
    if (idx < 0) idx = 0;
    if (dir < 0) {
        if (idx < 3) {
            libFocus_ = LibFocus::Toolbar;
            libToolbarIndex_ = 0;
            dirty_ = true;
            return;
        }
        libSelectedId_ = visible_[static_cast<size_t>(idx - 3)];
        libDetailAction_ = 0;
    } else {
        if (idx + 3 < static_cast<int>(visible_.size())) {
            libSelectedId_ = visible_[static_cast<size_t>(idx + 3)];
            libDetailAction_ = 0;
        }
    }
    ensureGridVisible();
    dirty_ = true;
}

void App::setFilterDirect(const std::string &filter) {
    if (config_.filter == filter) {
        dirty_ = true;
        return;
    }
    config_.filter = filter;
    libDetailAction_ = 0;
    rebuildVisible();
    ensureGridVisible();
    libScrollRow_ = static_cast<float>(libScrollTargetRow_);
    saveConfig();
    dirty_ = true;
}

void App::switchFilter(int delta) {
    static const char *keys[4] = {"all", "game", "homebrew", "widget"};
    int idx = 0;
    for (int i = 0; i < 4; ++i)
        if (config_.filter == keys[i]) idx = i;
    idx = ((idx + delta) % 4 + 4) % 4;
    setFilterDirect(keys[idx]);
}

void App::cycleSort() {
    static const char *keys[3] = {"name", "recent", "size"};
    int idx = 0;
    for (int i = 0; i < 3; ++i)
        if (config_.sort == keys[i]) idx = i;
    idx = (idx + 1) % 3;
    config_.sort = keys[idx];
    rebuildVisible();
    ensureGridVisible();
    saveConfig();
    dirty_ = true;
    showToast((ru() ? "Сортировка: " : "Sort: ") + sortName(config_.sort), 0);
}

void App::openSearch() {
    bool canceled = false;
    std::string res = platform_.openKeyboard(tr("Поиск в библиотеке", "Search library"), libSearch_, 48, canceled);
    if (canceled) {
        dirty_ = true;
        return;
    }
    res = trimCopy(sanitizeUtf8(res, 48, true));
    libSearch_ = res;
    libFocus_ = LibFocus::Grid;
    rebuildVisible();
    ensureGridVisible();
    libScrollRow_ = static_cast<float>(libScrollTargetRow_);
    dirty_ = true;
}

void App::toggleFavorite(const std::string &id) {
    LibraryItem *it = item(id);
    if (!it) return;
    bool fav = !config_.items[id].favorite;
    config_.items[id].favorite = fav;
    saveConfig();
    dirty_ = true;
    std::string title = displayTitle(*it);
    if (fav) {
        showToast((ru() ? "В избранном: " : "Added to favorites: ") + title, 1);
    } else {
        showToast((ru() ? "Убрано из избранного: " : "Removed from favorites: ") + title, 0);
    }
}

void App::activateLibrary() {
    const LibraryItem *sel = selectedLibraryItem();
    if (!sel) return;
    if (sel->type == ObjType::Widget) {
        performDetailAction(0);
    } else {
        requestLaunch(sel->id);
    }
}

void App::performDetailAction(int index) {
    const LibraryItem *sel = selectedLibraryItem();
    if (!sel) return;
    std::string id = sel->id;
    const bool widget = sel->type == ObjType::Widget;
    if (widget) {
        if (index == 0) {
            addItemToDesktop(id, config_.activeDesktop);
        } else if (index == 1) {
            toggleFavorite(id);
        } else if (index == 2) {
            openCardDetails(id);
        }
        return;
    }
    if (index == 0) {
        requestLaunch(id);
    } else if (index == 1) {
        toggleFavorite(id);
    } else if (index == 2) {
        addItemToDesktop(id, config_.activeDesktop);
    } else if (index == 3) {
        openCardDetails(id);
    }
}

void App::navigateLibrary(uint32_t p) {
    if (libFocus_ == LibFocus::Toolbar) {
        if (p & Btn::Back) {
            libFocus_ = LibFocus::Grid;
            dirty_ = true;
            return;
        }
        if (p & Btn::Confirm) {
            if (libToolbarIndex_ == 0) openSearch();
            else if (libToolbarIndex_ == 1) cycleSort();
            else startScan(true);
            return;
        }
        if (p & (Btn::Up | Btn::Down)) {
            if (p & Btn::Down) {
                libFocus_ = LibFocus::Grid;
                dirty_ = true;
            }
            return;
        }
        int dx = (p & Btn::Right ? 1 : 0) - (p & Btn::Left ? 1 : 0);
        if (dx) {
            libToolbarIndex_ = std::clamp(libToolbarIndex_ + dx, 0, 2);
            dirty_ = true;
        }
        return;
    }

    if (libFocus_ == LibFocus::Details) {
        if (p & Btn::Back) {
            libFocus_ = LibFocus::Grid;
            dirty_ = true;
            return;
        }
        if (p & Btn::Left) {
            libFocus_ = LibFocus::Grid;
            dirty_ = true;
            return;
        }
        if (p & Btn::Prev) {
            switchFilter(-1);
            return;
        }
        if (p & Btn::Next) {
            switchFilter(1);
            return;
        }
        if (p & Btn::Rescan) {
            startScan(true);
            return;
        }
        if (p & Btn::Favorite) {
            if (const LibraryItem *sel = selectedLibraryItem()) toggleFavorite(sel->id);
            return;
        }
        if (p & Btn::Context) {
            if (const LibraryItem *sel = selectedLibraryItem()) openLibItemMenu(sel->id);
            return;
        }
        if (p & Btn::Minus) {
            settingsReturn_ = Screen::Library;
            settingsSection_ = 0;
            settingsRow_ = 0;
            screen_ = Screen::Settings;
            dirty_ = true;
            return;
        }
        const LibraryItem *sel = selectedLibraryItem();
        int cnt = sel ? detailActionCount(*sel) : 0;
        if (p & Btn::Confirm) {
            performDetailAction(libDetailAction_);
            return;
        }
        int dy = (p & Btn::Down ? 1 : 0) - (p & Btn::Up ? 1 : 0);
        if (dy && cnt > 0) {
            libDetailAction_ = std::clamp(libDetailAction_ + dy, 0, cnt - 1);
            dirty_ = true;
        }
        return;
    }

    // Grid focus.
    if (p & Btn::Back) {
        screen_ = Screen::Desktop;
        dirty_ = true;
        return;
    }
    if (p & Btn::Prev) {
        switchFilter(-1);
        return;
    }
    if (p & Btn::Next) {
        switchFilter(1);
        return;
    }
    if (p & Btn::Rescan) {
        startScan(true);
        return;
    }
    if (p & Btn::Minus) {
        settingsReturn_ = Screen::Library;
        settingsSection_ = 0;
        settingsRow_ = 0;
        screen_ = Screen::Settings;
        dirty_ = true;
        return;
    }
    if (p & Btn::Plus) {
        if (const LibraryItem *sel = selectedLibraryItem()) openCardDetails(sel->id);
        return;
    }
    if (p & Btn::Favorite) {
        if (const LibraryItem *sel = selectedLibraryItem()) toggleFavorite(sel->id);
        return;
    }
    if (p & Btn::Context) {
        if (const LibraryItem *sel = selectedLibraryItem()) openLibItemMenu(sel->id);
        return;
    }
    if (p & Btn::Confirm) {
        activateLibrary();
        return;
    }
    if (p & (Btn::Up | Btn::Down)) {
        moveGridVertical((p & Btn::Down) ? 1 : -1);
        return;
    }
    int dx = (p & Btn::Right ? 1 : 0) - (p & Btn::Left ? 1 : 0);
    if (dx) moveGridCursor(dx);
}

// ---------------------------------------------------------------------------
// Settings
// ---------------------------------------------------------------------------

int App::settingsRowCount() const {
    switch (settingsSection_) {
    case 0: return 6;
    case 1: return 6;
    case 2: return 8;
    case 3: return 0;
    case 4: return 5;
    default: return 0;
    }
}

std::vector<SettingRow> App::settingRows(int section) const {
    std::vector<SettingRow> rows;
    const int di = config_.desktops.empty() ? 0
                                            : std::clamp(config_.activeDesktop, 0, static_cast<int>(config_.desktops.size()) - 1);
    const Desktop &desk = config_.desktops.empty() ? Desktop{} : config_.desktops[static_cast<size_t>(di)];

    if (section == 0) {
        rows.push_back({SettingRow::Choice, tr("Тема", "Theme"), themeName(config_.theme), true});
        rows.push_back({SettingRow::Choice, tr("Акцент", "Accent"),
                        config_.accent == "auto" ? tr("Авто", "Auto") : accentName(config_.accent), true});
        rows.push_back({SettingRow::Choice, tr("Обои стола", "Desktop wallpaper"), wallpaperName(desk.wallpaper), true});
        rows.push_back({SettingRow::Choice, tr("Язык интерфейса", "Interface language"),
                        config_.language == "ru" ? "Русский" : "English", true});
        rows.push_back({SettingRow::Toggle, tr("Анимации", "Animations"), config_.animations ? tr("Вкл", "On") : tr("Выкл", "Off"),
                        true});
        rows.push_back({SettingRow::Toggle, tr("24-часовой формат", "24-hour clock"),
                        config_.clock24 ? tr("Вкл", "On") : tr("Выкл", "Off"), true});
    } else if (section == 1) {
        const int n = static_cast<int>(config_.desktops.size());
        rows.push_back({SettingRow::Action, tr("Менеджер рабочих столов", "Desktop manager"),
                        tr("Открыть", "Open"), true});
        rows.push_back({SettingRow::Choice, tr("Активный стол", "Active desktop"),
                        std::to_string(di + 1) + " / " + std::to_string(n) + " · " + desk.name, true});
        rows.push_back({SettingRow::Action, tr("Переименовать стол", "Rename desktop"),
                        tr("Изменить…", "Change…"), true});
        rows.push_back({SettingRow::Choice, tr("Обои этого стола", "Wallpaper of this desktop"),
                        wallpaperName(desk.wallpaper), true});
        rows.push_back({SettingRow::Action, tr("Добавить рабочий стол", "Add desktop"),
                        n < kMaxDesktops ? tr("+ Новый стол", "+ New desktop") : tr("Лимит 12", "Limit 12"), n < kMaxDesktops});
        rows.push_back({SettingRow::Danger, tr("Удалить этот стол", "Delete this desktop"),
                        tr("Удалить", "Delete"), n > 1});
    } else if (section == 2) {
        rows.push_back({SettingRow::Action, tr("Обновить сведения", "Refresh information"),
                        tr("Обновить", "Refresh"), true});
        rows.push_back({SettingRow::Info, tr("Версия DeskNX", "DeskNX version"), DESKNX_VERSION, true});
        std::string fw = tr("Недоступно", "Unavailable");
        if (sysInfo_.firmwareKnown) {
            fw = "Atmosphère " + sysInfo_.firmware;
        }
        rows.push_back({SettingRow::Info, tr("Прошивка", "Firmware"), fw, true});
        rows.push_back({SettingRow::Info, tr("Режим запуска", "Launch mode"),
                        sysInfo_.fullApplication ? tr("Полный доступ (приложение)", "Full access (application)")
                                                 : tr("Режим апплета (ограничен)", "Applet mode (limited)"),
                        true});
        rows.push_back({SettingRow::Info, tr("Никнейм консоли", "Console nickname"),
                        statusText(sysInfo_.nicknameKnown, sysInfo_.nickname), true});
        rows.push_back({SettingRow::Info, tr("Память процесса", "Process memory"),
                        sysInfo_.memoryKnown ? formatSize(sysInfo_.memUsed) + " / " + formatSize(sysInfo_.memTotal)
                                             : tr("Недоступно", "Unavailable"),
                        true});
        rows.push_back({SettingRow::Info, tr("Свободное место SD", "SD free space"),
                        sysInfo_.storageKnown ? formatSize(sysInfo_.sdFree) + " " + tr("из", "of") + " " +
                                                    formatSize(sysInfo_.sdTotal)
                                              : tr("Недоступно", "Unavailable"),
                        true});
        rows.push_back({SettingRow::Action, tr("SteamGridDB API key", "SteamGridDB API key"),
                        config_.steamGridDbKey.empty() ? tr("Не задан", "Not set") : tr("Задан", "Set"), true});
    } else if (section == 4) {
        rows.push_back({SettingRow::Info, tr("Версия DeskNX", "DeskNX version"), DESKNX_VERSION, true});
        rows.push_back({SettingRow::Info, tr("Репозиторий", "Repository"), "truegromle-boop/SWIDESKNX", true});
        rows.push_back({SettingRow::Info, tr("Сторонние компоненты", "Third-party components"),
                        "Inter · stb · nlohmann/json", true});
        rows.push_back({SettingRow::Danger, tr("Сбросить оформление", "Reset appearance"),
                        tr("Сбросить", "Reset"), true});
        rows.push_back({SettingRow::Action, tr("Выход из DeskNX", "Exit DeskNX"), tr("Выйти", "Exit"), true});
    }
    return rows;
}

void App::changeTheme(int delta) {
    int n = static_cast<int>(themeDefs().size());
    int idx = indexOfTheme(config_.theme);
    idx = ((idx + delta) % n + n) % n;
    if (config_.theme == themeDefs()[static_cast<size_t>(idx)].id) return;
    config_.theme = themeDefs()[static_cast<size_t>(idx)].id;
    applyPalette();
    if (!config_.desktops.empty()) {
        const int di = std::clamp(config_.activeDesktop, 0, static_cast<int>(config_.desktops.size()) - 1);
        Desktop &d = config_.desktops[static_cast<size_t>(di)];
        std::string wp = config_.theme;
        if (wp == "sunset") wp = "dusk";
        else if (wp == "mint") wp = "forest";
        if (wp == "aurora" || wp == "dusk" || wp == "ocean" || wp == "ember" || wp == "forest" || wp == "mono" ||
            wp == "socoma" || wp == "win98" || wp == "macos" || wp == "psp") {
            if (d.wallpaper != wp) {
                d.wallpaper = wp;
                applyWallpaperNow(true);
            }
        }
    }
    saveConfig();
    dirty_ = true;
    showToast((ru() ? "Тема: " : "Theme: ") + themeName(config_.theme), 0);
}

void App::changeAccent(int delta) {
    int n = static_cast<int>(accentDefs().size());
    int idx = indexOfAccent(config_.accent);
    idx = ((idx + delta) % n + n) % n;
    if (config_.accent == accentDefs()[static_cast<size_t>(idx)].id) return;
    config_.accent = accentDefs()[static_cast<size_t>(idx)].id;
    applyPalette();
    saveConfig();
    dirty_ = true;
    showToast((ru() ? "Акцент: " : "Accent: ") + accentName(config_.accent), 0);
}

void App::changeWallpaper(int delta) {
    if (config_.desktops.empty()) return;
    int di = std::clamp(config_.activeDesktop, 0, static_cast<int>(config_.desktops.size()) - 1);
    Desktop &d = config_.desktops[static_cast<size_t>(di)];
    int n = static_cast<int>(wallpaperDefs().size());
    int idx = indexOfWallpaper(d.wallpaper);
    idx = ((idx + delta) % n + n) % n;
    std::string id = wallpaperDefs()[static_cast<size_t>(idx)].id;
    if (d.wallpaper == id) return;
    d.wallpaper = id;
    applyWallpaperNow(true);
    saveConfig();
    dirty_ = true;
    showToast((ru() ? "Обои: " : "Wallpaper: ") + wallpaperName(id), 0);
}

void App::changeLanguage(int delta) {
    (void)delta;
    std::string next = config_.language == "ru" ? "en" : "ru";
    if (next == config_.language) return;
    config_.language = next;
    platform_.setLanguage(config_.language);
    refreshDate();
    refreshSystem(true);
    rebuildVisible();
    saveConfig();
    dirty_ = true;
    showToast(config_.language == "ru" ? "Язык изменён: Русский" : "Language changed: English", 0);
}

void App::toggleAnimations() {
    config_.animations = !config_.animations;
    if (!config_.animations) {
        wpFade_ = 1.0f;
        wpFrom_ = wpTo_;
        focusAnim_ = 1.0f;
        focusAnimActive_ = false;
        libScrollRow_ = static_cast<float>(libScrollTargetRow_);
    }
    saveConfig();
    dirty_ = true;
    showToast(config_.animations ? tr("Анимации включены", "Animations on") : tr("Анимации выключены", "Animations off"),
              0);
}

void App::toggleClock24() {
    config_.clock24 = !config_.clock24;
    saveConfig();
    dirty_ = true;
    showToast(config_.clock24 ? tr("Формат часов: 24 часа", "Clock format: 24-hour")
                              : tr("Формат часов: 12 часов", "Clock format: 12-hour"),
              0);
}

void App::changeSetting(int delta) {
    if (delta == 0) return;
    auto rows = settingRows(settingsSection_);
    if (settingsRow_ < 0 || settingsRow_ >= static_cast<int>(rows.size())) return;
    if (!rows[static_cast<size_t>(settingsRow_)].enabled) return;
    const int row = settingsRow_;
    if (settingsSection_ == 0) {
        if (row == 0) changeTheme(delta);
        else if (row == 1) changeAccent(delta);
        else if (row == 2) changeWallpaper(delta);
        else if (row == 3) changeLanguage(delta);
        else if (row == 4 || row == 5) {
            bool want = delta > 0;
            bool &flag = (row == 4) ? config_.animations : config_.clock24;
            if (flag == want) return;
            if (row == 4) {
                toggleAnimations();
            } else {
                toggleClock24();
            }
        }
    } else if (settingsSection_ == 1) {
        if (row == 1) switchDesktop(delta, true);
        else if (row == 3) changeWallpaper(delta);
    }
}

void App::activateSetting() {
    auto rows = settingRows(settingsSection_);
    if (settingsRow_ < 0 || settingsRow_ >= static_cast<int>(rows.size())) return;
    if (!rows[static_cast<size_t>(settingsRow_)].enabled) return;
    const int row = settingsRow_;
    if (settingsSection_ == 0) {
        if (row <= 2) changeSetting(1);
        else if (row == 3) changeLanguage(1);
        else if (row == 4) toggleAnimations();
        else if (row == 5) toggleClock24();
    } else if (settingsSection_ == 1) {
        if (row == 0) openDesktopManager();
        else if (row == 1) changeSetting(1);
        else if (row == 2) requestRenameDesktop(config_.activeDesktop);
        else if (row == 3) changeWallpaper(1);
        else if (row == 4) dmAddDesktop();
        else if (row == 5) dmRequestDelete();
    } else if (settingsSection_ == 2) {
        if (row == 0) {
            refreshSystem(true);
            showToast(tr("Сведения обновлены", "Information refreshed"), 1);
        } else if (row == 7) {
            requestSteamGridDbKey();
        }
    } else if (settingsSection_ == 4) {
        if (row == 3) {
            requestResetAppearance();
        } else if (row == 4) {
            saveConfig();
            quitRequested_ = true;
        }
    }
}

void App::navigateSettings(uint32_t p) {
    if (p & Btn::Prev) {
        settingsSection_ = (settingsSection_ + 4) % 5;
        settingsRow_ = 0;
        dirty_ = true;
        return;
    }
    if (p & Btn::Next) {
        settingsSection_ = (settingsSection_ + 1) % 5;
        settingsRow_ = 0;
        dirty_ = true;
        return;
    }
    if (p & Btn::Back) {
        screen_ = settingsReturn_;
        dirty_ = true;
        return;
    }
    if (p & Btn::Confirm) {
        activateSetting();
        return;
    }
    int dy = (p & Btn::Down ? 1 : 0) - (p & Btn::Up ? 1 : 0);
    int dx = (p & Btn::Right ? 1 : 0) - (p & Btn::Left ? 1 : 0);
    if (dy) {
        int cnt = settingsRowCount();
        if (cnt > 0) {
            int nr = std::clamp(settingsRow_ + dy, 0, cnt - 1);
            if (nr != settingsRow_) {
                settingsRow_ = nr;
                dirty_ = true;
            }
        }
    } else if (dx) {
        changeSetting(dx);
    }
}

// ---------------------------------------------------------------------------
// Overlays: menus
// ---------------------------------------------------------------------------

void App::openCardContext(int cardIndex, float ax, float ay) {
    if (config_.desktops.empty()) return;
    Desktop &d = config_.desktops[static_cast<size_t>(config_.activeDesktop)];
    if (cardIndex < 0 || cardIndex >= static_cast<int>(d.cards.size())) return;
    const Card &card = d.cards[static_cast<size_t>(cardIndex)];
    const std::string id = card.itemId;
    LibraryItem *it = item(id);
    const bool isWidget = (it && it->type == ObjType::Widget) || card.snapshotType == ObjType::Widget;
    const bool fav = [&]() {
        auto st = config_.items.find(id);
        return st != config_.items.end() && st->second.favorite;
    }();
    const bool canLaunch = it && it->available && !it->pending && !isWidget;
    const bool avail = it && it->available && !it->pending;
    buildMenu(
        MenuPurpose::CardContext, id,
        [&](std::vector<MenuItem> &items) {
            if (!isWidget) {
                items.push_back({tr("Запустить", "Launch"), avail ? "" : tr("Недоступно", "Unavailable"), canLaunch, false,
                                 false, Icon::Play, true});
            } else {
                items.push_back({tr("Размер…", "Size…"), "", true, false, false, Icon::Resize, true});
            }
            items.push_back({fav ? tr("Убрать из избранного", "Remove from favorites")
                                 : tr("В избранное", "Add to favorites"),
                             "", true, false, false, fav ? Icon::StarFilled : Icon::Star, true});
            items.push_back({tr("Переместить на стол…", "Move to desktop…"), "", true, false, false, Icon::Move, true});
            if (!isWidget)
                items.push_back({tr("Размер…", "Size…"), "", true, false, false, Icon::Resize, true});
            items.push_back({tr("Переименовать", "Rename"), "", true, false, false, Icon::Edit, true});
            if (!isWidget)
                items.push_back({tr("Обложка…", "Cover…"), "", true, false, false, Icon::Sparkles, true});
            items.push_back({tr("Сведения", "Details"), "", true, false, false, Icon::Info, true});
            items.push_back({tr("Убрать с рабочего стола", "Remove from desktop"), "", true, true, false, Icon::Trash,
                             true});
            if (!isWidget && ((it && it->type == ObjType::Game) || (!it && card.snapshotType == ObjType::Game))) {
                items.push_back({tr("Обложка SteamGridDB…", "SteamGridDB cover…"), "", true, false, false, Icon::Sparkles, true});
            }
        },
        true, ax, ay);
    (void)card;
}

void App::openCardSizeMenu(const std::string &itemId, float ax, float ay, bool anchored) {
    if (config_.desktops.empty()) return;
    Desktop &d = config_.desktops[static_cast<size_t>(config_.activeDesktop)];
    int idx = findCardIndex(d, itemId);
    buildMenu(
        MenuPurpose::CardSize, itemId,
        [&](std::vector<MenuItem> &items) {
            for (const Size &sz : kAllowedSizes) {
                bool current = false, can = false;
                if (idx >= 0) {
                    const Card &c = d.cards[static_cast<size_t>(idx)];
                    current = (c.w == sz.w && c.h == sz.h);
                    int oc = 0, orow = 0;
                    can = current || findResizeSpot(d, idx, c.col, c.row, sz.w, sz.h, oc, orow);
                }
                std::string hint = current ? tr("текущий", "current") : (can ? "" : tr("не поместится", "won't fit"));
                items.push_back({sizeLabelRuEn(sz.w, sz.h, ru()), hint, current || can, false, current, Icon::Resize, false});
            }
        },
        anchored, ax, ay);
}

void App::openCardCoverMenu(const std::string &itemId, float ax, float ay, bool anchored) {
    auto st = config_.items.find(itemId);
    std::string cur = (st != config_.items.end() && !st->second.cover.empty()) ? st->second.cover : "auto";
    struct Opt { const char *id; const char *label; const char *labelEn; };
    static const Opt opts[4] = {
        {"auto", "Авто (обложка игры)", "Auto (game art)"},
        {"accent", "Акцентный градиент", "Accent gradient"},
        {"dark", "Тёмная подложка", "Dark backdrop"},
        {"light", "Светлая подложка", "Light backdrop"},
    };
    buildMenu(
        MenuPurpose::CardCover, itemId,
        [&](std::vector<MenuItem> &items) {
            for (const Opt &o : opts) {
                bool c = (cur == o.id);
                items.push_back({ru() ? o.label : o.labelEn, c ? tr("выбрано", "selected") : "", true, false, c, Icon::Check,
                                 false});
            }
        },
        anchored, ax, ay);
}

void App::openCardMoveMenu(const std::string &itemId, float ax, float ay, bool anchored) {
    int n = static_cast<int>(config_.desktops.size());
    buildMenu(
        MenuPurpose::CardMove, itemId,
        [&](std::vector<MenuItem> &items) {
            for (int i = 0; i < n; ++i) {
                const Desktop &d = config_.desktops[static_cast<size_t>(i)];
                bool cur = (i == config_.activeDesktop);
                std::string hint = cur ? tr("текущий", "current")
                                       : (std::to_string(d.cards.size()) + (ru() ? " карт." : " cards"));
                items.push_back({d.name, hint, true, false, cur, Icon::Layers, false});
            }
        },
        anchored, ax, ay);
}

void App::openAddToDesktopMenu(const std::string &itemId) {
    int n = static_cast<int>(config_.desktops.size());
    buildMenu(
        MenuPurpose::AddToDesktop, itemId,
        [&](std::vector<MenuItem> &items) {
            for (int i = 0; i < n; ++i) {
                const Desktop &d = config_.desktops[static_cast<size_t>(i)];
                bool there = findCardIndex(d, itemId) >= 0;
                std::string hint = there ? tr("уже на столе", "already here")
                                         : std::to_string(d.cards.size()) + (ru() ? " карт." : " cards");
                items.push_back({d.name, hint, !there, false, i == config_.activeDesktop, Icon::Layers, false});
            }
        },
        false, 0.0f, 0.0f);
}

void App::openLibItemMenu(const std::string &itemId) {
    LibraryItem *it = item(itemId);
    if (!it) return;
    const bool widget = it->type == ObjType::Widget;
    const bool avail = it->available && !it->pending;
    const bool fav = [&]() {
        auto st = config_.items.find(itemId);
        return st != config_.items.end() && st->second.favorite;
    }();
    std::string title = displayTitle(*it);
    buildMenu(
        MenuPurpose::LibItemMenu, itemId,
        [&](std::vector<MenuItem> &items) {
            (void)title;
            if (!widget) {
                items.push_back({tr("Запустить", "Launch"), avail ? "" : tr("Недоступно", "Unavailable"), avail, false, false,
                                 Icon::Play, true});
            }
            items.push_back({tr("На рабочий стол…", "Add to desktop…"), "", true, false, false, Icon::Home, true});
            items.push_back({fav ? tr("Убрать из избранного", "Remove from favorites")
                                 : tr("В избранное", "Add to favorites"),
                             "", true, false, false, fav ? Icon::StarFilled : Icon::Star, true});
            items.push_back({tr("Сведения", "Details"), "", true, false, false, Icon::Info, true});
            if (!widget && it->type == ObjType::Game) {
                items.push_back({tr("Обложка SteamGridDB…", "SteamGridDB cover…"), "", true, false, false, Icon::Sparkles, true});
            }
        },
        false, 0.0f, 0.0f);
}

bool App::addItemToDesktop(const std::string &itemId, int desktopIndex) {
    LibraryItem *it = item(itemId);
    if (!it) return false;
    if (desktopIndex < 0 || desktopIndex >= static_cast<int>(config_.desktops.size())) return false;
    Desktop &d = config_.desktops[static_cast<size_t>(desktopIndex)];
    if (findCardIndex(d, itemId) >= 0) {
        showToast(tr("Уже на этом столе", "Already on this desktop"), 0);
        dirty_ = true;
        return false;
    }
    int w = 2, h = 2;
    defaultSizeFor(*it, w, h);
    if (!placeCard(d, itemId, it->type, displayTitle(*it), w, h)) {
        showToast(tr("Недостаточно места на столе", "Not enough room on this desktop"), 2);
        dirty_ = true;
        return false;
    }
    if (desktopIndex == config_.activeDesktop && screen_ == Screen::Desktop) {
        // Focus the new card if the desktop is currently shown behind the library overlay.
    }
    saveConfig();
    rebuildVisible();
    dirty_ = true;
    showToast((ru() ? "Добавлено на стол «" : "Added to desktop \"") + d.name + "»", 1);
    return true;
}

void App::rebuildMenuForReturn(MenuPurpose p, const std::string &subjectId) {
    if (p == MenuPurpose::CardContext && !config_.desktops.empty()) {
        Desktop &d = config_.desktops[static_cast<size_t>(config_.activeDesktop)];
        int idx = findCardIndex(d, subjectId);
        if (idx >= 0) {
            RectF r = cardScreenRect(d.cards[static_cast<size_t>(idx)]);
            openCardContext(idx, r.x + r.w * 0.55f, r.y + 40.0f);
            return;
        }
    }
    overlay_ = Overlay::None;
    dirty_ = true;
}

void App::closeMenuOrBack() {
    if (overlay_ != Overlay::Menu) {
        overlay_ = Overlay::None;
        dirty_ = true;
        return;
    }
    switch (menu_.purpose) {
    case MenuPurpose::CardSize:
    case MenuPurpose::CardCover:
    case MenuPurpose::CardMove:
        rebuildMenuForReturn(MenuPurpose::CardContext, menu_.subjectId);
        return;
    case MenuPurpose::AddToDesktop: {
        const std::string subj = menu_.subjectId;
        if (items_.count(subj)) {
            openLibItemMenu(subj);
        } else {
            rebuildMenuForReturn(MenuPurpose::CardContext, subj);
        }
        return;
    }
    default:
        overlay_ = Overlay::None;
        dirty_ = true;
        return;
    }
}

void App::navigateMenu(uint32_t p) {
    if (p & Btn::Back) {
        closeMenuOrBack();
        return;
    }
    if (p & Btn::Confirm) {
        activateMenuItem(menu_.index);
        return;
    }
    int dir = 0;
    if (p & (Btn::Down | Btn::Right)) dir = 1;
    else if (p & (Btn::Up | Btn::Left)) dir = -1;
    if (!dir) return;
    int n = static_cast<int>(menu_.items.size());
    if (n <= 0) return;
    for (int k = 0; k < n; ++k) {
        menu_.index = (menu_.index + dir + n) % n;
        if (menu_.items[static_cast<size_t>(menu_.index)].enabled) break;
    }
    dirty_ = true;
}

void App::applyCardSize(const std::string &itemId, int w, int h) {
    if (config_.desktops.empty()) return;
    Desktop &d = config_.desktops[static_cast<size_t>(config_.activeDesktop)];
    int idx = findCardIndex(d, itemId);
    if (idx < 0) {
        overlay_ = Overlay::None;
        dirty_ = true;
        return;
    }
    Card &c = d.cards[static_cast<size_t>(idx)];
    if (c.w == w && c.h == h) {
        overlay_ = Overlay::None;
        dirty_ = true;
        return;
    }
    int col = 0, row = 0;
    if (!findResizeSpot(d, idx, c.col, c.row, w, h, col, row)) {
        overlay_ = Overlay::None;
        showToast(tr("Не удалось изменить размер: нет свободного места", "Could not resize: no free space"), 2);
        return;
    }
    c.col = col;
    c.row = row;
    c.w = w;
    c.h = h;
    if (editMode_ && heldCard_ == idx) {
        heldCard_ = -1;
        editCursorCol_ = col;
        editCursorRow_ = row;
    }
    deskFocusIndex_ = idx;
    overlay_ = Overlay::None;
    saveConfig();
    dirty_ = true;
    showToast((ru() ? "Размер: " : "Size: ") + std::to_string(w) + "×" + std::to_string(h), 1);
}

void App::activateMenuItem(int index) {
    if (index < 0 || index >= static_cast<int>(menu_.items.size())) return;
    if (!menu_.items[static_cast<size_t>(index)].enabled) return;
    const MenuPurpose purpose = menu_.purpose;
    const std::string subject = menu_.subjectId;
    LibraryItem *it = item(subject);

    auto favoriteAndClose = [&]() {
        overlay_ = Overlay::None;
        toggleFavorite(subject);
    };
    auto anchorForSubject = [&](float &ax, float &ay) {
        ax = 0.0f;
        ay = 0.0f;
        if (config_.desktops.empty()) return;
        Desktop &d = config_.desktops[static_cast<size_t>(config_.activeDesktop)];
        int idx = findCardIndex(d, subject);
        if (idx >= 0) {
            RectF r = cardScreenRect(d.cards[static_cast<size_t>(idx)]);
            ax = r.x + r.w * 0.55f;
            ay = r.y + 40.0f;
        }
    };

    if (purpose == MenuPurpose::CardContext) {
        const bool isWidget = (it && it->type == ObjType::Widget);
        float ax = 0.0f, ay = 0.0f;
        anchorForSubject(ax, ay);
        if (!isWidget) {
            switch (index) {
            case 0: requestLaunch(subject); return;
            case 1: favoriteAndClose(); return;
            case 2: openCardMoveMenu(subject, ax, ay, true); return;
            case 3: openCardSizeMenu(subject, ax, ay, true); return;
            case 4:
                overlay_ = Overlay::None;
                dirty_ = true;
                requestRenameCard(subject);
                return;
            case 5: openCardCoverMenu(subject, ax, ay, true); return;
            case 6: openCardDetails(subject); return;
            case 7:
                if (!config_.desktops.empty()) {
                    Desktop &d = config_.desktops[static_cast<size_t>(config_.activeDesktop)];
                    deskFocusIndex_ = findCardIndex(d, subject);
                }
                removeFocusedCard();
                return;
            case 8:
                openSteamGridPicker(subject);
                return;
            default: return;
            }
        } else {
            switch (index) {
            case 0: openCardSizeMenu(subject, ax, ay, true); return;
            case 1: favoriteAndClose(); return;
            case 2: openCardMoveMenu(subject, ax, ay, true); return;
            case 3:
                overlay_ = Overlay::None;
                dirty_ = true;
                requestRenameCard(subject);
                return;
            case 4: openCardDetails(subject); return;
            case 5:
                if (!config_.desktops.empty()) {
                    Desktop &d = config_.desktops[static_cast<size_t>(config_.activeDesktop)];
                    deskFocusIndex_ = findCardIndex(d, subject);
                }
                removeFocusedCard();
                return;
            default: return;
            }
        }
    } else if (purpose == MenuPurpose::CardSize) {
        if (index >= 0 && index < 6) applyCardSize(subject, kAllowedSizes[index].w, kAllowedSizes[index].h);
        return;
    } else if (purpose == MenuPurpose::CardCover) {
        static const char *styles[4] = {"auto", "accent", "dark", "light"};
        if (index >= 0 && index < 4) {
            config_.items[subject].cover = styles[index];
            overlay_ = Overlay::None;
            saveConfig();
            dirty_ = true;
            showToast(tr("Обложка обновлена", "Cover updated"), 1);
        }
        return;
    } else if (purpose == MenuPurpose::CardMove) {
        if (!config_.desktops.empty()) {
            Desktop &d = config_.desktops[static_cast<size_t>(config_.activeDesktop)];
            int idx = findCardIndex(d, subject);
            if (idx >= 0) moveCardToDesktop(idx, index);
        }
        return;
    } else if (purpose == MenuPurpose::LibItemMenu) {
        if (!it) {
            overlay_ = Overlay::None;
            return;
        }
        const bool widget = it->type == ObjType::Widget;
        if (!widget) {
            switch (index) {
            case 0: requestLaunch(subject); return;
            case 1: openAddToDesktopMenu(subject); return;
            case 2: favoriteAndClose(); return;
            case 3: openCardDetails(subject); return;
            case 4: openSteamGridPicker(subject); return;
            default: return;
            }
        } else {
            switch (index) {
            case 0: openAddToDesktopMenu(subject); return;
            case 1: favoriteAndClose(); return;
            case 2: openCardDetails(subject); return;
            default: return;
            }
        }
    } else if (purpose == MenuPurpose::AddToDesktop) {
        int target = index;
        bool ok = addItemToDesktop(subject, target);
        overlay_ = Overlay::None;
        if (ok && screen_ == Screen::Library) {
            libFocus_ = LibFocus::Grid;
        }
        dirty_ = true;
        return;
    }
}

void App::openCardDetails(const std::string &itemId) {
    if (!items_.count(itemId)) {
        // Card on a desktop whose library entry has not been discovered (yet): build a placeholder from the snapshot.
        for (const Desktop &d : config_.desktops) {
            for (const Card &c : d.cards) {
                if (c.itemId == itemId) {
                    ensurePlaceholder(itemId, c.snapshotType, c.snapshotTitle);
                }
            }
        }
    }
    if (!items_.count(itemId)) return;
    inspectId_ = itemId;
    overlay_ = Overlay::Details;
    dirty_ = true;
}

// ---------------------------------------------------------------------------
// Overlays: desktop manager / confirm / renaming
// ---------------------------------------------------------------------------

void App::openDesktopManager() {
    overlay_ = Overlay::DesktopManager;
    dmFocus_ = std::clamp(config_.activeDesktop, 0, std::max(0, static_cast<int>(config_.desktops.size()) - 1));
    editMode_ = false;
    heldCard_ = -1;
    dirty_ = true;
}

void App::navigateDesktopManager(uint32_t p) {
    const int n = static_cast<int>(config_.desktops.size());
    const int total = n + (n < kMaxDesktops ? 1 : 0);
    if (p & Btn::Back) {
        overlay_ = Overlay::None;
        dirty_ = true;
        return;
    }
    if (p & Btn::Confirm) {
        activateDesktopManager();
        return;
    }
    if (p & Btn::Context) {
        dmRequestDelete();
        return;
    }
    if (p & Btn::Favorite) {
        dmRequestRename();
        return;
    }
    if (p & Btn::Plus) {
        dmAddDesktop();
        return;
    }
    if (total <= 0) return;
    int focus = std::clamp(dmFocus_, 0, total - 1);
    int nf = focus;
    if (p & Btn::Right) {
        if ((focus % 4) < 3 && focus + 1 < total) nf = focus + 1;
    } else if (p & Btn::Left) {
        if ((focus % 4) > 0) nf = focus - 1;
    } else if (p & Btn::Down) {
        if (focus + 4 < total) nf = focus + 4;
    } else if (p & Btn::Up) {
        if (focus - 4 >= 0) nf = focus - 4;
    } else if (p & Btn::Next) {
        switchDesktop(1, true);
        return;
    } else if (p & Btn::Prev) {
        switchDesktop(-1, true);
        return;
    }
    if (nf != dmFocus_) {
        dmFocus_ = nf;
        dirty_ = true;
    }
}

void App::activateDesktopManager() {
    const int n = static_cast<int>(config_.desktops.size());
    if (dmFocus_ == n && n < kMaxDesktops) {
        dmAddDesktop();
        return;
    }
    if (dmFocus_ < 0 || dmFocus_ >= n) return;
    config_.activeDesktop = dmFocus_;
    overlay_ = Overlay::None;
    screen_ = Screen::Desktop;
    onEnterDesktop();
    saveConfig();
    dirty_ = true;
}

void App::dmAddDesktop() {
    int n = static_cast<int>(config_.desktops.size());
    if (n >= kMaxDesktops) {
        showToast(tr("Достигнут лимит: 12 рабочих столов", "Limit reached: 12 desktops"), 2);
        return;
    }
    Desktop d;
    d.name = (ru() ? "Стол " : "Desktop ") + std::to_string(n + 1);
    const auto &wps = wallpaperDefs();
    d.wallpaper = wps[static_cast<size_t>(n % static_cast<int>(wps.size()))].id;
    config_.desktops.push_back(std::move(d));
    config_.activeDesktop = n;
    bool inManager = (overlay_ == Overlay::DesktopManager);
    onEnterDesktop();
    if (inManager) dmFocus_ = n;
    saveConfig();
    dirty_ = true;
    showToast(tr("Рабочий стол добавлен", "Desktop added"), 1);
}

void App::dmRequestDelete() {
    int n = static_cast<int>(config_.desktops.size());
    if (n <= 1) {
        showToast(tr("Нельзя удалить единственный рабочий стол", "The only desktop cannot be deleted"), 2);
        return;
    }
    bool inManager = (overlay_ == Overlay::DesktopManager);
    int target = inManager ? dmFocus_ : config_.activeDesktop;
    if (target < 0 || target >= n) {
        showToast(tr("Выберите рабочий стол", "Select a desktop"), 0);
        return;
    }
    ConfirmState cs;
    cs.title = tr("Удалить рабочий стол?", "Delete desktop?");
    cs.message = (ru() ? "Стол «" : "Desktop \"") + config_.desktops[static_cast<size_t>(target)].name +
                 tr("» и его карточки будут удалены. Игры, Homebrew и файлы на консоли останутся на месте.",
                    "\" and its cards will be removed. Games, homebrew and files on the console are kept.");
    cs.confirmLabel = tr("Удалить", "Delete");
    cs.cancelLabel = tr("Отмена", "Cancel");
    cs.action = ConfirmAction::DeleteDesktop;
    cs.payload = target;
    cs.destructive = true;
    cs.showCancel = true;
    cs.focus = 1;
    cs.returnTo = inManager ? Overlay::DesktopManager : Overlay::None;
    openConfirm(cs);
}

void App::dmRequestRename() {
    int n = static_cast<int>(config_.desktops.size());
    int target = (overlay_ == Overlay::DesktopManager) ? dmFocus_ : config_.activeDesktop;
    if (target < 0 || target >= n) {
        showToast(tr("Выберите рабочий стол", "Select a desktop"), 0);
        return;
    }
    requestRenameDesktop(target);
}

void App::openConfirm(const ConfirmState &cs) {
    confirm_ = cs;
    overlay_ = Overlay::Confirm;
    toast_.active = false;
    dirty_ = true;
}

void App::activateConfirm() {
    confirm_.focus = 0;
    performConfirm();
}

void App::cancelConfirm() {
    overlay_ = confirm_.returnTo;
    confirm_.action = ConfirmAction::None;
    dirty_ = true;
}

void App::performConfirm() {
    ConfirmAction act = confirm_.action;
    confirm_.action = ConfirmAction::None;
    if (act == ConfirmAction::DeleteDesktop) {
        int n = static_cast<int>(config_.desktops.size());
        int idx = confirm_.payload;
        Overlay ret = confirm_.returnTo;
        if (idx >= 0 && idx < n && n > 1) {
            config_.desktops.erase(config_.desktops.begin() + idx);
            if (config_.activeDesktop > idx) {
                config_.activeDesktop--;
            } else if (config_.activeDesktop >= static_cast<int>(config_.desktops.size())) {
                config_.activeDesktop = static_cast<int>(config_.desktops.size()) - 1;
                onEnterDesktop();
            } else if (config_.activeDesktop == idx) {
                config_.activeDesktop = std::min(idx, static_cast<int>(config_.desktops.size()) - 1);
                onEnterDesktop();
            }
            if (ret == Overlay::DesktopManager) {
                dmFocus_ = std::clamp(dmFocus_, 0, static_cast<int>(config_.desktops.size()) - 1);
            }
            saveConfig();
            showToast(tr("Рабочий стол удалён", "Desktop deleted"), 1);
        }
        overlay_ = ret;
        dirty_ = true;
        return;
    }
    if (act == ConfirmAction::ResetAppearance) {
        config_.theme = "aurora";
        config_.accent = "auto";
        config_.animations = true;
        config_.clock24 = true;
        for (Desktop &d : config_.desktops) d.wallpaper = "aurora";
        applyPalette();
        applyWallpaperNow(true);
        saveConfig();
        overlay_ = confirm_.returnTo;
        dirty_ = true;
        showToast(tr("Оформление сброшено", "Appearance reset"), 1);
        return;
    }
    overlay_ = confirm_.returnTo;
    dirty_ = true;
}

void App::requestResetAppearance() {
    ConfirmState cs;
    cs.title = tr("Сбросить оформление?", "Reset appearance?");
    cs.message = tr("Тема, акцент, обои и анимации вернутся к значениям по умолчанию. Раскладка, избранное и файлы "
                    "останутся без изменений.",
                    "Theme, accent, wallpapers and animations will return to defaults. Layout, favorites and files are "
                    "kept.");
    cs.confirmLabel = tr("Сбросить", "Reset");
    cs.cancelLabel = tr("Отмена", "Cancel");
    cs.action = ConfirmAction::ResetAppearance;
    cs.destructive = false;
    cs.showCancel = true;
    cs.focus = 1;
    cs.returnTo = Overlay::None;
    openConfirm(cs);
}

void App::requestRenameDesktop(int index) {
    if (index < 0 || index >= static_cast<int>(config_.desktops.size())) return;
    bool canceled = true;
    std::string res = platform_.openKeyboard(tr("Переименовать рабочий стол", "Rename desktop"),
                                             config_.desktops[static_cast<size_t>(index)].name, 24, canceled);
    if (canceled) {
        dirty_ = true;
        return;
    }
    res = trimCopy(sanitizeUtf8(res, 24, true));
    if (res.empty()) {
        showToast(tr("Имя не может быть пустым", "The name cannot be empty"), 2);
        return;
    }
    if (res == config_.desktops[static_cast<size_t>(index)].name) return;
    config_.desktops[static_cast<size_t>(index)].name = res;
    saveConfig();
    dirty_ = true;
    showToast(tr("Рабочий стол переименован", "Desktop renamed"), 1);
}

void App::requestRenameCard(const std::string &itemId) {
    LibraryItem *it = item(itemId);
    if (!it) return;
    bool canceled = true;
    std::string res = platform_.openKeyboard(tr("Переименовать карточку", "Rename card"), displayTitle(*it), 48, canceled);
    if (canceled) {
        dirty_ = true;
        return;
    }
    res = trimCopy(sanitizeUtf8(res, 48, true));
    auto st = config_.items.find(itemId);
    if (res.empty()) {
        if (st != config_.items.end() && !st->second.customTitle.empty()) {
            st->second.customTitle.clear();
            saveConfig();
            rebuildVisible();
            dirty_ = true;
            showToast(tr("Имя сброшено", "Name reset"), 1);
        }
        return;
    }
    if (st != config_.items.end() && st->second.customTitle == res) return;
    config_.items[itemId].customTitle = res;
    saveConfig();
    rebuildVisible();
    dirty_ = true;
    showToast(tr("Карточка переименована", "Card renamed"), 1);
}
