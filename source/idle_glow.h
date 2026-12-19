#pragma once

namespace desknx {

// Only the decorative redraw cadence changes. The animation clock keeps running.
class IdleGlow {
public:
    static constexpr float kIdleSeconds = 15.0f;

    // Return true once on leaving idle so a pending slow tick can be cancelled.
    bool update(float dt, bool reset) {
        if (reset) {
            const bool wasIdle = idle();
            quietSeconds_ = 0.0f;
            return wasIdle;
        }
        if (!idle()) quietSeconds_ += dt;
        return false;
    }

    bool idle() const { return quietSeconds_ >= kIdleSeconds; }

    float interval(bool reduceMotion) const {
        if (idle()) return reduceMotion ? (1.0f / 3.0f) : (1.0f / 5.0f);
        return reduceMotion ? (1.0f / 12.0f) : (1.0f / 20.0f);
    }

private:
    double quietSeconds_ = 0.0;
};

} // namespace desknx
