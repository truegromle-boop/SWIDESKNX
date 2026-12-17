#include "app.h"

#include <algorithm>

std::vector<std::string> App::topBarFocusItems() const {
    std::vector<std::string> items;
    items.push_back("top:settings");
    items.push_back("top:gallery");
    items.push_back("top:pads");
    items.push_back("top:tools");
    if (screen_ == Screen::Desktop) {
        items.push_back("top:prevdesk");
        items.push_back("top:deskpill");
        items.push_back("top:nextdesk");
    }
    items.push_back("top:profile");
    return items;
}

RectF App::topBarItemRect(const std::string &action) const {
    if (action == "top:settings") return RectF{184.0f, 16.0f, 44.0f, 44.0f};
    if (action == "top:gallery") return RectF{232.0f, 16.0f, 44.0f, 44.0f};
    if (action == "top:pads") return RectF{280.0f, 16.0f, 44.0f, 44.0f};
    if (action == "top:tools") return RectF{328.0f, 16.0f, 44.0f, 44.0f};
    if (action == "top:prevdesk") return RectF{504.0f, 18.0f, 40.0f, 40.0f};
    if (action == "top:deskpill") return RectF{500.0f, 13.0f, 280.0f, 50.0f};
    if (action == "top:nextdesk") return RectF{736.0f, 18.0f, 40.0f, 40.0f};
    if (action == "top:profile") return RectF{792.0f, 14.0f, 166.0f, 48.0f};
    return RectF{};
}

bool App::isTopBarAction(const std::string &action) const {
    const auto items = topBarFocusItems();
    return std::find(items.begin(), items.end(), action) != items.end();
}

void App::enterTopBar() {
    focusArea_ = FocusArea::TopBar;
    const int n = static_cast<int>(topBarFocusItems().size());
    if (topBarFocus_ < 0 || topBarFocus_ >= n) topBarFocus_ = 0;
    bumpFocus();
    dirty_ = true;
}

void App::enterDock() {
    focusArea_ = FocusArea::Dock;
    dockFocus_ = (screen_ == Screen::Desktop) ? 0 : (screen_ == Screen::Library ? 1 : 3);
    bumpFocus();
    dirty_ = true;
}

void App::activateTopBarItem() {
    const auto items = topBarFocusItems();
    if (items.empty()) return;
    const int idx = std::clamp(topBarFocus_, 0, static_cast<int>(items.size()) - 1);
    const std::string action = items[static_cast<size_t>(idx)];
    focusArea_ = FocusArea::Content;
    handleAction(action);
}

void App::navigateTopBar(uint32_t p) {
    if (p & (Btn::Back | Btn::Down)) {
        focusArea_ = FocusArea::Content;
        dirty_ = true;
        return;
    }
    const auto items = topBarFocusItems();
    const int n = static_cast<int>(items.size());
    if (n <= 0) {
        focusArea_ = FocusArea::Content;
        return;
    }
    if (p & Btn::Confirm) {
        activateTopBarItem();
        return;
    }
    int d = (p & Btn::Right ? 1 : 0) - (p & Btn::Left ? 1 : 0);
    if (d) {
        topBarFocus_ = ((topBarFocus_ + d) % n + n) % n;
        bumpFocus();
        dirty_ = true;
    }
}

void App::navigateDock(uint32_t p) {
    static const char *actions[4] = {"dock:desktop", "dock:library", "dock:desktops", "dock:settings"};
    if (p & (Btn::Back | Btn::Up)) {
        focusArea_ = FocusArea::Content;
        dirty_ = true;
        return;
    }
    if (p & Btn::Confirm) {
        const int idx = std::clamp(dockFocus_, 0, 3);
        focusArea_ = FocusArea::Content;
        handleAction(actions[idx]);
        return;
    }
    int d = (p & Btn::Right ? 1 : 0) - (p & Btn::Left ? 1 : 0);
    if (d) {
        dockFocus_ = ((dockFocus_ + d) % 4 + 4) % 4;
        bumpFocus();
        dirty_ = true;
    }
}
