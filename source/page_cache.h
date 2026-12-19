#pragma once

#include "gfx.h"
#include <cstring>
#include <memory>
#include <new>

namespace desknx {
// Two previous layers in addition to the active Canvas. No allocation on a
// hit or on same-page refresh. Allocation failure simply loses a cache entry.
class PageHistory {
    struct Slot {
        std::unique_ptr<RGBA[]> pixels;
        std::string key;
        int w = 0, h = 0;
    } slots_[2];
    unsigned victim_ = 0;
public:
    bool allocated() const { return slots_[0].pixels || slots_[1].pixels; }
    void clear() { for (auto &slot : slots_) slot = {}; }

    // Exchange the requested layer with the active one. A miss preserves the
    // outgoing page before the caller repaints the active canvas.
    bool exchange(Canvas &active, const std::string &oldKey, const std::string &wanted,
                  bool mayAllocate) {
        if (active.w <= 0 || active.h <= 0 || oldKey.empty() || wanted == oldKey) return false;
        for (unsigned i = 0; i < 2; ++i) {
            Slot &s = slots_[i];
            if (!s.pixels || s.w != active.w || s.h != active.h || s.key != wanted) continue;
            std::swap_ranges(active.px.begin(), active.px.end(), s.pixels.get());
            s.key = oldKey;
            victim_ = 1 - i;
            return true;
        }
        Slot &s = slots_[victim_];
        if (!s.pixels || s.w != active.w || s.h != active.h) {
            if (!mayAllocate) return false;
            s = {};
            s.pixels.reset(new (std::nothrow) RGBA[active.px.size()]);
            if (!s.pixels) return false;
            s.w = active.w;
            s.h = active.h;
        }
        std::memcpy(s.pixels.get(), active.px.data(), active.px.size() * sizeof(RGBA));
        s.key = oldKey;
        victim_ = 1 - victim_;
        return false;
    }
};
}
