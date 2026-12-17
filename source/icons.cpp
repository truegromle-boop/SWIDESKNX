#include "icons.h"

#include <cmath>
#include <initializer_list>

namespace {

constexpr float kPi = 3.14159265358979323846f;

struct P {
    float x, y;
};

inline P operator+(P a, P b) { return {a.x + b.x, a.y + b.y}; }
inline P operator-(P a, P b) { return {a.x - b.x, a.y - b.y}; }
inline P operator*(P a, float k) { return {a.x * k, a.y * k}; }
inline float dot(P a, P b) { return a.x * b.x + a.y * b.y; }
inline float len(P a) { return std::sqrt(dot(a, a)); }

inline float sdCircle(P p, float cx, float cy, float r) {
    return std::sqrt((p.x - cx) * (p.x - cx) + (p.y - cy) * (p.y - cy)) - r;
}

inline float sdRoundRect(P p, float cx, float cy, float hx, float hy, float r) {
    return sdRoundBox(p.x, p.y, cx, cy, hx, hy, r);
}

inline float sdSegmentP(P p, P a, P b, float r) { return sdSegment(p.x, p.y, a.x, a.y, b.x, b.y) - r; }

inline float sdRing(P p, float cx, float cy, float r, float halfT) {
    float d = std::sqrt((p.x - cx) * (p.x - cx) + (p.y - cy) * (p.y - cy));
    return std::fabs(d - r) - halfT;
}

inline float sdArc(P p, float cx, float cy, float r, float a0, float a1, float halfT) {
    float dx = p.x - cx, dy = p.y - cy;
    float ang = std::atan2(dy, dx);
    // Normalize angle relative to a0..a1 interval (handles wrap).
    auto norm = [](float a) {
        while (a < -kPi) a += 2.0f * kPi;
        while (a > kPi) a -= 2.0f * kPi;
        return a;
    };
    if (a1 < a0) std::swap(a0, a1);
    float mid = (a0 + a1) * 0.5f;
    float half = (a1 - a0) * 0.5f;
    float diff = std::fabs(norm(ang - mid));
    if (diff <= half) {
        return std::fabs(std::sqrt(dx * dx + dy * dy) - r) - halfT;
    }
    // Distance to the nearest arc endpoint.
    P e0{cx + std::cos(a0) * r, cy + std::sin(a0) * r};
    P e1{cx + std::cos(a1) * r, cy + std::sin(a1) * r};
    float d = std::min(len(p - e0), len(p - e1));
    return d - halfT;
}

template <size_t N>
inline float sdPoly(P p, const P (&v)[N]) {
    float d = dot(p - v[0], p - v[0]);
    float s = 1.0f;
    for (size_t i = 0, j = N - 1; i < N; j = i, i++) {
        P e = v[j] - v[i];
        P w = p - v[i];
        float denom = std::max(1e-9f, dot(e, e));
        P b = w - e * std::clamp(dot(w, e) / denom, 0.0f, 1.0f);
        d = std::min(d, dot(b, b));
        bool c1 = p.y >= v[i].y;
        bool c2 = p.y < v[j].y;
        bool c3 = e.x * w.y > e.y * w.x;
        if ((c1 && c2 && c3) || (!c1 && !c2 && !c3)) s = -s;
    }
    return s * std::sqrt(d);
}

template <size_t N>
inline float sdPolyStroke(P p, const P (&v)[N], float halfT) {
    // Distance to polygon edges only.
    float d = 1e9f;
    for (size_t i = 0, j = N - 1; i < N; j = i, i++) {
        float dd = sdSegment(p.x, p.y, v[i].x, v[i].y, v[j].x, v[j].y);
        d = std::min(d, dd);
    }
    return d - halfT;
}

inline float starPolySDF(P p, float outer, float inner, int points) {
    P v[10];
    int n = points * 2;
    for (int i = 0; i < n; ++i) {
        float ang = -kPi * 0.5f + static_cast<float>(i) * kPi / static_cast<float>(points);
        float r = (i % 2 == 0) ? outer : inner;
        v[i] = P{std::cos(ang) * r, std::sin(ang) * r};
    }
    // Manual polygon SDF for arbitrary count (up to 10).
    float d = dot(p - v[0], p - v[0]);
    float s = 1.0f;
    for (int i = 0, j = n - 1; i < n; j = i, i++) {
        P e = v[j] - v[i];
        P w = p - v[i];
        float denom = std::max(1e-9f, dot(e, e));
        P b = w - e * std::clamp(dot(w, e) / denom, 0.0f, 1.0f);
        d = std::min(d, dot(b, b));
        bool c1 = p.y >= v[i].y;
        bool c2 = p.y < v[j].y;
        bool c3 = e.x * w.y > e.y * w.x;
        if ((c1 && c2 && c3) || (!c1 && !c2 && !c3)) s = -s;
    }
    return s * std::sqrt(d);
}

inline float starStroke(P p, float outer, float inner, int points, float halfT) {
    P v[10];
    int n = points * 2;
    for (int i = 0; i < n; ++i) {
        float ang = -kPi * 0.5f + static_cast<float>(i) * kPi / static_cast<float>(points);
        float r = (i % 2 == 0) ? outer : inner;
        v[i] = P{std::cos(ang) * r, std::sin(ang) * r};
    }
    float d = 1e9f;
    for (int i = 0, j = n - 1; i < n; j = i, i++) {
        d = std::min(d, sdSegment(p.x, p.y, v[i].x, v[i].y, v[j].x, v[j].y));
    }
    return d - halfT;
}

inline float opUnion(float a, float b) { return std::min(a, b); }
inline float opSub(float a, float b) { return std::max(a, -b); }

float gearSdf(P p) {
    float r = len(p);
    float ang = std::atan2(p.y, p.x);
    float sector = std::fmod(ang + kPi / 8.0f + 2.0f * kPi, kPi / 4.0f) - kPi / 8.0f;
    P q{r * std::cos(sector), r * std::sin(sector)};
    float tooth = sdRoundRect(q, 0.62f, 0.0f, 0.15f, 0.17f, 0.06f);
    float body = sdRing(p, 0.0f, 0.0f, 0.42f, 0.13f);
    float hole = sdCircle(p, 0.0f, 0.0f, 0.19f);
    return opSub(opUnion(tooth, body), hole);
}

float arrowHead(P p, P tip, float angle, float length, float halfWidth) {
    // Triangle pointing along angle at tip.
    P dir{std::cos(angle), std::sin(angle)};
    P nrm{-dir.y, dir.x};
    P base = tip - dir * length;
    P a = base + nrm * halfWidth;
    P b = base - nrm * halfWidth;
    // triangle sdf
    P v[3] = {tip, a, b};
    return sdPoly(p, v);
}

} // namespace

