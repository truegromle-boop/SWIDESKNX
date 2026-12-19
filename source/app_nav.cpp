#include "app.h"
#include "log.h"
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

// Menu action ids for the dynamic card/library menus (MenuItem::action).
enum MenuActionId : int {
    ActNone = 0,
    ActLaunch,
    ActCloseSuspended,
    ActFavorite,
    ActMoveDesktop,
    ActSize,
    ActCover,
    ActDetails,
    ActRemoveDesktop,
    ActAddToDesktop,
    ActRename,
    ActSteamGrid,
    ActDeleteConsole,
};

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

void App::ensureAlbumWallpapersLoaded() {
    for (Desktop &d : config_.desktops) {
        if (!isAlbumWallpaperId(d.wallpaper)) continue;
        if (hasCustomWallpaper(d.wallpaper)) continue;
        const std::string path = d.wallpaper.substr(6);
        Image img;
        const bool ok = platform_.loadAlbumScreenshot(path, 960, img) && img.valid();
        LOG_INFO("app: album wallpaper %s loaded=%d", path.c_str(), ok ? 1 : 0);
        if (ok) setCustomWallpaper(d.wallpaper, std::move(img));
        else d.wallpaper = "aurora"; // screenshot from gallery is gone: fall back honestly
    }
}

void App::applyWallpaperNow(bool animate) {
    (void)animate;
    if (config_.desktops.empty()) return;
    int di = std::clamp(config_.activeDesktop, 0, static_cast<int>(config_.desktops.size()) - 1);
    const std::string target = config_.desktops[static_cast<size_t>(di)].wallpaper;
    if (isAlbumWallpaperId(target) && !hasCustomWallpaper(target)) {
        trimPageHistory();
        Image img;
        if (platform_.loadAlbumScreenshot(target.substr(6), 960, img) && img.valid()) {
            setCustomWallpaper(target, std::move(img));
            bgCacheValid_ = false;
            bgHistory_.clear(); // Drop any placeholder cached under this ID.
        } else {
            LOG_WARN("app: album wallpaper decode failed %s", target.c_str());
        }
    }
    // Wallpaper changes are covered by the lightweight frame transition compositor
    // (fade/slide); never double-draw two scaled wallpapers per frame.
    wpFrom_ = wpTo_ = target;
    wpFade_ = 1.0f;
    lockBgCacheValid_ = false;
    dirty_ = true;
}

void App::setDesktopWallpaper(const std::string &id) {
    if (config_.desktops.empty()) return;
    const int di = std::clamp(config_.activeDesktop, 0, static_cast<int>(config_.desktops.size()) - 1);
    Desktop &d = config_.desktops[static_cast<size_t>(di)];
    if (d.wallpaper == id) return;
    d.wallpaper = id;
    applyWallpaperNow(true);
    saveConfig();
    dirty_ = true;
}

void App::openWallpaperPicker() {
    overlay_ = Overlay::Wallpapers;
    focusArea_ = FocusArea::Content;
    wpicker_ = WallpaperPickerState{};
    wpicker_.shots = platform_.listAlbumScreenshots();
    wpicker_.thumbs.resize(wpicker_.shots.size());
    wpicker_.thumbState.assign(wpicker_.shots.size(), 0);
    std::string current = "aurora";
    if (!config_.desktops.empty()) {
        const int di = std::clamp(config_.activeDesktop, 0, static_cast<int>(config_.desktops.size()) - 1);
        current = config_.desktops[static_cast<size_t>(di)].wallpaper;
    }
    if (isAlbumWallpaperId(current)) {
        wpicker_.tab = 1;
        for (int i = 0; i < static_cast<int>(wpicker_.shots.size()); ++i) {
            if ("album:" + wpicker_.shots[static_cast<size_t>(i)].path == current) {
                wpicker_.focus[1] = i;
                break;
            }
        }
    } else {
        wpicker_.tab = 0;
        wpicker_.focus[0] = std::clamp(indexOfWallpaper(current), 0,
                                       std::max(0, static_cast<int>(wallpaperDefs().size()) - 1));
    }
    for (int tab = 0; tab < 2; ++tab) {
        const int count = tab == 0 ? static_cast<int>(wallpaperDefs().size())
                                   : static_cast<int>(wpicker_.shots.size());
        const int rows = std::max(1, (count + 3) / 4);
        const int row = (count > 0 ? std::clamp(wpicker_.focus[tab], 0, count - 1) : 0) / 4;
        wpicker_.topRow[tab] = std::clamp(row >= 2 ? row - 1 : 0, 0, std::max(0, rows - 2));
    }
    dirty_ = true;
}

void App::updateWallpaperThumbs() {
    if (wpicker_.tab != 1 || wpicker_.shots.empty()) return;
    const int total = static_cast<int>(wpicker_.shots.size());
    const int top = wpicker_.topRow[1];
    const int first = std::max(0, top * 4);
    const int last = std::min(total - 1, (top + 2) * 4 - 1);
    for (int i = first; i <= last; ++i) {
        if (wpicker_.thumbState[static_cast<size_t>(i)] != 0) continue;
        Image img;
        trimPageHistory();
        const bool ok = platform_.loadAlbumScreenshot(wpicker_.shots[static_cast<size_t>(i)].path, 256, img) &&
                        img.valid();
        if (ok) {
            wpicker_.thumbs[static_cast<size_t>(i)] = std::move(img);
            wpicker_.thumbState[static_cast<size_t>(i)] = 2;
        } else {
            wpicker_.thumbState[static_cast<size_t>(i)] = 3;
        }
        dirty_ = true;
        return; // one decode per frame keeps navigation responsive
    }
}

