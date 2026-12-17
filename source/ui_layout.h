#pragma once

// Lightweight layout primitives shared by rendering and hit-testing. The goal
// is a single source of truth for geometry: draw code and hit regions read the
// same RectF values instead of duplicating magic pixel coordinates.

#include <algorithm>
#include <cmath>

struct RectF {
    float x = 0, y = 0, w = 0, h = 0;
    bool contains(float px, float py) const { return px >= x && py >= y && px < x + w && py < y + h; }
    float cx() const { return x + w * 0.5f; }
    float cy() const { return y + h * 0.5f; }
    float right() const { return x + w; }
    float bottom() const { return y + h; }
};

namespace ui_layout {

// ----- Background / gyroscope parallax -----
// The wallpaper cache is rendered with an overscan margin so a small tilt-driven
// shift never exposes empty edges.
constexpr int kBgPad = 36;
constexpr float kParallaxMaxX = 26.0f;
constexpr float kParallaxMaxY = 16.0f;

inline RectF inset(RectF r, float dx, float dy) { return RectF{r.x + dx, r.y + dy, r.w - dx * 2.0f, r.h - dy * 2.0f}; }
inline RectF inset(RectF r, float d) { return inset(r, d, d); }
inline RectF centered(RectF outer, float w, float h) {
    return RectF{outer.x + (outer.w - w) * 0.5f, outer.y + (outer.h - h) * 0.5f, w, h};
}
inline RectF rowCell(RectF row, int index, int count, float gap) {
    if (count <= 0) return RectF{};
    const float cw = (row.w - gap * static_cast<float>(count - 1)) / static_cast<float>(count);
    return RectF{row.x + static_cast<float>(index) * (cw + gap), row.y, cw, row.h};
}
inline float columnWidth(float total, int count, float gap) {
    if (count <= 0) return 0.0f;
    return (total - gap * static_cast<float>(count - 1)) / static_cast<float>(count);
}
// Small pill/circle helpers returning non-overlapping RectF regions.
inline RectF padLeft(RectF r, float d) { return RectF{r.x + d, r.y, std::max(0.0f, r.w - d), r.h}; }
inline RectF padRight(RectF r, float d) { return RectF{r.x, r.y, std::max(0.0f, r.w - d), r.h}; }

// ----- Top bar geometry (1280x720 logical pixels) -----
// Visual surfaces are compact 44px controls; hit rectangles keep generous
// touch targets. Focus rings use the visual rects.
constexpr float kTopBarH = 64.0f;
inline RectF topProfileSurface() { return RectF{24.0f, 15.0f, 208.0f, 44.0f}; }
inline RectF topProfileHit() { return RectF{24.0f, 14.0f, 214.0f, 48.0f}; }
inline RectF topCenterSurface() { return RectF{500.0f, 15.0f, 280.0f, 44.0f}; }
inline RectF topCenterHit() { return RectF{500.0f, 13.0f, 280.0f, 50.0f}; }
inline RectF topQuickSurface(int i) { return RectF{802.0f + static_cast<float>(i) * 52.0f, 16.0f, 40.0f, 40.0f}; }
inline RectF topQuickHit(int i) { return RectF{800.0f + static_cast<float>(i) * 52.0f, 16.0f, 44.0f, 44.0f}; }
inline RectF topPrevSurface() { return RectF{507.0f, 20.0f, 34.0f, 34.0f}; }
inline RectF topNextSurface() { return RectF{739.0f, 20.0f, 34.0f, 34.0f}; }
inline RectF topPrevHit() { return RectF{504.0f, 18.0f, 40.0f, 40.0f}; }
inline RectF topNextHit() { return RectF{736.0f, 18.0f, 40.0f, 40.0f}; }
inline RectF topTimeZone() { return RectF{958.0f, 14.0f, 162.0f, 48.0f}; }
inline RectF topStatusZone() { return RectF{1124.0f, 14.0f, 132.0f, 48.0f}; }

// ----- Dock geometry -----
constexpr float kDockPanelX = 376.0f;
constexpr float kDockTabW = 124.0f;
constexpr float kDockGap = 4.0f;
constexpr float kDockPadX = 10.0f;
constexpr float kDockPanelW = 4.0f * kDockTabW + 3.0f * kDockGap + 2.0f * kDockPadX; // 528
constexpr float kDockPanelY = 636.0f;
constexpr float kDockPanelH = 46.0f;
inline RectF dockPanel() { return RectF{kDockPanelX, kDockPanelY, kDockPanelW, kDockPanelH}; }
inline RectF dockTab(int i) {
    return RectF{kDockPanelX + kDockPadX + static_cast<float>(i) * (kDockTabW + kDockGap), kDockPanelY + 4.0f, kDockTabW,
                 kDockPanelH - 8.0f};
}
inline RectF dockTabHit(int i) {
    return RectF{dockTab(i).x, 634.0f, kDockTabW, 50.0f};
}

// ----- Settings layout -----
constexpr float kSetMarginX = 40.0f;
constexpr float kSetTop = 80.0f;
constexpr float kSetHeight = 540.0f;
constexpr float kSetSidebarW = 248.0f;
constexpr float kSetRowH = 40.0f;
constexpr float kSetRowGap = 5.0f;
constexpr float kSetRowStep = kSetRowH + kSetRowGap; // 45
constexpr int kSetVisibleRows = 10;
constexpr float kSetSidebarItemH = 58.0f;
constexpr float kSetSidebarItemGap = 8.0f;
constexpr float kSetSidebarListY = 52.0f;
inline RectF setSidebarRect() { return RectF{40.0f, kSetTop, kSetSidebarW, kSetHeight}; }
inline RectF setMainRect() { return RectF{300.0f, kSetTop, 940.0f, kSetHeight}; }
inline RectF setSidebarItemRect(int i) {
    return RectF{50.0f, kSetTop + kSetSidebarListY + static_cast<float>(i) * (kSetSidebarItemH + kSetSidebarItemGap),
                 kSetSidebarW - 20.0f, kSetSidebarItemH};
}
inline RectF setRowsArea(RectF main) { return RectF{main.x + 24.0f, main.y + 78.0f, main.w - 48.0f, main.h - 94.0f}; }

// ----- Library layout -----
constexpr int kLibCols = 4;
constexpr int kLibVisibleRows = 3;
constexpr float kLibMarginX = 40.0f;
constexpr float kLibContentW = 1280.0f - 2.0f * kLibMarginX; // 1200
constexpr float kLibToolbarY = 78.0f;
constexpr float kLibToolbarH = 42.0f;
constexpr float kLibGridY = 132.0f;
constexpr float kLibGridH = 470.0f; // bottom = 602
constexpr float kLibGapX = 16.0f;
constexpr float kLibGapY = 14.0f;
constexpr float kLibCardW = (kLibContentW - 3.0f * kLibGapX) / 4.0f; // 288
constexpr float kLibCardH = (kLibGridH - 2.0f * kLibGapY) / 3.0f;   // ~147.33
constexpr float kLibPitchX = kLibCardW + kLibGapX;
constexpr float kLibPitchY = kLibCardH + kLibGapY;
inline RectF libGridArea() { return RectF{kLibMarginX, kLibGridY, kLibContentW, kLibGridH}; }
inline RectF libToolbarRect() { return RectF{kLibMarginX, kLibToolbarY, kLibContentW, kLibToolbarH}; }
inline RectF libSearchRect() { return RectF{kLibMarginX, kLibToolbarY, 222.0f, kLibToolbarH}; }
inline RectF libDetailsToggleRect() { return RectF{1280.0f - kLibMarginX - 42.0f, kLibToolbarY, 42.0f, kLibToolbarH}; }
inline RectF libRescanRect() { return RectF{libDetailsToggleRect().x - 8.0f - 112.0f, kLibToolbarY, 112.0f, kLibToolbarH}; }
inline RectF libSortRect() { return RectF{libRescanRect().x - 8.0f - 148.0f, kLibToolbarY, 148.0f, kLibToolbarH}; }
inline RectF libDetailsDrawer() { return RectF{1280.0f - kLibMarginX - 372.0f, kLibGridY, 372.0f, kLibGridH}; }
inline RectF libCardRect(RectF gridArea, int index, float scrollRows) {
    const int row = index / kLibCols;
    const int col = index % kLibCols;
    return RectF{gridArea.x + static_cast<float>(col) * kLibPitchX,
                 gridArea.y + static_cast<float>(row) * kLibPitchY - scrollRows * kLibPitchY, kLibCardW, kLibCardH};
}

} // namespace ui_layout