void drawIcon(Canvas &c, Icon icon, float cx, float cy, float size, RGBA color) {
    if (color.a == 0 || size <= 0.0f) return;
    const float hs = size * 0.5f;
    auto emit = [&](auto sd) {
        c.fillSDF(cx - hs - 1.0f, cy - hs - 1.0f, size + 2.0f, size + 2.0f,
                  [&](float px, float py) {
                      P p{(px - cx) / hs, (py - cy) / hs};
                      return sd(p) * hs;
                  },
                  color);
    };

    switch (icon) {
    case Icon::Home: // bento dashboard tiles
        emit([](P p) {
            float d = sdRoundRect(p, -0.33f, -0.34f, 0.35f, 0.32f, 0.11f);
            d = opUnion(d, sdRoundRect(p, 0.40f, -0.51f, 0.28f, 0.15f, 0.09f));
            d = opUnion(d, sdRoundRect(p, 0.40f, -0.14f, 0.28f, 0.14f, 0.09f));
            d = opUnion(d, sdRoundRect(p, 0.0f, 0.50f, 0.73f, 0.15f, 0.1f));
            return d;
        });
        break;
    case Icon::Library:
        emit([](P p) {
            float d = sdRoundRect(p, -0.37f, -0.37f, 0.28f, 0.28f, 0.11f);
            d = opUnion(d, sdRoundRect(p, 0.37f, -0.37f, 0.28f, 0.28f, 0.11f));
            d = opUnion(d, sdRoundRect(p, -0.37f, 0.37f, 0.28f, 0.28f, 0.11f));
            d = opUnion(d, sdRoundRect(p, 0.37f, 0.37f, 0.28f, 0.28f, 0.11f));
            return d;
        });
        break;
    case Icon::Layers:
        emit([](P p) {
            float back = sdRoundRect(p, -0.14f, 0.16f, 0.56f, 0.48f, 0.17f);
            float backStroke = std::fabs(back) - 0.075f;
            float front = sdRoundRect(p, 0.12f, -0.12f, 0.56f, 0.48f, 0.17f);
            // Cut out a gap around the front card in the back outline for a layered look.
            float gap = sdRoundRect(p, 0.12f, -0.12f, 0.68f, 0.60f, 0.22f);
            return opUnion(opSub(backStroke, gap), front);
        });
        break;
    case Icon::Settings:
        emit([](P p) { return gearSdf(p); });
        break;
    case Icon::Clock:
        emit([](P p) {
            float d = sdRing(p, 0.0f, 0.0f, 0.68f, 0.075f);
            d = opUnion(d, sdSegmentP(p, {0.0f, 0.0f}, {0.0f, -0.42f}, 0.075f));
            d = opUnion(d, sdSegmentP(p, {0.0f, 0.0f}, {0.32f, 0.12f}, 0.075f));
            return d;
        });
        break;
    case Icon::Battery:
        emit([](P p) {
            float body = std::fabs(sdRoundRect(p, -0.08f, 0.0f, 0.68f, 0.38f, 0.17f)) - 0.065f;
            float cap = sdRoundRect(p, 0.72f, 0.0f, 0.08f, 0.15f, 0.05f);
            float fill = sdRoundRect(p, -0.14f, 0.0f, 0.46f, 0.21f, 0.07f);
            return opUnion(opUnion(body, cap), fill);
        });
        break;
    case Icon::Wifi:
        emit([](P p) {
            float d = sdCircle(p, 0.0f, 0.60f, 0.115f);
            float c = 0.62f;
            float a = -kPi * 0.5f - 0.78f;
            float b = -kPi * 0.5f + 0.78f;
            d = opUnion(d, sdArc(p, 0.0f, c, 0.36f, a, b, 0.08f));
            d = opUnion(d, sdArc(p, 0.0f, c, 0.65f, a, b, 0.08f));
            d = opUnion(d, sdArc(p, 0.0f, c, 0.94f, a, b, 0.08f));
            return d;
        });
        break;
    case Icon::Bluetooth:
        emit([](P p) {
            float d = sdSegmentP(p, {0.0f, -0.68f}, {0.0f, 0.68f}, 0.082f);
            d = opUnion(d, sdSegmentP(p, {0.0f, -0.68f}, {0.44f, -0.30f}, 0.082f));
            d = opUnion(d, sdSegmentP(p, {0.44f, -0.30f}, {-0.34f, 0.28f}, 0.082f));
            d = opUnion(d, sdSegmentP(p, {0.0f, 0.68f}, {0.44f, 0.30f}, 0.082f));
            d = opUnion(d, sdSegmentP(p, {0.44f, 0.30f}, {-0.34f, -0.28f}, 0.082f));
            return d;
        });
        break;
    case Icon::Gamepad:
        emit([](P p) {
            float d = std::fabs(sdRoundRect(p, 0.0f, 0.06f, 0.74f, 0.40f, 0.32f)) - 0.07f;
            d = opUnion(d, sdRoundRect(p, -0.40f, 0.02f, 0.16f, 0.05f, 0.04f));
            d = opUnion(d, sdRoundRect(p, -0.40f, 0.02f, 0.05f, 0.16f, 0.04f));
            d = opUnion(d, sdCircle(p, 0.30f, -0.08f, 0.075f));
            d = opUnion(d, sdCircle(p, 0.50f, 0.12f, 0.075f));
            return d;
        });
        break;
    case Icon::Star:
        emit([](P p) { return starStroke(p, 0.86f, 0.40f, 5, 0.065f); });
        break;
    case Icon::StarFilled:
        emit([](P p) { return starPolySDF(p, 0.88f, 0.41f, 5); });
        break;
    case Icon::Search:
        emit([](P p) {
            float d = sdRing(p, -0.12f, -0.12f, 0.50f, 0.085f);
            d = opUnion(d, sdSegmentP(p, {0.25f, 0.25f}, {0.70f, 0.70f}, 0.095f));
            return d;
        });
        break;
    case Icon::Plus:
        emit([](P p) {
            float d = sdSegmentP(p, {-0.62f, 0.0f}, {0.62f, 0.0f}, 0.085f);
            d = opUnion(d, sdSegmentP(p, {0.0f, -0.62f}, {0.0f, 0.62f}, 0.085f));
            return d;
        });
        break;
    case Icon::Refresh:
        emit([](P p) {
            float a0 = -kPi * 0.5f;
            float a1 = kPi * 0.82f;
            float d = sdArc(p, 0.0f, 0.0f, 0.58f, a0, a1, 0.085f);
            // arrowhead at a1 going clockwise (decreasing angle)
            P tip{std::cos(a1) * 0.58f, std::sin(a1) * 0.58f};
            float d2 = arrowHead(p, tip + P{0.10f, 0.10f}, a1 + kPi * 0.62f, 0.42f, 0.26f);
            float d3 = arrowHead(p, P{std::cos(a0) * 0.58f - 0.10f, std::sin(a0) * 0.58f - 0.10f}, a0 - kPi * 0.38f,
                                 0.42f, 0.26f);
            return opUnion(opUnion(d, d2), d3);
        });
        break;
    case Icon::ChevronLeft:
        emit([](P p) {
            float d = sdSegmentP(p, {0.18f, -0.48f}, {-0.30f, 0.0f}, 0.085f);
            d = opUnion(d, sdSegmentP(p, {-0.30f, 0.0f}, {0.18f, 0.48f}, 0.085f));
            return d;
        });
        break;
    case Icon::ChevronRight:
        emit([](P p) {
            float d = sdSegmentP(p, {-0.18f, -0.48f}, {0.30f, 0.0f}, 0.085f);
            d = opUnion(d, sdSegmentP(p, {0.30f, 0.0f}, {-0.18f, 0.48f}, 0.085f));
            return d;
        });
        break;
    case Icon::ChevronDown:
        emit([](P p) {
            float d = sdSegmentP(p, {-0.48f, -0.18f}, {0.0f, 0.30f}, 0.085f);
            d = opUnion(d, sdSegmentP(p, {0.0f, 0.30f}, {0.48f, -0.18f}, 0.085f));
            return d;
        });
        break;
    case Icon::Play:
        emit([](P p) {
            P v[3] = {{-0.32f, -0.55f}, {0.58f, 0.0f}, {-0.32f, 0.55f}};
            return sdPoly(p, v);
        });
        break;
    case Icon::Check:
        emit([](P p) {
            float d = sdSegmentP(p, {-0.58f, 0.02f}, {-0.16f, 0.44f}, 0.095f);
            d = opUnion(d, sdSegmentP(p, {-0.16f, 0.44f}, {0.62f, -0.40f}, 0.095f));
            return d;
        });
        break;
    case Icon::Trash:
        emit([](P p) {
            float d = sdSegmentP(p, {-0.58f, -0.40f}, {0.58f, -0.40f}, 0.07f);
            d = opUnion(d, sdRoundRect(p, 0.0f, -0.62f, 0.26f, 0.12f, 0.05f) + 0.07f); // handle outline
            d = std::min(d, std::fabs(sdRoundRect(p, 0.26f, 0.0f, 0.0f, 0.0f, 0.0f)));
            float body = std::fabs(sdRoundRect(p, 0.0f, 0.20f, 0.40f, 0.46f, 0.12f)) - 0.065f;
            // Remove top edge inside lid area for cleaner look.
            float topCut = std::fabs(p.y + 0.27f) - 0.10f;
            body = opUnion(body, sdSegmentP(p, {-0.40f, -0.26f}, {0.40f, -0.26f}, 0.0f) + 0.0f);
            d = opUnion(d, body);
            d = opUnion(d, sdSegmentP(p, {-0.14f, 0.0f}, {-0.14f, 0.42f}, 0.055f));
            d = opUnion(d, sdSegmentP(p, {0.14f, 0.0f}, {0.14f, 0.42f}, 0.055f));
            (void)topCut;
            return d;
        });
        break;
    case Icon::Move:
        emit([](P p) {
            float d = sdSegmentP(p, {-0.55f, 0.0f}, {0.55f, 0.0f}, 0.07f);
            d = opUnion(d, sdSegmentP(p, {0.0f, -0.55f}, {0.0f, 0.55f}, 0.07f));
            d = opUnion(d, arrowHead(p, {0.82f, 0.0f}, 0.0f, 0.34f, 0.24f));
            d = opUnion(d, arrowHead(p, {-0.82f, 0.0f}, kPi, 0.34f, 0.24f));
            d = opUnion(d, arrowHead(p, {0.0f, 0.82f}, kPi * 0.5f, 0.34f, 0.24f));
            d = opUnion(d, arrowHead(p, {0.0f, -0.82f}, -kPi * 0.5f, 0.34f, 0.24f));
            return d;
        });
        break;
    case Icon::Resize:
        emit([](P p) {
            float d = sdSegmentP(p, {-0.58f, -0.24f}, {-0.58f, -0.58f}, 0.07f);
            d = opUnion(d, sdSegmentP(p, {-0.58f, -0.58f}, {-0.24f, -0.58f}, 0.07f));
            d = opUnion(d, sdSegmentP(p, {0.58f, 0.24f}, {0.58f, 0.58f}, 0.07f));
            d = opUnion(d, sdSegmentP(p, {0.58f, 0.58f}, {0.24f, 0.58f}, 0.07f));
            d = opUnion(d, sdSegmentP(p, {-0.30f, 0.30f}, {0.30f, -0.30f}, 0.075f));
            return d;
        });
        break;
    case Icon::Info:
        emit([](P p) {
            float d = sdRing(p, 0.0f, 0.0f, 0.68f, 0.075f);
            d = opUnion(d, sdCircle(p, 0.0f, -0.34f, 0.10f));
            d = opUnion(d, sdSegmentP(p, {0.0f, -0.05f}, {0.0f, 0.42f}, 0.085f));
            return d;
        });
        break;
    case Icon::Edit:
        emit([](P p) {
            float d = sdSegmentP(p, {-0.50f, 0.48f}, {0.42f, -0.44f}, 0.135f);
            d = opUnion(d, sdSegmentP(p, {-0.68f, 0.68f}, {-0.50f, 0.50f}, 0.12f));
            d = opUnion(d, sdSegmentP(p, {-0.55f, 0.74f}, {0.55f, 0.74f}, 0.06f));
            return d;
        });
        break;
    case Icon::Sparkles:
        emit([](P p) {
            // Large four-point sparkle with a small companion star.
            const P c{-0.12f, 0.12f};
            P star[8];
            for (int i = 0; i < 8; ++i) {
                float ang = -kPi * 0.5f + static_cast<float>(i) * kPi / 4.0f;
                float rr = (i % 2 == 0) ? 0.72f : 0.25f;
                star[i] = P{c.x + std::cos(ang) * rr, c.y + std::sin(ang) * rr};
            }
            float d = sdPoly(p, star);
            P q{p.x - 0.50f, p.y + 0.46f};
            d = opUnion(d, starPolySDF(q, 0.21f, 0.065f, 4));
            return d;
        });
        break;
    case Icon::Memory:
        emit([](P p) {
            float d = std::fabs(sdRoundRect(p, 0.0f, 0.0f, 0.50f, 0.50f, 0.14f)) - 0.065f;
            d = opUnion(d, sdRoundRect(p, 0.0f, 0.0f, 0.17f, 0.17f, 0.04f));
            for (float o : {-0.28f, 0.0f, 0.28f}) {
                d = opUnion(d, sdSegmentP(p, {o, -0.50f}, {o, -0.74f}, 0.055f));
                d = opUnion(d, sdSegmentP(p, {o, 0.50f}, {o, 0.74f}, 0.055f));
                d = opUnion(d, sdSegmentP(p, {-0.50f, o}, {-0.74f, o}, 0.055f));
                d = opUnion(d, sdSegmentP(p, {0.50f, o}, {0.74f, o}, 0.055f));
            }
            return d;
        });
        break;
    case Icon::Storage:
        emit([](P p) {
            P v[5] = {{-0.46f, -0.72f}, {0.18f, -0.72f}, {0.58f, -0.32f}, {0.58f, 0.72f}, {-0.46f, 0.72f}};
            float d = sdPolyStroke(p, v, 0.065f);
            d = opUnion(d, std::fabs(p.x - (-0.24f)) - 0.045f + std::fabs(p.y + 0.36f) * 0.0f);
            d = 1e9f;
            d = opUnion(d, sdPolyStroke(p, v, 0.065f));
            // contact pins
            for (float x : {-0.20f, 0.04f, 0.28f}) {
                d = std::min(d, std::fabs(std::max(std::fabs(p.x - x) - 0.035f, std::fabs(p.y + 0.44f) - 0.16f)) - 0.035f);
            }
            return d;
        });
        break;
    case Icon::Warning:
        emit([](P p) {
            P v[3] = {{-0.72f, 0.60f}, {0.0f, -0.66f}, {0.72f, 0.60f}};
            float d = sdPolyStroke(p, v, 0.075f);
            d = opUnion(d, sdSegmentP(p, {0.0f, -0.20f}, {0.0f, 0.20f}, 0.08f));
            d = opUnion(d, sdCircle(p, 0.0f, 0.40f, 0.085f));
            return d;
        });
        break;
    case Icon::Close:
        emit([](P p) {
            float d = sdSegmentP(p, {-0.48f, -0.48f}, {0.48f, 0.48f}, 0.09f);
            d = opUnion(d, sdSegmentP(p, {0.48f, -0.48f}, {-0.48f, 0.48f}, 0.09f));
            return d;
        });
        break;
    case Icon::Back:
        emit([](P p) {
            float d = sdSegmentP(p, {-0.55f, 0.0f}, {0.62f, 0.0f}, 0.08f);
            d = opUnion(d, sdSegmentP(p, {-0.55f, 0.0f}, {-0.14f, -0.42f}, 0.08f));
            d = opUnion(d, sdSegmentP(p, {-0.55f, 0.0f}, {-0.14f, 0.42f}, 0.08f));
            return d;
        });
        break;
    case Icon::Keyboard:
        emit([](P p) {
            float d = std::fabs(sdRoundRect(p, 0.0f, 0.0f, 0.80f, 0.52f, 0.14f)) - 0.06f;
            for (float x : {-0.45f, -0.15f, 0.15f, 0.45f}) {
                d = opUnion(d, sdRoundRect(p, x, -0.18f, 0.055f, 0.055f, 0.025f));
            }
            for (float x : {-0.32f, 0.0f, 0.32f}) {
                d = opUnion(d, sdRoundRect(p, x, 0.05f, 0.055f, 0.055f, 0.025f));
            }
            d = opUnion(d, sdRoundRect(p, 0.0f, 0.27f, 0.30f, 0.05f, 0.025f));
            return d;
        });
        break;
    case Icon::Folder:
        emit([](P p) {
            float d = sdRoundRect(p, -0.38f, -0.44f, 0.34f, 0.16f, 0.08f);
            d = opUnion(d, sdRoundRect(p, 0.0f, 0.12f, 0.76f, 0.52f, 0.15f));
            return d;
        });
        break;
    case Icon::More:
        emit([](P p) {
            float d = sdCircle(p, -0.45f, 0.0f, 0.115f);
            d = opUnion(d, sdCircle(p, 0.0f, 0.0f, 0.115f));
            d = opUnion(d, sdCircle(p, 0.45f, 0.0f, 0.115f));
            return d;
        });
        break;
    case Icon::Moon:
        emit([](P p) {
            float d = sdCircle(p, -0.08f, 0.04f, 0.72f);
            float cut = sdCircle(p, 0.36f, -0.30f, 0.62f);
            return opSub(d, cut);
        });
        break;
    }
}