void App::navigateWallpaperPicker(uint32_t p) {
    if (p & (Btn::Back | Btn::Context)) {
        overlay_ = Overlay::None;
        dirty_ = true;
        return;
    }
    if (p & (Btn::Prev | Btn::Next)) {
        wpicker_.tab = 1 - wpicker_.tab;
        bumpFocus();
        dirty_ = true;
        return;
    }
    const int count = wpicker_.tab == 0 ? static_cast<int>(wallpaperDefs().size())
                                        : static_cast<int>(wpicker_.shots.size());
    if (count <= 0) {
        if (p & (Btn::Confirm | Btn::Back)) {
            overlay_ = Overlay::None;
            dirty_ = true;
        }
        return;
    }
    int idx = std::clamp(wpicker_.focus[wpicker_.tab], 0, count - 1);
    const int row = idx / 4, col = idx % 4;
    const int totalRows = (count + 3) / 4;
    const int dx = (p & Btn::Right ? 1 : 0) - (p & Btn::Left ? 1 : 0);
    const int dy = (p & Btn::Down ? 1 : 0) - (p & Btn::Up ? 1 : 0);
    if (dx || dy) {
        if (dx) {
            const int nc = col + dx;
            if (nc >= 0 && nc < 4) {
                const int ni = row * 4 + nc;
                if (ni < count) idx = ni;
            }
        }
        if (dy) {
            const int nr = std::clamp(row + dy, 0, totalRows - 1);
            int ni = nr * 4 + col;
            if (ni >= count) ni = count - 1;
            if (ni >= 0) idx = ni;
        }
        if (idx != wpicker_.focus[wpicker_.tab]) {
            wpicker_.focus[wpicker_.tab] = idx;
            bumpFocus();
            const int nr = idx / 4;
            int &top = wpicker_.topRow[wpicker_.tab];
            if (nr < top) top = nr;
            if (nr >= top + 2) top = nr - 1;
            top = std::clamp(top, 0, std::max(0, totalRows - 2));
            dirty_ = true;
        }
        return;
    }
    if (p & Btn::Confirm) {
        std::string chosen;
        if (wpicker_.tab == 0) {
            if (idx < static_cast<int>(wallpaperDefs().size())) chosen = wallpaperDefs()[static_cast<size_t>(idx)].id;
        } else if (idx < static_cast<int>(wpicker_.shots.size())) {
            chosen = "album:" + wpicker_.shots[static_cast<size_t>(idx)].path;
        }
        if (!chosen.empty()) {
            setDesktopWallpaper(chosen);
            const std::string name = wallpaperName(chosen);
            overlay_ = Overlay::None;
            dirty_ = true;
            showToast((ru() ? "Обои: " : "Wallpaper: ") + name, 0);
        }
    }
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
    if (wrap && config_.desktopWrap) {
        idx = ((idx % n) + n) % n;
    } else {
        idx = std::clamp(idx, 0, n - 1);
    }
    if (idx == config_.activeDesktop) return;
    pendingSlideDir_ = delta > 0 ? 1 : -1;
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

bool App::moveDesktopFocus(int dx, int dy) {
    if (config_.desktops.empty()) return false;
    const Desktop &d = config_.desktops[static_cast<size_t>(config_.activeDesktop)];
    if (d.cards.empty()) {
        deskFocusIndex_ = -1;
        return false;
    }
    if (deskFocusIndex_ < 0 || deskFocusIndex_ >= static_cast<int>(d.cards.size())) {
        deskFocusIndex_ = 0;
        bumpFocus();
        dirty_ = true;
        return true;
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
        bumpFocus();
        dirty_ = true;
        return true;
    }
    return false;
}

void App::enterEditMode() {
    if (config_.desktops.empty()) return;
    editMode_ = true;
    heldCard_ = -1;
    heldOrigDesktop_ = -1;
    editTouchDrag_ = false;
    editTouchMoved_ = false;
    editTouchTapCandidate_ = false;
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
    if (heldCard_ >= 0 && !config_.desktops.empty() && heldOrigDesktop_ >= 0 &&
        heldOrigDesktop_ == config_.activeDesktop) {
        Desktop &d = config_.desktops[static_cast<size_t>(config_.activeDesktop)];
        if (heldCard_ < static_cast<int>(d.cards.size())) {
            Card &c = d.cards[static_cast<size_t>(heldCard_)];
            c.col = heldOrigCol_;
            c.row = heldOrigRow_;
        }
    }
    heldCard_ = -1;
    heldOrigDesktop_ = -1;
    editTouchDrag_ = false;
    editTouchMoved_ = false;
    editTouchTapCandidate_ = false;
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

void App::beginHeldCard(int index) {
    if (config_.desktops.empty()) return;
    Desktop &d = config_.desktops[static_cast<size_t>(config_.activeDesktop)];
    if (index < 0 || index >= static_cast<int>(d.cards.size())) return;
    const Card &c = d.cards[static_cast<size_t>(index)];
    heldCard_ = index;
    heldOrigDesktop_ = config_.activeDesktop;
    heldSnapshot_ = c;
    heldOrigCol_ = c.col;
    heldOrigRow_ = c.row;
    editCursorCol_ = c.col;
    editCursorRow_ = c.row;
    deskFocusIndex_ = index;
    dirty_ = true;
}

bool App::dropHeldCard() {
    if (config_.desktops.empty() || heldCard_ < 0 || heldOrigDesktop_ < 0) return false;
    if (heldOrigDesktop_ < 0 || heldOrigDesktop_ >= static_cast<int>(config_.desktops.size())) return false;
    const int w = heldSnapshot_.w, h = heldSnapshot_.h;
    editCursorCol_ = std::clamp(editCursorCol_, 0, kGridCols - w);
    editCursorRow_ = std::clamp(editCursorRow_, 0, kGridRows - h);
    if (config_.activeDesktop == heldOrigDesktop_) {
        Desktop &d = config_.desktops[static_cast<size_t>(config_.activeDesktop)];
        if (heldCard_ >= static_cast<int>(d.cards.size())) return false;
        if (!cardFits(d, editCursorCol_, editCursorRow_, w, h, heldCard_)) return false;
        Card &c = d.cards[static_cast<size_t>(heldCard_)];
        c.col = editCursorCol_;
        c.row = editCursorRow_;
        deskFocusIndex_ = heldCard_;
        heldCard_ = -1;
        heldOrigDesktop_ = -1;
        editTouchDrag_ = false;
        editTouchMoved_ = false;
        editTouchTapCandidate_ = false;
        saveConfig();
        dirty_ = true;
        return true;
    }
    Desktop &src = config_.desktops[static_cast<size_t>(heldOrigDesktop_)];
    Desktop &dst = config_.desktops[static_cast<size_t>(config_.activeDesktop)];
    if (heldCard_ >= static_cast<int>(src.cards.size())) return false;
    if (findCardIndex(dst, heldSnapshot_.itemId) >= 0) return false;
    if (!cardFits(dst, editCursorCol_, editCursorRow_, w, h)) return false;
    Card moved = heldSnapshot_;
    moved.col = editCursorCol_;
    moved.row = editCursorRow_;
    src.cards.erase(src.cards.begin() + heldCard_);
    dst.cards.push_back(moved);
    deskFocusIndex_ = static_cast<int>(dst.cards.size()) - 1;
    heldCard_ = -1;
    heldOrigDesktop_ = -1;
    editTouchDrag_ = false;
    editTouchMoved_ = false;
    editTouchTapCandidate_ = false;
    saveConfig();
    dirty_ = true;
    showToast((ru() ? "Перенесено на стол «" : "Moved to desktop \"") + dst.name + "»", 1);
    return true;
}

void App::editPickOrDrop() {
    if (config_.desktops.empty()) return;
    if (heldCard_ >= 0) {
        if (!dropHeldCard()) {
            showToast(tr("Сюда плитка не помещается", "The tile does not fit here"), 2);
        }
        return;
    }
    int idx = cardAtCell(editCursorCol_, editCursorRow_);
    if (idx >= 0) {
        beginHeldCard(idx);
    } else {
        showToast(tr("Здесь нет плитки", "There is no tile here"), 0);
    }
}

void App::editMoveHeld(int dx, int dy) {
    if (config_.desktops.empty()) return;
    if (heldCard_ >= 0) {
        editCursorCol_ = std::clamp(editCursorCol_ + dx, 0, kGridCols - heldSnapshot_.w);
        editCursorRow_ = std::clamp(editCursorRow_ + dy, 0, kGridRows - heldSnapshot_.h);
    } else {
        editCursorCol_ = std::clamp(editCursorCol_ + dx, 0, kGridCols - 1);
        editCursorRow_ = std::clamp(editCursorRow_ + dy, 0, kGridRows - 1);
        int idx = cardAtCell(editCursorCol_, editCursorRow_);
        deskFocusIndex_ = idx;
    }
    dirty_ = true;
}

void App::switchDesktopWhileHolding(int delta, bool wrap) {
    const int n = static_cast<int>(config_.desktops.size());
    if (n <= 1) return;
    int idx = config_.activeDesktop + delta;
    if (wrap && config_.desktopWrap) idx = ((idx % n) + n) % n;
    else idx = std::clamp(idx, 0, n - 1);
    if (idx == config_.activeDesktop) return;
    config_.activeDesktop = idx;
    pendingSlideDir_ = delta > 0 ? 1 : -1;
    if (heldCard_ >= 0 && heldOrigDesktop_ >= 0) {
        editCursorCol_ = std::clamp(editCursorCol_, 0, kGridCols - heldSnapshot_.w);
        editCursorRow_ = std::clamp(editCursorRow_, 0, kGridRows - heldSnapshot_.h);
    } else {
        const Desktop &d = config_.desktops[static_cast<size_t>(idx)];
        if (deskFocusIndex_ >= 0 && deskFocusIndex_ < static_cast<int>(d.cards.size())) {
            editCursorCol_ = d.cards[static_cast<size_t>(deskFocusIndex_)].col;
            editCursorRow_ = d.cards[static_cast<size_t>(deskFocusIndex_)].row;
        } else {
            editCursorCol_ = 0;
            editCursorRow_ = 0;
        }
    }
    saveConfig();
    dirty_ = true;
}

int App::desktopCardAtPoint(float x, float y) const {
    if (config_.desktops.empty()) return -1;
    const Desktop &d = config_.desktops[static_cast<size_t>(std::clamp(config_.activeDesktop, 0, static_cast<int>(config_.desktops.size()) - 1))];
    for (int i = static_cast<int>(d.cards.size()) - 1; i >= 0; --i) {
        const Card &c = d.cards[static_cast<size_t>(i)];
        RectF r = cardScreenRect(c);
        if (x >= r.x - 6.0f && x <= r.x + r.w + 6.0f && y >= r.y - 6.0f && y <= r.y + r.h + 6.0f) return i;
    }
    return -1;
}

void App::editCellAtPoint(float x, float y, int &col, int &row) const {
    col = static_cast<int>(std::floor((x - 65.0f) / 194.0f));
    row = static_cast<int>(std::floor((y - 96.0f) / 178.0f));
    col = std::clamp(col, 0, kGridCols - 1);
    row = std::clamp(row, 0, kGridRows - 1);
}

void App::updateHeldDragFromTouch(float x, float y, bool allowEdgeSwitch) {
    if (heldCard_ < 0) return;
    if (allowEdgeSwitch && touchEdgeCooldown_ <= 0.0f) {
        if (x <= 26.0f) {
            switchDesktopWhileHolding(-1, true);
            touchEdgeCooldown_ = 0.55f;
        } else if (x >= kW - 26.0f) {
            switchDesktopWhileHolding(1, true);
            touchEdgeCooldown_ = 0.55f;
        }
    }
    int col = 0, row = 0;
    editCellAtPoint(x, y, col, row);
    col = std::clamp(col, 0, kGridCols - heldSnapshot_.w);
    row = std::clamp(row, 0, kGridRows - heldSnapshot_.h);
    if (col != editCursorCol_ || row != editCursorRow_) {
        editCursorCol_ = col;
        editCursorRow_ = row;
        if (config_.activeDesktop != heldOrigDesktop_ || col != heldOrigCol_ || row != heldOrigRow_) {
            editTouchMoved_ = true;
        }
        dirty_ = true;
    } else if (config_.activeDesktop != heldOrigDesktop_) {
        editTouchMoved_ = true;
    }
}

void App::activateDesktop() {
    if (config_.desktops.empty()) return;
    const Desktop &d = config_.desktops[static_cast<size_t>(config_.activeDesktop)];
    if (deskFocusIndex_ < 0 || deskFocusIndex_ >= static_cast<int>(d.cards.size())) return;
    const Card &c = d.cards[static_cast<size_t>(deskFocusIndex_)];
    const LibraryItem *it = item(c.itemId);
    if ((it && it->type == ObjType::Widget) || c.snapshotType == ObjType::Widget) {
        // Opening a widget shows its details; resizing lives in the edit-mode
        // tile menu (X / tap) together with Move.
        openCardDetails(c.itemId);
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
        if (p & Btn::Prev) {
            switchDesktopWhileHolding(-1, true);
            return;
        }
        if (p & Btn::Next) {
            switchDesktopWhileHolding(1, true);
            return;
        }
        if (p & Btn::Confirm) {
            editPickOrDrop();
            return;
        }
        if (p & Btn::Context) {
            if (heldCard_ >= 0) {
                RectF r = cellRect(editCursorCol_, editCursorRow_, heldSnapshot_.w, heldSnapshot_.h);
                openCardSizeMenu(heldSnapshot_.itemId, r.x + r.w * 0.55f, r.y + 40.0f, true);
            } else {
                int idx = cardAtCell(editCursorCol_, editCursorRow_);
                const Desktop &d = config_.desktops[static_cast<size_t>(config_.activeDesktop)];
                if (idx >= 0 && idx < static_cast<int>(d.cards.size())) {
                    deskFocusIndex_ = idx;
                    RectF r = cardScreenRect(d.cards[static_cast<size_t>(idx)]);
                    openCardContext(idx, r.x + r.w * 0.55f, r.y + 40.0f);
                } else {
                    showToast(tr("Здесь нет плитки", "There is no tile here"), 0);
                }
            }
            return;
        }
        if (p & Btn::Favorite) {
            if (heldCard_ >= 0) {
                toggleFavorite(heldSnapshot_.itemId);
            } else {
                int idx = cardAtCell(editCursorCol_, editCursorRow_);
                const Desktop &d = config_.desktops[static_cast<size_t>(config_.activeDesktop)];
                if (idx >= 0 && idx < static_cast<int>(d.cards.size())) toggleFavorite(d.cards[static_cast<size_t>(idx)].itemId);
            }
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
        settingsTopRow_ = 0;
        settingsScroll_ = 0.0f;
        focusArea_ = FocusArea::Content;
        screen_ = Screen::Settings;
        bumpFocus();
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
    if (dy != 0 && dx == 0) {
        const Desktop &d = config_.desktops[static_cast<size_t>(config_.activeDesktop)];
        const bool hasFocus = deskFocusIndex_ >= 0 && deskFocusIndex_ < static_cast<int>(d.cards.size());
        if (dy < 0) {
            if (!hasFocus) {
                enterTopBar();
                return;
            }
            const Card &c = d.cards[static_cast<size_t>(deskFocusIndex_)];
            if (c.row == 0) {
                enterTopBar();
                return;
            }
            if (!moveDesktopFocus(0, -1)) enterTopBar();
        } else {
            if (!hasFocus) {
                enterDock();
                return;
            }
            const Card &c = d.cards[static_cast<size_t>(deskFocusIndex_)];
            if (c.row + c.h >= kGridRows) {
                enterDock();
                return;
            }
            if (!moveDesktopFocus(0, 1)) enterDock();
        }
    } else if (dx || dy) {
        moveDesktopFocus(dx, dy);
    }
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
    if (it.type == ObjType::Widget) return 4; // add, rename, favorite, details
    if (it.type == ObjType::Game) return 6;   // launch/close, favorite, add, rename, SGDB, details
    return 5;                                 // launch, favorite, add, rename, details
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
    constexpr int cols = ui_layout::kLibCols;
    int idx = selectedLibraryIndex();
    if (idx < 0) idx = 0;
    if (dir < 0) {
        if (idx < cols) {
            libFocus_ = LibFocus::Toolbar;
            libToolbarIndex_ = 0;
            dirty_ = true;
            return;
        }
        libSelectedId_ = visible_[static_cast<size_t>(idx - cols)];
        libDetailAction_ = 0;
    } else {
        if (idx + cols < static_cast<int>(visible_.size())) {
            libSelectedId_ = visible_[static_cast<size_t>(idx + cols)];
            libDetailAction_ = 0;
        }
    }
    ensureGridVisible();
    dirty_ = true;
}

void App::setLibraryDetails(bool open) {
    if (config_.libraryDetails == open) return;
    config_.libraryDetails = open;
    saveConfig();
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
    static const char *keys[6] = {"all", "game", "homebrew", "widget", "favorites", "recent"};
    int idx = 0;
    for (int i = 0; i < 6; ++i)
        if (config_.filter == keys[i]) idx = i;
    idx = ((idx + delta) % 6 + 6) % 6;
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
    const ObjType type = sel->type;
    if (type == ObjType::Widget) {
        if (index == 0) {
            addItemToDesktop(id, config_.activeDesktop);
        } else if (index == 1) {
            overlay_ = Overlay::None;
            dirty_ = true;
            requestRenameCard(id);
        } else if (index == 2) {
            toggleFavorite(id);
        } else if (index == 3) {
            openCardDetails(id);
        }
        return;
    }
    if (index == 0) {
        if (type == ObjType::Game && platform_.suspendedHomeAppId() == id) {
            requestCloseSuspendedApp(id);
        } else {
            requestLaunch(id);
        }
    } else if (index == 1) {
        toggleFavorite(id);
    } else if (index == 2) {
        addItemToDesktop(id, config_.activeDesktop);
    } else if (index == 3) {
        overlay_ = Overlay::None;
        dirty_ = true;
        requestRenameCard(id);
    } else if (type == ObjType::Game && index == 4) {
        openSteamGridPicker(id);
    } else {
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
            else if (libToolbarIndex_ == 2) startScan(true);
            else {
                const bool open = !config_.libraryDetails;
                setLibraryDetails(open);
                if (open) {
                    libFocus_ = LibFocus::Details;
                    libDetailAction_ = 0;
                    bumpFocus();
                }
            }
            return;
        }
        if (p & Btn::Up) {
            enterTopBar();
            return;
        }
        if (p & Btn::Down) {
            libFocus_ = LibFocus::Grid;
            dirty_ = true;
            return;
        }
        int dx = (p & Btn::Right ? 1 : 0) - (p & Btn::Left ? 1 : 0);
        if (dx) {
            libToolbarIndex_ = std::clamp(libToolbarIndex_ + dx, 0, 3);
            dirty_ = true;
        }
        return;
    }

    if (libFocus_ == LibFocus::Details) {
        if (p & Btn::Back) {
            setLibraryDetails(false);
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
        settingsTopRow_ = 0;
        settingsScroll_ = 0.0f;
        focusArea_ = FocusArea::Content;
        screen_ = Screen::Settings;
        bumpFocus();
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
    if (p & Btn::Up) {
        moveGridVertical(-1);
        return;
    }
    if (p & Btn::Down) {
        const int idx = selectedLibraryIndex();
        if (idx < 0 || idx + ui_layout::kLibCols >= static_cast<int>(visible_.size())) {
            enterDock();
            return;
        }
        moveGridVertical(1);
        return;
    }
    int dx = (p & Btn::Right ? 1 : 0) - (p & Btn::Left ? 1 : 0);
    if (dx > 0 && config_.libraryDetails) {
        const int idx = selectedLibraryIndex();
        if (idx >= 0 && idx % ui_layout::kLibCols == ui_layout::kLibCols - 1) {
            libFocus_ = LibFocus::Details;
            libDetailAction_ = 0;
            bumpFocus();
            dirty_ = true;
            return;
        }
    }
    if (dx) moveGridCursor(dx);
}

// ---------------------------------------------------------------------------
// Settings
// ---------------------------------------------------------------------------

int App::settingsRowCount() const {
    switch (settingsSection_) {
    case 0: return 11;
    case 1: return 11;
    case 2: return 19;
    case 3: return 0;
    case 4: return 6;
    case 5: return 7;
    default: return 0;
    }
}

std::vector<SettingRow> App::settingRows(int section) const {
    std::vector<SettingRow> rows;
    const int di = config_.desktops.empty() ? 0
                                            : std::clamp(config_.activeDesktop, 0, static_cast<int>(config_.desktops.size()) - 1);
    const Desktop &desk = config_.desktops.empty() ? Desktop{} : config_.desktops[static_cast<size_t>(di)];
    const char *yes = tr("Вкл", "On");
    const char *no = tr("Выкл", "Off");

    if (section == 0) {
        rows.push_back({SettingRow::Choice, tr("Тема", "Theme"), themeName(config_.theme), true,
                        tr("Тема оформления: палитра, стиль окон и фон активного рабочего стола.",
                           "Appearance theme: palette, window chrome and the active desktop wallpaper.")});
        rows.push_back({SettingRow::Choice, tr("Акцент", "Accent"),
                        accentName(config_.accent), true,
                        tr("Акцентный цвет кнопок, фокуса и индикаторов. Набор цветов зависит от темы: у Win98 — классические сплошные, у SOCOMA и macOS — системные цвета Apple.",
                           "Accent colour for buttons, focus and indicators. Available colours depend on the theme: classic solid colours in Win98, Apple system colours in SOCOMA and macOS.")});
        rows.push_back({SettingRow::Choice, tr("Обои стола", "Desktop wallpaper"), wallpaperName(desk.wallpaper), true,
                        tr("Фон активного рабочего стола. У каждого рабочего стола могут быть свои обои.",
                           "Background of the active desktop. Each desktop can keep its own wallpaper.")});
        rows.push_back({SettingRow::Action, tr("Обои из галереи", "Wallpaper from gallery"),
                        isAlbumWallpaperId(desk.wallpaper) ? wallpaperName(desk.wallpaper) : tr("Выбрать…", "Choose…"),
                        true,
                        tr("Выбрать скриншот из галереи Nintendo Switch (sdmc:/Nintendo/Album) или картинку из sdmc:/switch/DeskNX/media в качестве обоев активного стола.",
                           "Pick a Nintendo Switch Album screenshot (sdmc:/Nintendo/Album) or an image from sdmc:/switch/DeskNX/media as the active desktop wallpaper.")});
        rows.push_back({SettingRow::Choice, tr("Язык интерфейса", "Interface language"),
                        config_.language == "ru" ? "Русский" : "English", true,
                        tr("Язык всех экранов, сообщений и подсказок. Русский и английский тексты адаптированы по ширине.",
                           "Language of all screens, messages and hints. Russian and English layouts are width-adapted.")});
        rows.push_back({SettingRow::Toggle, tr("Анимации", "Animations"), config_.animations ? yes : no, true,
                        tr("Плавные переходы между экранами, появление окон, фокус и анимации карточек. При выключении всё меняется мгновенно.",
                           "Smooth screen transitions, window appearance, focus and card motion. When off, changes apply instantly.")});
        rows.push_back({SettingRow::Toggle, tr("Reduced Motion", "Reduced Motion"),
                        !config_.animations ? tr("—", "—") : (config_.reduceMotion ? yes : no), config_.animations,
                        config_.animations
                            ? tr("Меньше движения: смена экранов и выход с блокировки — короткое плавное затухание; перелистывание столов — короткий проезд и растворение плиток. Фокус, прокрутка и карточки без анимации. «Анимации: выкл» отключает всё.",
                                 "Less motion: screen changes and lock exit use a short gentle fade; desktop paging lets tiles glide a short distance and dissolve. Focus, scrolling and cards do not animate. Animations off disables everything.")
                            : tr("Недоступно, пока анимации выключены. Включите анимации, чтобы пользоваться Reduced Motion.",
                                 "Unavailable while animations are off. Turn animations on to use Reduced Motion.")});
        rows.push_back({SettingRow::Toggle, tr("Живые обои (свечение и параллакс)", "Live wallpaper (glow & parallax)"),
                        config_.wallpaperEffects ? yes : no, true,
                        tr("Свечения, волны и лёгкий наклон фона от гироскопа. Выключено — статичный фон без эффектов.",
                           "Wallpaper glows, waves and a slight gyroscope background parallax. Off — static plain background.")});
        rows.push_back({SettingRow::Toggle, tr("24-часовой формат", "24-hour clock"), config_.clock24 ? yes : no, true,
                        tr("Формат времени в часах, верхней панели и виджетах: 24 часа или 12 часов с AM/PM.",
                           "Time format in clocks, the top bar and widgets: 24-hour or 12-hour with AM/PM.")});
        rows.push_back({SettingRow::Choice, tr("Шрифт интерфейса", "Interface font"), fontName(config_.font), true,
                        tr("Встроенный Inter или свой шрифт .ttf из папки sdmc:/switch/DeskNX/fonts (подойдут бесплатные шрифты с Google Fonts).",
                           "Built-in Inter or a custom .ttf from sdmc:/switch/DeskNX/fonts (free Google Fonts files work).")});
        rows.push_back({SettingRow::Choice, tr("Масштаб UI", "UI scale"),
                        config_.uiScale == 1 ? tr("Крупный", "Large") : tr("Обычный", "Standard"), true,
                        tr("Увеличивает текст интерфейса для комфортного чтения на телевизоре. Доступны Обычный и Крупный масштаб.",
                           "Increases interface text for comfortable reading on a TV. Standard and Large are available.")});
    } else if (section == 1) {
        const int n = static_cast<int>(config_.desktops.size());
        rows.push_back({SettingRow::Action, tr("Менеджер рабочих столов", "Desktop manager"),
                        tr("Открыть", "Open"), true,
                        tr("Открыть обзор всех рабочих столов: переименование, удаление, порядок и переход.",
                           "Open the overview of all desktops: rename, delete, reorder and switch.")});
        rows.push_back({SettingRow::Choice, tr("Активный стол", "Active desktop"),
                        std::to_string(di + 1) + " / " + std::to_string(n) + " · " + desk.name, true,
                        tr("Текущий рабочий стол. Переключайте его здесь или кнопками L/R на рабочем столе.",
                           "Current desktop. Switch it here or with L/R on the desktop.")});
        rows.push_back({SettingRow::Action, tr("Переименовать стол", "Rename desktop"),
                        tr("Изменить…", "Change…"), true,
                        tr("Задать активному рабочему столу понятное имя (до 28 символов).",
                           "Give the active desktop a clear name (up to 28 characters).")});
        rows.push_back({SettingRow::Choice, tr("Обои этого стола", "Wallpaper of this desktop"),
                        wallpaperName(desk.wallpaper), true,
                        tr("Фон активного рабочего стола. Обои хранятся отдельно для каждого стола.",
                           "Background of the active desktop. Wallpapers are stored per desktop.")});
        rows.push_back({SettingRow::Action, tr("Обои из галереи", "Wallpaper from gallery"),
                        isAlbumWallpaperId(desk.wallpaper) ? wallpaperName(desk.wallpaper) : tr("Выбрать…", "Choose…"),
                        true,
                        tr("Выбрать скриншот из галереи Nintendo Switch (sdmc:/Nintendo/Album) для этого рабочего стола.",
                           "Pick a Nintendo Switch Album screenshot (sdmc:/Nintendo/Album) for this desktop.")});
        rows.push_back({SettingRow::Action, tr("Добавить рабочий стол", "Add desktop"),
                        n < kMaxDesktops ? tr("+ Новый стол", "+ New desktop") : tr("Лимит 12", "Limit 12"), n < kMaxDesktops,
                        tr("Создать новый пустой рабочий стол. Всего поддерживается до 12 столов.",
                           "Create a new empty desktop. Up to 12 desktops are supported.")});
        rows.push_back({SettingRow::Danger, tr("Удалить этот стол", "Delete this desktop"),
                        tr("Удалить", "Delete"), n > 1,
                        tr("Удалить активный рабочий стол и его карточки (файлы и игры не удаляются). Последний стол удалить нельзя.",
                           "Remove the active desktop and its cards (files and games are not deleted). The last desktop cannot be removed.")});
        rows.push_back({SettingRow::Toggle, tr("Зацикливать столы", "Wrap desktops"), config_.desktopWrap ? yes : no, true,
                        tr("При переключении L/R с последнего стола переходить на первый и наоборот. Если выключено, переход останавливается на краю.",
                           "L/R wraps from the last desktop to the first and back. When off, switching stops at the edge.")});
        rows.push_back({SettingRow::Toggle, tr("Контекстные панели у карточки", "Anchor context panels"), config_.contextAnchored ? yes : no, true,
                        tr("Меню карточки открывается рядом с ней; при выключении — по центру экрана.",
                           "Card menus open next to the tile; when off they open centred on screen.")});
        rows.push_back({SettingRow::Toggle, tr("Подсказки кнопок внизу", "Show bottom key hints"), config_.showKeyHints ? yes : no, true,
                        tr("Показывать нижние подсказки управления. Сами действия и экран «Управление» продолжают работать.",
                           "Show the bottom control hints. Actions and the Controls guide keep working either way.")});
        rows.push_back({SettingRow::Info, tr("Сетка рабочего стола", "Desktop grid"), "6×3", true,
                        tr("Сетка фиксирована: 6 столбцов × 3 строки, 6 допустимых размеров плиток. Свободные ячейки показываются в режиме правки.",
                           "The grid is fixed: 6 columns × 3 rows with 6 tile sizes. Free cells are shown in edit mode.")});
    } else if (section == 2) {
        rows.push_back({SettingRow::Action, tr("Обновить сведения", "Refresh information"),
                        tr("Обновить", "Refresh"), true,
                        tr("Заново запросить у консоли батарею, память, SD-карту, сеть, контроллеры и прошивку.",
                           "Re-query battery, memory, SD card, network, controllers and firmware from the console.")});
        rows.push_back({SettingRow::Info, tr("Версия DeskNX", "DeskNX version"), DESKNX_VERSION, true,
                        tr("Версия установленного homebrew-приложения DeskNX.", "Installed DeskNX homebrew version.")});
        rows.push_back({SettingRow::Action, tr("Обновление из GitHub", "Update from GitHub"), updateSettingValue(), true,
                        tr("Проверить последний релиз DeskNX на GitHub и установить desknx.nro и desknx_qlaunch.nsp. Нужна сеть; при ошибке текущая версия остаётся на месте.",
                           "Check the latest DeskNX release on GitHub and install desknx.nro and desknx_qlaunch.nsp. Requires network access; on failure the current version stays intact.")});
        rows.push_back({SettingRow::Action, tr("Системные настройки Switch (Wi-Fi, DNS)", "Switch system settings (Wi-Fi, DNS)"),
                        platform_.isHomeMenuHost() ? tr("Через лаунчер", "Via launcher") : tr("Открыть", "Guide"), true,
                        tr("DNS, Wi-Fi, дата и обновление консоли меняются только в системных настройках Switch. DeskNX откроет инструкцию с текущим DNS и предложит вернуться в системный лаунчер (в режиме HOME-меню) или открыть системные настройки из HOME-меню (в режиме апплета/Title override).",
                           "DNS, Wi-Fi, date and console updates are changed only in Switch system settings. DeskNX opens a guide with the current DNS and offers to return to the system launcher (HOME-menu mode) or open system settings from the HOME menu (applet/title-override mode).")});
        std::string fw = tr("Недоступно", "Unavailable");
        if (sysInfo_.firmwareKnown) fw = "Atmosphère " + sysInfo_.firmware;
        rows.push_back({SettingRow::Info, tr("Прошивка", "Firmware"), fw, true,
                        tr("Версия Atmosphere/прошивки, определённая системой. «Недоступно» означает, что сервис не ответил.",
                           "Atmosphere/firmware version reported by the system. Unavailable means the service did not answer.")});
        rows.push_back({SettingRow::Info, tr("Режим запуска", "Launch mode"),
                        sysInfo_.fullApplication ? tr("Полный доступ (приложение)", "Full access (application)")
                                                 : tr("Режим апплета (ограничен)", "Applet mode (limited)"),
                        true,
                        tr("Полный доступ (title override) даёт максимум возможностей; режим апплета ограничен системой (включая выбор профиля).",
                           "Title override gives full access; applet mode is limited by the system (profile selection in particular).")});
        rows.push_back({SettingRow::Info, tr("Никнейм консоли", "Console nickname"),
                        statusText(sysInfo_.nicknameKnown, sysInfo_.nickname), true,
                        tr("Имя консоли из системных настроек. Недоступно, если сервис не вернул значение.",
                           "Console name from system settings. Unavailable when the service has no value.")});
        rows.push_back({SettingRow::Info, tr("Серийный номер", "Console serial"), serialStatusValue(), true,
                        tr("Проверка PRODINFO (cal0): «Затёрт» — серийный номер пуст или XAW00000000000 (Atmosphère blank_prodinfo / Incognito). С затёртым PRODINFO возможны сбои сети и онлайн-сервисов.",
                           "PRODINFO (cal0) check: “Blanked” means the serial number is empty or XAW00000000000 (Atmosphère blank_prodinfo / Incognito). A blanked PRODINFO can break networking and online services."),
                        serialStatusWarn()});
        rows.push_back({SettingRow::Toggle, tr("Экран блокировки", "Lock screen"),
                        config_.lockScreen ? yes : no, true,
                        tr("Показывать экран блокировки при запуске DeskNX и после выхода из сна (в host-режиме — после пробуждения). По умолчанию без пароля: снимите нажатием на экран или любой кнопкой.",
                           "Show the lock screen when DeskNX starts and after waking from sleep (in HOME-menu host mode after wake). By default without a password: unlock by tapping the screen or pressing any button.")});
        rows.push_back({SettingRow::Toggle, tr("Пароль", "Password"),
                        lockPasswordSet() ? yes : no, true,
                        tr("Отдельная кнопка пароля: Вкл — задать пароль из 4–8 нажатий D-Pad (хранится только SHA-256 с солью) и включить экран блокировки; Выкл — удалить пароль, оставляя экран блокировки включённым.",
                           "Separate password switch: On sets a 4–8 press D-pad gesture password (stored only as salted SHA-256) and enables the lock screen; Off removes the password while keeping the lock screen enabled.")});
        rows.push_back({SettingRow::Action, tr("Заблокировать сейчас", "Lock now"),
                        tr("Заблокировать", "Lock"), true,
                        tr("Сразу показать экран блокировки, не выключая консоль.", "Show the lock screen immediately.")});
        rows.push_back({SettingRow::Action, tr("Меню и лаунчер", "Menus & launcher"),
                        tr("Открыть", "Open"), true,
                        tr("DeskNX вместо hbmenu (sdmc:/hbmenu.nro) и системного HOME-меню (qlaunch): установка, обновление и возврат.",
                           "DeskNX as hbmenu (sdmc:/hbmenu.nro) and as the system HOME menu (qlaunch): install, update and restore.")});
        rows.push_back({SettingRow::Info, tr("Память процесса", "Process memory"),
                        sysInfo_.memoryKnown ? formatSize(sysInfo_.memUsed) + " / " + formatSize(sysInfo_.memTotal)
                                             : tr("Недоступно", "Unavailable"),
                        true,
                        tr("Использование памяти текущим процессом DeskNX и доступный лимит.",
                           "Memory used by the current DeskNX process and the available limit.")});
        rows.push_back({SettingRow::Info, tr("Свободное место SD", "SD free space"),
                        sysInfo_.storageKnown ? formatSize(sysInfo_.sdFree) + " " + tr("из", "of") + " " +
                                                    formatSize(sysInfo_.sdTotal)
                                              : tr("Недоступно", "Unavailable"),
                        true,
                        tr("Свободное и общее место на SD-карте по данным файловой системы.",
                           "Free and total SD card space reported by the filesystem.")});
        rows.push_back({SettingRow::Action, tr("SteamGridDB API key", "SteamGridDB API key"),
                        config_.steamGridDbKey.empty() ? tr("Не задан", "Not set") : tr("Задан", "Set"), true,
                        tr("Личный ключ SteamGridDB для загрузки обложек Grid/Hero. Хранится локально в конфиге.",
                           "Your personal SteamGridDB key for Grid/Hero covers. Stored locally in the config.")});
        rows.push_back({SettingRow::Action, tr("Диагностика", "Runtime diagnostics"),
                        tr("Открыть", "Open"), true,
                        tr("Экран с живыми показателями: FPS, память, сеть, контроллеры, сканирование и профиль.",
                           "Live readings screen: FPS, memory, network, controllers, scan and profile.")});
        std::string comps = tr("Сеть: ", "Network: ");
        if (!sysInfo_.netKnown) comps += tr("нет данных", "unknown");
        else comps += sysInfo_.netConnected ? tr("подключена", "connected") : tr("отключена", "offline");
        comps += tr(" · Контроллеры: ", " · Controllers: ");
        if (!sysInfo_.controllersKnown) comps += tr("нет данных", "unknown");
        else comps += std::to_string(sysInfo_.controllerCount);
        rows.push_back({SettingRow::Info, tr("Состояние компонентов", "Component status"), comps, true,
                        tr("Краткая сводка сетевого сервиса и контроллеров. Полные значения — на экране «Диагностика».",
                           "Short summary of the network service and controllers. Full values are on the Diagnostics screen.")});
        rows.push_back({SettingRow::Danger, tr("Сбросить настройки", "Reset settings"),
                        tr("Сбросить", "Reset"), true,
                        tr("Вернуть оформление, анимации и поведение рабочего пространства к значениям по умолчанию. Столы, избранное и файлы сохраняются.",
                           "Restore appearance, motion and workspace behaviour to defaults. Desktops, favourites and files are kept.")});
        rows.push_back({SettingRow::Action, tr("Сеть и DNS: как настроить", "Network & DNS: how to set up"),
                        tr("Инструкция", "Guide"), true,
                        tr("Текущий DNS (только чтение) и пошаговая инструкция для системных настроек Switch: Интернет → Настройки подключения → сеть → Настройки DNS.",
                           "Read-only current DNS and step-by-step instructions for Switch system settings: Internet → Internet Settings → network → DNS Settings.")});
    } else if (section == 4) {
        rows.push_back({SettingRow::Info, tr("Версия DeskNX", "DeskNX version"), DESKNX_VERSION, true,
                        tr("Версия DeskNX и дата сборки приложения.", "DeskNX version and app build.")});
        rows.push_back({SettingRow::Info, tr("Репозиторий", "Repository"), "truegromle-boop/SWIDESKNX", true,
                        tr("Исходный код и релизы проекта на GitHub.", "Project source code and releases on GitHub.")});
        rows.push_back({SettingRow::Action, tr("Обновление из GitHub", "Update from GitHub"), updateSettingValue(), true,
                        tr("Проверить последний релиз DeskNX на GitHub и установить обновление без ручного копирования файлов.",
                           "Check the latest DeskNX release on GitHub and install the update without copying files manually.")});
        rows.push_back({SettingRow::Info, tr("Сторонние компоненты", "Third-party components"),
                        "Inter · stb · nlohmann/json", true,
                        tr("Шрифт Inter, stb_image/stb_truetype и nlohmann/json; сведения об авторах — в README.",
                           "Inter font, stb_image/stb_truetype and nlohmann/json; credits are in the README.")});
        rows.push_back({SettingRow::Danger, tr("Сбросить оформление", "Reset appearance"),
                        tr("Сбросить", "Reset"), true,
                        tr("Сбросить тему, акцент, обои и анимации. Раскладка, избранное и файлы не затрагиваются.",
                           "Reset theme, accent, wallpapers and animations. Layout, favourites and files are kept.")});
        if (platform_.isHomeMenuHost()) {
            rows.push_back({SettingRow::Danger, tr("Вернуться в системный лаунчер", "Return to system launcher"),
                            tr("Перезагрузить", "Reboot"), true,
                            tr("Отключить DeskNX из автозапуска HOME-меню и перезагрузиться в системный лаунчер. "
                               "Настройки и файлы DeskNX останутся на SD-карте.",
                               "Disable DeskNX from HOME-menu autostart and reboot into the system launcher. DeskNX "
                               "settings and files stay on the SD card.")});
        } else {
            rows.push_back({SettingRow::Action, tr("Выход из DeskNX", "Exit DeskNX"), tr("Выйти", "Exit"), true,
                            tr("Сохранить настройки и закрыть DeskNX, вернувшись в hbmenu или систему.",
                               "Save settings and close DeskNX, returning to hbmenu or the system.")});
        }
    } else if (section == 5) {
        const bool host = platform_.isHomeMenuHost();
        rows.push_back({SettingRow::Action, tr("Системные настройки Switch (Wi-Fi, DNS)", "Switch system settings (Wi-Fi, DNS)"),
                        host ? tr("Через лаунчер", "Via launcher") : tr("Открыть", "Open"), true,
                        tr("Стандартные системные настройки Switch (Wi-Fi, DNS, дата, обновление). На retail Switch они встроены в HOME-меню; DeskNX откроет инструкцию и (в host-режиме) предложит вернуться в системный лаунчер.",
                           "Standard Switch system settings (Wi-Fi, DNS, date, updates). On retail Switch they are built into the HOME menu; DeskNX opens a guide and, in HOME-menu mode, offers to return to the system launcher.")});
        rows.push_back({SettingRow::Action, tr("Обновление системы Switch", "Switch system update"),
                        host ? tr("Через лаунчер", "Via launcher") : tr("Открыть", "Open"), true,
                        tr("Системное обновление прошивки Switch (System Update внутри системных настроек).",
                           "The official Switch system update screen (inside System Settings).")});
        rows.push_back({SettingRow::Action, tr("Системное HOME-меню", "Stock HOME menu"),
                        host ? tr("Через лаунчер", "Via launcher") : tr("Открыть", "Open"), true,
                        tr("Вернуться в системное HOME-меню Switch, не закрывая DeskNX вручную.",
                           "Return to the stock Switch HOME menu without quitting DeskNX manually.")});
        rows.push_back({SettingRow::Action, tr("Альбом", "Album"), tr("Открыть", "Open"), true,
                        tr("Системный Альбом Switch (снимки экрана и записи).", "The stock Switch Album (screenshots and captures).")});
        rows.push_back({SettingRow::Action, tr("Контроллеры", "Controllers"), tr("Открыть", "Open"), true,
                        tr("Системное меню контроллеров: подключение, порядок, заряд.", "The stock Controllers menu: pairing, order and battery.")});
        rows.push_back({SettingRow::Action, tr("Mii-редактор", "Mii editor"), tr("Открыть", "Open"), true,
                        tr("Системный редактор Mii.", "The stock Mii editor applet.")});
        rows.push_back({SettingRow::Action, tr("Профиль пользователя", "User profile"), tr("Открыть", "Open"), true,
                        tr("Системная страница профиля выбранного пользователя (My Page).", "The stock profile page (My Page) for the selected user.")});
    }
    return rows;
}

void App::applyThemeSelection(const std::string &themeId) {
    if (!accentAvailableForTheme(themeId, config_.accent)) config_.accent = "auto";
    config_.theme = themeId;
    applyPalette();
    if (!config_.desktops.empty()) {
        const int di = std::clamp(config_.activeDesktop, 0, static_cast<int>(config_.desktops.size()) - 1);
        Desktop &d = config_.desktops[static_cast<size_t>(di)];
        std::string wp = config_.theme;
        if (wp == "sunset") wp = "dusk";
        else if (wp == "mint") wp = "forest";
        if (wp == "aurora" || wp == "dusk" || wp == "ocean" || wp == "ember" || wp == "forest" || wp == "mono" ||
            wp == "socoma" || wp == "win98" || wp == "macos" || wp == "psp" || wp == "switch" || wp == "vita") {
            if (d.wallpaper != wp) {
                d.wallpaper = wp;
                applyWallpaperNow(true);
            }
        }
    }
    saveConfig();
    dirty_ = true;
}

void App::changeTheme(int delta) {
    int n = static_cast<int>(themeDefs().size());
    int idx = indexOfTheme(config_.theme);
    idx = ((idx + delta) % n + n) % n;
    const std::string next = themeDefs()[static_cast<size_t>(idx)].id;
    if (config_.theme == next) return;
    applyThemeSelection(next);
    showToast((ru() ? "Тема: " : "Theme: ") + themeName(config_.theme), 0);
}

void App::changeAccent(int delta) {
    const auto &accents = accentDefsForTheme(config_.theme);
    int n = static_cast<int>(accents.size());
    int idx = 0;
    for (int i = 0; i < n; ++i) {
        if (accents[static_cast<size_t>(i)].id == config_.accent) {
            idx = i;
            break;
        }
    }
    idx = ((idx + delta) % n + n) % n;
    if (config_.accent == accents[static_cast<size_t>(idx)].id) return;
    config_.accent = accents[static_cast<size_t>(idx)].id;
    applyPalette();
    saveConfig();
    dirty_ = true;
    showToast((ru() ? "Акцент: " : "Accent: ") + accentName(config_.accent), 0);
}

void App::changeFont(int delta) {
    if (delta == 0) return;
    // Re-scan the fonts folder so a newly copied TTF appears without restarting.
    customFonts_ = platform_.listCustomFonts();
    std::vector<std::pair<std::string, std::string>> opts;
    opts.push_back({"builtin", "Inter"});
    for (const auto &f : customFonts_) opts.push_back({f.id, f.name});
    const int n = static_cast<int>(opts.size());
    if (n <= 1) {
        showToast(tr("Положите .ttf в sdmc:/switch/DeskNX/fonts (например, шрифт с Google Fonts)",
                     "Put .ttf files into sdmc:/switch/DeskNX/fonts (e.g. a font from Google Fonts)"),
                  0);
        dirty_ = true;
        return;
    }
    int idx = 0;
    for (int i = 0; i < n; ++i) {
        if (opts[static_cast<size_t>(i)].first == config_.font) {
            idx = i;
            break;
        }
    }
    const int next = ((idx + delta) % n + n) % n;
    if (next == idx) return;
    config_.font = opts[static_cast<size_t>(next)].first;
    if (!loadTextFont(config_.font)) {
        config_.font = "builtin";
        loadTextFont("builtin");
        showToast(tr("Не удалось загрузить шрифт", "Could not load the font"), 2);
    } else {
        showToast((ru() ? "Шрифт: " : "Font: ") + fontName(config_.font), 0);
    }
    topbarCacheValid_ = false;
    invalidatePageHistory();
    libCardSprites_.clear();
    libCardSpriteKeys_.clear();
    widgetSprites_.clear();
    saveConfig();
    dirty_ = true;
}

void App::changeWallpaper(int delta) {
    if (config_.desktops.empty()) return;
    int di = std::clamp(config_.activeDesktop, 0, static_cast<int>(config_.desktops.size()) - 1);
    Desktop &d = config_.desktops[static_cast<size_t>(di)];
    int n = static_cast<int>(wallpaperDefs().size());
    int idx = isAlbumWallpaperId(d.wallpaper) ? (delta > 0 ? -1 : 0) : indexOfWallpaper(d.wallpaper);
    idx = ((idx + delta) % n + n) % n;
    std::string id = wallpaperDefs()[static_cast<size_t>(idx)].id;
    if (d.wallpaper == id) return;
    setDesktopWallpaper(id);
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

void App::toggleUiScale() {
    config_.uiScale = config_.uiScale == 1 ? 0 : 1;
    applyPalette();
    topbarCacheValid_ = false;
    desktopSceneValid_ = false;
    libCardSprites_.clear();
    libCardSpriteKeys_.clear();
    saveConfig();
    dirty_ = true;
    showToast(config_.uiScale == 1 ? tr("Масштаб UI: крупный", "UI scale: large")
                                   : tr("Масштаб UI: обычный", "UI scale: standard"),
              0);
}

void App::toggleAnimations() {
    config_.animations = !config_.animations;
    if (!config_.animations) {
        wpFade_ = 1.0f;
        wpFrom_ = wpTo_;
        focusAnim_ = 1.0f;
        focusAnimActive_ = false;
        libScrollRow_ = static_cast<float>(libScrollTargetRow_);
        settingsScroll_ = static_cast<float>(settingsTopRow_) * ui_layout::kSetRowStep;
        transActive_ = false;
        cardMorphs_.clear();
    } else {
        bumpFocus();
    }
    saveConfig();
    dirty_ = true;
    showToast(config_.animations ? tr("Анимации включены", "Animations on") : tr("Анимации выключены", "Animations off"),
              0);
}

void App::toggleReduceMotion() {
    if (!config_.animations) return;
    config_.reduceMotion = !config_.reduceMotion;
    if (config_.reduceMotion) {
        focusAnim_ = 1.0f;
        focusAnimActive_ = false;
        cardMorphs_.clear();
    }
    saveConfig();
    dirty_ = true;
    showToast(config_.reduceMotion ? tr("Reduced Motion включён", "Reduced Motion on")
                                   : tr("Reduced Motion выключен", "Reduced Motion off"),
              0);
}

void App::toggleWallpaperEffects() {
    config_.wallpaperEffects = !config_.wallpaperEffects;
    applyPalette();
    saveConfig();
    dirty_ = true;
    showToast(config_.wallpaperEffects ? tr("Живые обои: свечение, волны и параллакс включены",
                                             "Live wallpaper: glow, waves and parallax on")
                                       : tr("Живые обои: статичный фон", "Live wallpaper: static background"),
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

void App::changeBehaviorSetting(int index) {
    if (index == 0) {
        config_.desktopWrap = !config_.desktopWrap;
        saveConfig();
        dirty_ = true;
        showToast(config_.desktopWrap ? tr("Зацикливание столов включено", "Desktop wrap on")
                                      : tr("Зацикливание столов выключено", "Desktop wrap off"),
                  0);
    } else if (index == 1) {
        config_.contextAnchored = !config_.contextAnchored;
        saveConfig();
        dirty_ = true;
        showToast(config_.contextAnchored ? tr("Контекстные панели у карточки", "Context panels anchored")
                                          : tr("Контекстные панели по центру", "Context panels centred"),
                  0);
    } else if (index == 2) {
        config_.showKeyHints = !config_.showKeyHints;
        saveConfig();
        dirty_ = true;
        showToast(config_.showKeyHints ? tr("Подсказки кнопок показаны", "Bottom key hints shown")
                                       : tr("Подсказки кнопок скрыты", "Bottom key hints hidden"),
                  0);
    }
}

void App::ensureSettingsRowVisible() {
    const int count = settingsRowCount();
    const int visible = ui_layout::kSetVisibleRows;
    int top = std::clamp(settingsTopRow_, 0, std::max(0, count - visible));
    if (settingsRow_ < top) top = settingsRow_;
    else if (settingsRow_ >= top + visible) top = settingsRow_ - visible + 1;
    settingsTopRow_ = std::clamp(top, 0, std::max(0, count - visible));
    if (!config_.animations) settingsScroll_ = static_cast<float>(settingsTopRow_) * ui_layout::kSetRowStep;
}

void App::openSectionShortcut(int section) {
    if (screen_ != Screen::Settings) settingsReturn_ = screen_ == Screen::Library ? Screen::Library : Screen::Desktop;
    overlay_ = Overlay::None;
    screen_ = Screen::Settings;
    settingsSection_ = std::clamp(section, 0, 5);
    settingsRow_ = 0;
    settingsTopRow_ = 0;
    settingsScroll_ = 0.0f;
    focusArea_ = FocusArea::Content;
    dirty_ = true;
}

void App::changeSetting(int delta) {
    if (delta == 0) return;
    auto rows = settingRows(settingsSection_);
    if (settingsRow_ < 0 || settingsRow_ >= static_cast<int>(rows.size())) return;
    if (!rows[static_cast<size_t>(settingsRow_)].enabled) return;
    const int row = settingsRow_;
    const bool want = delta > 0;
    if (settingsSection_ == 0) {
        if (row == 0) changeTheme(delta);
        else if (row == 1) changeAccent(delta);
        else if (row == 2) changeWallpaper(delta);
        else if (row == 4) changeLanguage(delta);
        else if (row == 5) {
            if (config_.animations == want) return;
            toggleAnimations();
        } else if (row == 6) {
            if (!config_.animations || config_.reduceMotion == want) return;
            toggleReduceMotion();
        } else if (row == 7) {
            if (config_.wallpaperEffects == want) return;
            toggleWallpaperEffects();
        } else if (row == 8) {
            if (config_.clock24 == want) return;
            toggleClock24();
        } else if (row == 9) {
            changeFont(delta);
        } else if (row == 10) {
            if ((config_.uiScale == 1) == want) return;
            toggleUiScale();
        }
    } else if (settingsSection_ == 1) {
        if (row == 1) switchDesktop(delta, true);
        else if (row == 3) changeWallpaper(delta);
        else if (row == 7) {
            if (config_.desktopWrap == want) return;
            changeBehaviorSetting(0);
        } else if (row == 8) {
            if (config_.contextAnchored == want) return;
            changeBehaviorSetting(1);
        } else if (row == 9) {
            if (config_.showKeyHints == want) return;
            changeBehaviorSetting(2);
        }
    } else if (settingsSection_ == 2) {
        if (row == 8) {
            if (config_.lockScreen != want) toggleLockScreen();
        } else if (row == 9) {
            const bool hasPassword = lockPasswordSet();
            if (want && !hasPassword) startLockPasswordSetup();
            else if (!want && hasPassword) clearLockPassword();
        }
    }
}

void App::activateSetting() {
    auto rows = settingRows(settingsSection_);
    if (settingsRow_ < 0 || settingsRow_ >= static_cast<int>(rows.size())) return;
    if (!rows[static_cast<size_t>(settingsRow_)].enabled) return;
    const int row = settingsRow_;
    if (settingsSection_ == 0) {
        if (row <= 2) changeSetting(1);
        else if (row == 3) openWallpaperPicker();
        else if (row == 4) changeLanguage(1);
        else if (row == 5) toggleAnimations();
        else if (row == 6) {
            if (config_.animations) toggleReduceMotion();
        } else if (row == 7) toggleWallpaperEffects();
        else if (row == 8) toggleClock24();
        else if (row == 9) changeFont(1);
        else if (row == 10) toggleUiScale();
    } else if (settingsSection_ == 1) {
        if (row == 0) openDesktopManager();
        else if (row == 1) changeSetting(1);
        else if (row == 2) requestRenameDesktop(config_.activeDesktop);
        else if (row == 3) changeWallpaper(1);
        else if (row == 4) openWallpaperPicker();
        else if (row == 5) dmAddDesktop();
        else if (row == 6) dmRequestDelete();
        else if (row == 7) changeBehaviorSetting(0);
        else if (row == 8) changeBehaviorSetting(1);
        else if (row == 9) changeBehaviorSetting(2);
    } else if (settingsSection_ == 2) {
        if (row == 0) {
            refreshSystem(true);
            showToast(tr("Сведения обновлены", "Information refreshed"), 1);
        } else if (row == 2) {
            openUpdateOverlay();
        } else if (row == 3) {
            openSwitchSystemSettings();
        } else if (row == 8) {
            toggleLockScreen();
        } else if (row == 9) {
            if (lockPasswordSet()) clearLockPassword();
            else startLockPasswordSetup();
        } else if (row == 10) {
            lockNow("manual");
        } else if (row == 11) {
            openMenuSetup();
        } else if (row == 14) {
            requestSteamGridDbKey();
        } else if (row == 15) {
            openDiagnostics();
        } else if (row == 17) {
            requestResetAllSettings();
        } else if (row == 18) {
            openNetworkHelp();
        }
    } else if (settingsSection_ == 5) {
        activateSwitchFunction(row);
    } else if (settingsSection_ == 4) {
        if (row == 2) {
            openUpdateOverlay();
        } else if (row == 4) {
            requestResetAppearance();
        } else if (row == 5) {
            if (platform_.isHomeMenuHost()) {
                requestReturnToSystemLauncher(Overlay::None);
                return;
            }
            saveConfig();
            flushConfigSave();
            quitRequested_ = true;
        }
    }
}

void App::requestStockAccessViaLauncher(Overlay returnTo) {
    ConfirmState cs;
    cs.title = tr("Открыть системные настройки Switch?", "Open Switch system settings?");
    cs.message = tr("DeskNX отключит автозапуск HOME-меню, восстановит прежнюю замену (если была) и перезагрузит консоль в системный лаунчер. Там откройте «Системные настройки» → «Интернет» для настройки Wi-Fi и DNS. Файлы DeskNX останутся на SD; вернуть HOME-меню можно из NRO DeskNX, удерживая R при запуске игры.",
                    "DeskNX will disable HOME-menu autostart, restore any previous override and reboot into the system launcher. There open System Settings → Internet to configure Wi-Fi and DNS. DeskNX files stay on the SD card; reinstall the HOME menu from the DeskNX NRO by holding R while starting a game.");
    cs.confirmLabel = tr("Отключить и перезагрузить", "Disable & reboot");
    cs.cancelLabel = tr("Отмена", "Cancel");
    cs.action = ConfirmAction::ReturnToSystemLauncher;
    cs.destructive = true;
    cs.showCancel = true;
    cs.focus = 1;
    cs.returnTo = returnTo;
    openConfirm(cs);
}

std::string App::dnsStatusText() const {
    if (!sysInfo_.dns.known) {
        if (sysInfo_.netKnown && !sysInfo_.netConnected)
            return tr("Нет активного подключения — DNS не прочитан", "No active connection — DNS not read");
        return tr("DNS: Недоступно", "DNS: Unavailable");
    }
    std::string s;
    if (!sysInfo_.dns.profileName.empty())
        s += sanitizeUtf8(sysInfo_.dns.profileName, 40, true);
    else if (sysInfo_.netType == 2)
        s += "Ethernet";
    else if (sysInfo_.netType == 1)
        s += "Wi-Fi";
    if (!sysInfo_.ip.empty()) {
        if (!s.empty()) s += " · ";
        s += sanitizeUtf8(sysInfo_.ip, 24, true);
    }
    if (!s.empty()) s += " · ";
    if (sysInfo_.dns.automatic) {
        s += tr("DNS автоматически", "DNS automatic");
        if (!sysInfo_.dns.primary.empty()) {
            s += " (" + sysInfo_.dns.primary;
            if (!sysInfo_.dns.secondary.empty()) s += ", " + sysInfo_.dns.secondary;
            s += ")";
        }
    } else {
        s += tr("DNS вручную: ", "DNS manual: ");
        s += sysInfo_.dns.primary.empty() ? std::string("--") : sysInfo_.dns.primary;
        if (!sysInfo_.dns.secondary.empty()) s += ", " + sysInfo_.dns.secondary;
    }
    return s;
}

void App::openNetworkHelp() {
    refreshSystem(true);
    overlay_ = Overlay::NetHelp;
    netHelpFocus_ = 0; // Close is focused by default; Return to stock is opt-in
    focusArea_ = FocusArea::Content;
    focusAnim_ = 1.0f;
    focusAnimActive_ = false;
    dirty_ = true;
    LOG_INFO("app: network help opened host=%d dns_known=%d", platform_.isHomeMenuHost() ? 1 : 0,
             sysInfo_.dns.known ? 1 : 0);
}

void App::activateNetworkHelpAction(int index) {
    if (platform_.isHomeMenuHost() && index == 1) {
        requestStockAccessViaLauncher(Overlay::NetHelp);
        return;
    }
    overlay_ = Overlay::None;
    dirty_ = true;
}

void App::navigateNetworkHelp(uint32_t p) {
    if (p & (Btn::Back | Btn::Context)) {
        overlay_ = Overlay::None;
        dirty_ = true;
        return;
    }
    const bool canReturn = platform_.isHomeMenuHost();
    if (canReturn) {
        int dx = (p & Btn::Right ? 1 : 0) - (p & Btn::Left ? 1 : 0);
        const int dy = (p & Btn::Down ? 1 : 0) - (p & Btn::Up ? 1 : 0);
        if (dx) {
            netHelpFocus_ = ((netHelpFocus_ + dx) % 2 + 2) % 2;
            bumpFocus();
            dirty_ = true;
            return;
        }
        if (dy) {
            netHelpFocus_ = dy > 0 ? 1 : 0;
            bumpFocus();
            dirty_ = true;
            return;
        }
        if (p & Btn::Confirm) {
            activateNetworkHelpAction(netHelpFocus_);
            return;
        }
        return;
    }
    if (p & Btn::Confirm) {
        overlay_ = Overlay::None;
        dirty_ = true;
    }
}

void App::handleStockResult(StockAppletResult res, const char *failRu, const char *failEn) {
    switch (res) {
    case StockAppletResult::Opened:
        dirty_ = true;
        break;
    case StockAppletResult::HomeMenuHost:
        requestStockAccessViaLauncher();
        break;
    case StockAppletResult::RequiresAppletMode:
        showError(tr("Нужен режим апплета", "Applet mode required"),
                  tr("Системные экраны Switch (настройки, обновление, HOME-меню) недоступны из режима title override. Закройте DeskNX и откройте их в системном HOME-меню либо запустите DeskNX как апплет (например, из Альбома).",
                     "Switch system screens (settings, update, HOME menu) are unavailable in title-override mode. Close DeskNX and open them in the stock HOME menu, or launch DeskNX as an applet (for example from Album)."));
        break;
    case StockAppletResult::Unavailable:
    default:
        showToast(tr(failRu, failEn), 2);
        break;
    }
}

void App::openSwitchSystemSettings() {
    // On retail Switch 1 System Settings (Internet/DNS/Wi-Fi) are part of the
    // stock qlaunch; SAMS 0x0b only reaches System Update and DeskNX as the
    // HOME menu cannot open Internet Settings directly. Show the honest guide
    // with read-only current DNS and (in host mode) a return-to-stock button.
    openNetworkHelp();
}

void App::openSwitchSystemUpdate() {
    if (platform_.isHomeMenuHost()) {
        requestStockAccessViaLauncher();
        return;
    }
    const StockAppletResult res = platform_.openSystemUpdate();
    LOG_INFO("app: openSystemUpdate result=%d", static_cast<int>(res));
    handleStockResult(res, "Не удалось открыть обновление системы Switch", "Could not open Switch system update");
}

void App::openSwitchStockHome() {
    if (platform_.isHomeMenuHost()) {
        requestStockAccessViaLauncher();
        return;
    }
    const StockAppletResult res = platform_.openStockHomeMenu();
    LOG_INFO("app: openStockHomeMenu result=%d", static_cast<int>(res));
    handleStockResult(res, "Не удалось открыть системное HOME-меню", "Could not open the stock HOME menu");
}

void App::requestAlbum() {
    if (!platform_.isHomeMenuHost()) {
        if (!platform_.openGallery()) showToast(tr("Альбом недоступен", "Album unavailable"), 0);
        dirty_ = true;
        return;
    }
    ConfirmState cs;
    cs.action = ConfirmAction::OpenAlbum;
    albumManualFocus_ = false;
    cs.focus = (prevHeld_ & Btn::Next) ? 0 : 1;
    cs.title = tr("Системный альбом", "System Album");
    cs.message = tr("Удерживайте R и нажмите A. Не отпускайте R, пока не откроется Альбом. Без R стандартная настройка Atmosphère запускает Homebrew. Если вы меняли эту настройку, выберите «Открыть» с нужной кнопкой.",
                    "Hold R and press A. Keep holding R until Album opens. Without R, Atmosphère normally starts Homebrew. If you changed this setting, select Open with your configured button.");
    cs.confirmLabel = tr("Открыть", "Open");
    cs.cancelLabel = tr("Отмена", "Cancel");
    openConfirm(cs);
}

void App::activateSwitchFunction(int index) {
    switch (index) {
    case 0: openSwitchSystemSettings(); return;
    case 1: openSwitchSystemUpdate(); return;
    case 2: openSwitchStockHome(); return;
    case 3: requestAlbum(); return;
    case 4:
        if (!platform_.openControllersMenu())
            showToast(tr("Меню контроллеров недоступно", "Controllers menu unavailable"), 0);
        dirty_ = true;
        return;
    case 5:
        if (!platform_.openMiiEditor()) showToast(tr("Mii-редактор недоступен", "Mii editor unavailable"), 0);
        dirty_ = true;
        return;
    case 6: {
        std::string uid = config_.selectedProfileUid;
        if (const ConsoleProfile *p = selectedProfile()) uid = p->uid;
        if (!platform_.openUserProfile(uid))
            showToast(tr("Профиль пользователя недоступен", "User profile unavailable"), 0);
        dirty_ = true;
        return;
    }
    default:
        return;
    }
}

void App::navigateSettings(uint32_t p) {
    if (p & Btn::Prev) {
        settingsSection_ = (settingsSection_ + 5) % 6;
        settingsRow_ = 0;
        settingsTopRow_ = 0;
        settingsScroll_ = 0.0f;
        bumpFocus();
        dirty_ = true;
        return;
    }
    if (p & Btn::Next) {
        settingsSection_ = (settingsSection_ + 1) % 6;
        settingsRow_ = 0;
        settingsTopRow_ = 0;
        settingsScroll_ = 0.0f;
        bumpFocus();
        dirty_ = true;
        return;
    }
    if (p & Btn::Back) {
        screen_ = settingsReturn_;
        focusArea_ = FocusArea::Content;
        dirty_ = true;
        return;
    }
    if (p & Btn::Confirm) {
        activateSetting();
        return;
    }
    const int cnt = settingsRowCount();
    if (p & Btn::Up) {
        if (cnt <= 0 || settingsRow_ <= 0) {
            enterTopBar();
            return;
        }
        settingsRow_ = std::clamp(settingsRow_ - 1, 0, cnt - 1);
        bumpFocus();
        ensureSettingsRowVisible();
        dirty_ = true;
        return;
    }
    if (p & Btn::Down) {
        if (cnt <= 0 || settingsRow_ >= cnt - 1) {
            enterDock();
            return;
        }
        settingsRow_ = std::clamp(settingsRow_ + 1, 0, cnt - 1);
        bumpFocus();
        ensureSettingsRowVisible();
        dirty_ = true;
        return;
    }
    int dx = (p & Btn::Right ? 1 : 0) - (p & Btn::Left ? 1 : 0);
    if (dx) changeSetting(dx);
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
    const std::string suspendedId = platform_.suspendedHomeAppId();
    const bool isSuspended = !isWidget && !suspendedId.empty() && suspendedId == id;
    buildMenu(
        MenuPurpose::CardContext, id,
        [&](std::vector<MenuItem> &items) {
            // Running suspended game: Close game replaces Launch. Rename and
            // SteamGridDB cover live in the Library; Move/Size are available
            // here only while edit mode is active (opened with X on a tile).
            if (!isWidget) {
                if (isSuspended) {
                    items.push_back({tr("Закрыть игру", "Close game"), "", true, true, false, Icon::Close, true,
                                     ActCloseSuspended});
                } else {
                    items.push_back({tr("Запустить", "Launch"), avail ? "" : tr("Недоступно", "Unavailable"), canLaunch,
                                     false, false, Icon::Play, true, ActLaunch});
                }
            }
            items.push_back({fav ? tr("Убрать из избранного", "Remove from favorites")
                                 : tr("В избранное", "Add to favorites"),
                             "", true, false, false, fav ? Icon::StarFilled : Icon::Star, true, ActFavorite});
            if (editMode_) {
                items.push_back({tr("Переместить на стол…", "Move to desktop…"), "", true, false, false, Icon::Move, true,
                                 ActMoveDesktop});
                items.push_back({tr("Размер…", "Size…"), "", true, false, false, Icon::Resize, true, ActSize});
            }
            if (!isWidget)
                items.push_back({tr("Обложка…", "Cover…"), "", true, false, false, Icon::Sparkles, true, ActCover});
            items.push_back({tr("Сведения", "Details"), "", true, false, false, Icon::Info, true, ActDetails});
            items.push_back({tr("Убрать с рабочего стола", "Remove from desktop"), "", true, true, false, Icon::Trash,
                             true, ActRemoveDesktop});
        },
        config_.contextAnchored, ax, ay);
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
    const bool isSuspended = !widget && it->type == ObjType::Game && platform_.suspendedHomeAppId() == itemId;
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
                if (isSuspended) {
                    items.push_back({tr("Закрыть игру", "Close game"), "", true, true, false, Icon::Close, true,
                                     ActCloseSuspended});
                } else {
                    items.push_back({tr("Запустить", "Launch"), avail ? "" : tr("Недоступно", "Unavailable"), avail, false,
                                     false, Icon::Play, true, ActLaunch});
                }
            }
            items.push_back({tr("На рабочий стол…", "Add to desktop…"), "", true, false, false, Icon::Home, true,
                             ActAddToDesktop});
            items.push_back({fav ? tr("Убрать из избранного", "Remove from favorites")
                                 : tr("В избранное", "Add to favorites"),
                             "", true, false, false, fav ? Icon::StarFilled : Icon::Star, true, ActFavorite});
            items.push_back({tr("Переименовать", "Rename"), "", true, false, false, Icon::Edit, true, ActRename});
            items.push_back({tr("Сведения", "Details"), "", true, false, false, Icon::Info, true, ActDetails});
            if (!widget && it->type == ObjType::Game) {
                items.push_back({tr("Обложка SteamGridDB…", "SteamGridDB cover…"), "", true, false, false, Icon::Sparkles,
                                 true, ActSteamGrid});
            }
            if (!widget) {
                items.push_back({tr("Удалить с консоли…", "Delete from console…"), "", true, true, false, Icon::Trash, true,
                                 ActDeleteConsole});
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

    if (purpose == MenuPurpose::CardContext || purpose == MenuPurpose::LibItemMenu) {
        const int act = menu_.items[static_cast<size_t>(index)].action;
        float ax = 0.0f, ay = 0.0f;
        anchorForSubject(ax, ay);
        switch (act) {
        case ActLaunch: requestLaunch(subject); return;
        case ActCloseSuspended: requestCloseSuspendedApp(subject); return;
        case ActFavorite: favoriteAndClose(); return;
        case ActMoveDesktop: openCardMoveMenu(subject, ax, ay, true); return;
        case ActSize: openCardSizeMenu(subject, ax, ay, true); return;
        case ActCover: openCardCoverMenu(subject, ax, ay, true); return;
        case ActDetails: openCardDetails(subject); return;
        case ActRemoveDesktop:
            if (!config_.desktops.empty()) {
                Desktop &d = config_.desktops[static_cast<size_t>(config_.activeDesktop)];
                deskFocusIndex_ = findCardIndex(d, subject);
            }
            removeFocusedCard();
            return;
        case ActAddToDesktop: openAddToDesktopMenu(subject); return;
        case ActRename:
            overlay_ = Overlay::None;
            dirty_ = true;
            requestRenameCard(subject);
            return;
        case ActSteamGrid: openSteamGridPicker(subject); return;
        case ActDeleteConsole: requestDeleteLibraryItem(subject); return;
        default: return;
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
    pendingSlideDir_ = dmFocus_ >= config_.activeDesktop ? 1 : -1;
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

void App::requestCloseSuspendedApp(const std::string &itemId) {
    const std::string runningTitle = titleForItemId(itemId);
    ConfirmState cs;
    cs.title = tr("Закрыть приложение?", "Close application?");
    cs.message = (ru() ? "Запущенная игра «" : "The running game \"") + runningTitle +
                 tr("» будет закрыта. Несохранённый прогресс может быть потерян.",
                    "\" will be closed. Unsaved progress may be lost.");
    cs.confirmLabel = tr("Закрыть", "Close");
    cs.cancelLabel = tr("Отмена", "Cancel");
    cs.action = ConfirmAction::CloseSuspendedApp;
    cs.payloadId = itemId;
    cs.destructive = true;
    cs.showCancel = true;
    cs.focus = 1;
    cs.returnTo = Overlay::None;
    openConfirm(cs);
}

void App::openConfirm(const ConfirmState &cs) {
    confirm_ = cs;
    overlay_ = Overlay::Confirm;
    toast_.active = false;
    dirty_ = true;
}

void App::activateConfirm() {
    // The dialog focuses Cancel by default (especially for destructive actions):
    // A/Confirm on the focused Cancel button must cancel, not confirm. Touch
    // "confirm:ok" sets focus=0 explicitly before calling this.
    if (confirm_.showCancel && confirm_.focus == 1) {
        cancelConfirm();
        return;
    }
    confirm_.focus = 0;
    performConfirm();
}

void App::cancelConfirm() {
    overlay_ = confirm_.returnTo;
    confirm_.action = ConfirmAction::None;
    dirty_ = true;
}

void App::requestDeleteLibraryItem(const std::string &itemId) {
    LibraryItem *it = item(itemId);
    if (!it || it->type == ObjType::Widget) return;
    const std::string title = displayTitle(*it);
    ConfirmState cs;
    cs.action = ConfirmAction::DeleteLibraryItem;
    cs.payloadId = itemId;
    cs.title = tr("Удалить с консоли?", "Delete from console?");
    if (it->type == ObjType::Homebrew) {
        cs.message = (ru() ? "Файл Homebrew «" : "Homebrew \"") + title + (ru() ? "» (" : "\" (") + it->path +
                     tr(") будет удалён с SD-карты. Обложка и настройки DeskNX для него также будут удалены. Отменить это действие нельзя.",
                        ") will be deleted from the SD card. Its DeskNX cover and settings will also be removed. This cannot be undone.");
    } else {
        cs.message = (ru() ? "Игра «" : "Game \"") + title +
                     tr("» будет полностью удалена с консоли. Отменить это действие нельзя.",
                        "\" will be permanently removed from the console. This cannot be undone.");
    }
    cs.confirmLabel = tr("Удалить", "Delete");
    cs.cancelLabel = tr("Отмена", "Cancel");
    cs.destructive = true;
    cs.showCancel = true;
    cs.focus = 1;
    cs.returnTo = Overlay::None;
    openConfirm(cs);
}

void App::performDeleteLibraryItem(const std::string &itemId) {
    auto found = items_.find(itemId);
    if (found == items_.end()) {
        overlay_ = Overlay::None;
        dirty_ = true;
        return;
    }
    const std::string title = displayTitle(found->second);
    const ObjType type = found->second.type;
    std::string err;
    bool ok = false;
    if (type == ObjType::Homebrew) {
        ok = platform_.deleteHomebrewFile(found->second.path, err);
    } else if (type == ObjType::Game) {
        ok = platform_.deleteInstalledApplication(itemId, err);
    }
    if (!ok) {
        LOG_WARN("app: delete item failed id=%s err=%s", itemId.c_str(), err.c_str());
        overlay_ = Overlay::None;
        dirty_ = true;
        showToast(err.empty() ? std::string(tr("Не удалось удалить приложение", "Could not delete the application"))
                              : sanitizeUtf8(err, 120, true),
                  2);
        return;
    }
    LOG_INFO("app: deleted item from console id=%s type=%d", itemId.c_str(), static_cast<int>(type));
    config_.items.erase(itemId);
    for (Desktop &d : config_.desktops) {
        d.cards.erase(std::remove_if(d.cards.begin(), d.cards.end(),
                                     [&](const Card &c) { return c.itemId == itemId; }),
                      d.cards.end());
    }
    items_.erase(itemId);
    scan_.seen.erase(itemId);
    if (libSelectedId_ == itemId) libSelectedId_.clear();
    saveConfig();
    overlay_ = Overlay::None;
    if (!config_.desktops.empty()) {
        const int di = std::clamp(config_.activeDesktop, 0, static_cast<int>(config_.desktops.size()) - 1);
        const int cnt = static_cast<int>(config_.desktops[static_cast<size_t>(di)].cards.size());
        if (deskFocusIndex_ >= cnt) deskFocusIndex_ = cnt > 0 ? cnt - 1 : -1;
    }
    rebuildVisible();
    ensureSelectionVisible();
    dirty_ = true;
    showToast((ru() ? "Удалено с консоли: " : "Removed from console: ") + sanitizeUtf8(title, 64, true), 1);
}

void App::performConfirm() {
    ConfirmAction act = confirm_.action;
    confirm_.action = ConfirmAction::None;
    if (act == ConfirmAction::OpenAlbum) {
        overlay_ = Overlay::None;
        dirty_ = true;
        if (!platform_.openGallery()) showToast(tr("Альбом недоступен", "Album unavailable"), 2);
        return;
    }
    if (act == ConfirmAction::PowerReboot || act == ConfirmAction::PowerShutdown) {
        const bool reboot = act == ConfirmAction::PowerReboot;
        saveConfig();
        flushConfigSave();
        const bool ok = reboot ? platform_.requestReboot() : platform_.requestShutdown();
        overlay_ = Overlay::None;
        dirty_ = true;
        LOG_INFO("app: power %s ok=%d", reboot ? "reboot" : "shutdown", ok ? 1 : 0);
        showToast(ok ? (reboot ? tr("Запрошена перезагрузка консоли", "Console reboot requested")
                               : tr("Запрошено выключение консоли", "Console shutdown requested"))
                     : (reboot ? tr("Система отклонила запрос перезагрузки", "The system rejected the reboot request")
                               : tr("Система отклонила запрос выключения", "The system rejected the shutdown request")),
                  ok ? 1 : 2);
        return;
    }
    if (act == ConfirmAction::LaunchClosingSuspended) {
        const std::string id = confirm_.payloadId;
        overlay_ = Overlay::None;
        startLaunchPrepared(id);
        return;
    }
    if (act == ConfirmAction::CloseSuspendedApp) {
        const std::string id = confirm_.payloadId;
        overlay_ = Overlay::None;
        std::string err;
        const bool ok = platform_.closeSuspendedHomeApp(id, err);
        dirty_ = true;
        if (ok) {
            LOG_INFO("app: suspended app closed id=%s", id.c_str());
            showToast(tr("Приложение закрыто", "Application closed"), 1);
        } else {
            LOG_WARN("app: close suspended app failed id=%s err=%s", id.c_str(), err.c_str());
            showToast(err.empty() ? std::string(tr("Не удалось закрыть приложение", "Could not close the application"))
                                  : sanitizeUtf8(err, 120, true),
                      2);
        }
        return;
    }
    if (act == ConfirmAction::DeleteLibraryItem) {
        const std::string id = confirm_.payloadId;
        overlay_ = Overlay::None;
        performDeleteLibraryItem(id);
        return;
    }
    if (act == ConfirmAction::InstallHomebrewMenu || act == ConfirmAction::RestoreHomebrewMenu) {
        const Overlay ret = confirm_.returnTo;
        std::string err;
        const bool install = act == ConfirmAction::InstallHomebrewMenu;
        const bool ok = install ? platform_.installHomebrewMenu(err) : platform_.restoreHomebrewMenu(err);
        refreshMenuState();
        overlay_ = ret;
        dirty_ = true;
        if (ok) {
            showToast(install ? tr("DeskNX установлен как hbmenu.nro — удерживайте R при запуске игры",
                                   "DeskNX installed as hbmenu.nro — hold R while starting a game")
                              : tr("Прежний hbmenu восстановлен из hbmenu.nro.bak",
                                   "Previous hbmenu restored from hbmenu.nro.bak"),
                      1);
        } else {
            LOG_WARN("app: hbmenu %s failed: %s", install ? "install" : "restore", err.c_str());
            showToast(err.empty() ? std::string(tr("Не удалось изменить hbmenu.nro", "Could not update hbmenu.nro"))
                                  : sanitizeUtf8(err, 140, true),
                      2);
        }
        return;
    }
    if (act == ConfirmAction::InstallHomeMenu) {
        const Overlay ret = confirm_.returnTo;
        std::string err;
        const bool ok = platform_.installHomeMenu(err);
        refreshMenuState();
        overlay_ = ret;
        dirty_ = true;
        if (ok) {
            LOG_INFO("app: HOME menu installed; reboot required");
            showToast(tr("DeskNX установлен как HOME-меню — перезагрузите консоль",
                         "DeskNX installed as the HOME menu — reboot the console"),
                      1);
        } else {
            LOG_WARN("app: HOME menu install failed: %s", err.c_str());
            showToast(err.empty() ? std::string(tr("Не удалось установить HOME-меню", "Could not install the HOME menu"))
                                  : sanitizeUtf8(err, 140, true),
                      2);
        }
        return;
    }
    if (act == ConfirmAction::RestoreHomeMenu) {
        const Overlay ret = confirm_.returnTo;
        std::string err;
        const bool ok = platform_.restoreHomeMenu(err);
        refreshMenuState();
        overlay_ = ret;
        dirty_ = true;
        if (ok) {
            LOG_INFO("app: HOME menu removed; reboot required");
            showToast(tr("DeskNX удалён из HOME-меню — после перезагрузки будет системный лаунчер",
                         "DeskNX removed from the HOME menu — reboot to get the system launcher"),
                      1);
        } else {
            LOG_WARN("app: HOME menu remove failed: %s", err.c_str());
            showToast(err.empty() ? std::string(tr("Не удалось удалить HOME-меню", "Could not remove the HOME menu"))
                                  : sanitizeUtf8(err, 140, true),
                      2);
        }
        return;
    }
    if (act == ConfirmAction::ReturnToSystemLauncher) {
        const Overlay ret = confirm_.returnTo;
        std::string err;
        const bool ok = platform_.restoreHomeMenu(err);
        refreshMenuState();
        overlay_ = ret;
        dirty_ = true;
        if (!ok) {
            LOG_WARN("app: return to system launcher failed: %s", err.c_str());
            showToast(err.empty() ? std::string(tr("Не удалось отключить автозапуск HOME-меню",
                                                   "Could not disable HOME-menu autostart"))
                                  : sanitizeUtf8(err, 140, true),
                      2);
            return;
        }
        saveConfig();
        flushConfigSave();
        LOG_INFO("app: HOME-menu autostart disabled; returning to system launcher");
        const bool rebooting = platform_.requestReboot();
        showToast(rebooting ? tr("Автозапуск DeskNX отключён — перезагрузка в системный лаунчер",
                                 "DeskNX autostart disabled — rebooting to the system launcher")
                            : tr("Автозапуск DeskNX отключён — перезагрузите консоль вручную",
                                 "DeskNX autostart disabled — reboot the console manually"),
                  1);
        return;
    }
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
        config_.reduceMotion = false;
        config_.wallpaperEffects = true;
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
    if (act == ConfirmAction::ResetAllSettings) {
        config_.theme = "aurora";
        config_.accent = "auto";
        config_.animations = true;
        config_.reduceMotion = false;
        config_.wallpaperEffects = true;
        config_.clock24 = true;
        config_.desktopWrap = true;
        config_.contextAnchored = true;
        config_.showKeyHints = true;
        for (Desktop &d : config_.desktops) d.wallpaper = "aurora";
        applyPalette();
        applyWallpaperNow(true);
        saveConfig();
        overlay_ = confirm_.returnTo;
        dirty_ = true;
        showToast(tr("Настройки сброшены", "Settings reset"), 1);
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

void App::requestResetAllSettings() {
    ConfirmState cs;
    cs.title = tr("Сбросить настройки?", "Reset settings?");
    cs.message = tr("Оформление, анимации, обои и поведение рабочего пространства вернутся к значениям по умолчанию. "
                    "Рабочие столы, раскладка, избранное и файлы сохранятся.",
                    "Appearance, motion, wallpapers and workspace behaviour will return to defaults. Desktops, layout, "
                    "favourites and files are kept.");
    cs.confirmLabel = tr("Сбросить", "Reset");
    cs.cancelLabel = tr("Отмена", "Cancel");
    cs.action = ConfirmAction::ResetAllSettings;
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
