#pragma once
#include <cstdint>

namespace desknx::album {
// Deadline for unconfirmed handoff only, never for time spent browsing.
struct Guard {
    enum class Action { None, Probe, ExitPending, GiveUp };
    void start(uint64_t nowMs) { *this = {}; started_ = nowMs; armed_ = true; }
    void observe(bool background, bool sleeping) { if (background || sleeping) reset(); }
    bool expired(uint64_t nowMs) const {
        return armed_ && nowMs >= started_ && nowMs - started_ >= 8000;
    }
    void reset() { armed_ = false; }
    void exitAccepted() { closing_ = true; }
    Action poll(uint64_t nowMs) {
        if (!expired(nowMs) || nowMs < next_) return Action::None;
        if (attempts_ >= 3) { reset(); return Action::GiveUp; }
        ++attempts_;
        next_ = nowMs + 1500;
        return closing_ ? Action::ExitPending : Action::Probe;
    }
private:
    uint64_t started_ = 0;
    uint64_t next_ = 0;
    unsigned attempts_ = 0;
    bool closing_ = false;
    bool armed_ = false;
};
}
