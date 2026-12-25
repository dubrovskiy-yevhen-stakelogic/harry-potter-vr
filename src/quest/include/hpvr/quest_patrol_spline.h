#pragma once

// baseChar.MoveTo_FraySpline: patrol legs of a walker with
// bUseFraySplines (Lev2_HogFront Tut1Hermione0, Lev2_HogFront_2
// CutHagridClippers0) bend through their PatrolPoints instead of turning on the
// spot. Tangents follow PatrolPoint.CalcFraySplineTangent.

#include <algorithm>
#include <array>
#include <cmath>

namespace hpvr::quest::patrol_spline {

using Point = std::array<float, 3>;

struct Tangent {
    Point direction{};
    float out = 0;  // fTanLenOut: the length of the leg that starts here
    bool valid = false;
};
[[nodiscard]] inline Point Minus(const Point& a, const Point& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
[[nodiscard]] inline float Length(const Point& v) { return std::hypot(v[0], v[1], v[2]); }

// `authored`: the point's own heading when bUseOrientationForSplineTan is set.
[[nodiscard]] inline Tangent TangentAt(const Point& at, const Point* previous, const Point* next, const Point* authored) {
    Tangent t;
    if (!previous && !next) return t;
    const Point along = previous && next ? Minus(*next, *previous) : next ? Minus(*next, at) : Minus(at, *previous);
    t.out = next ? Length(Minus(*next, at)) : Length(along);
    const float length = Length(along);
    if (authored) t.direction = *authored;
    else if (length > 1e-4F) t.direction = {along[0] / length, along[1] / length, along[2] / length};
    t.valid = t.out > 1e-3F;
    return t;
}
[[nodiscard]] constexpr float EaseBetween(float t) {
    return t <= 0 ? 0.0F : t < .5F ? 2 * t * t : t < 1 ? 1 - 2 * (1 - t) * (1 - t) : 1.0F;
}
// The leg from `a` to `b` at `t` in 0..1. The tangent length is the leg's own
// (GetTanLenIn of b is GetTanLenOut of a).
[[nodiscard]] inline Point OnLeg(const Point& a, const Tangent& from, const Point& b, const Tangent& to, float t) {
    const float ease = EaseBetween(t);
    Point out{};
    for (std::size_t i = 0; i < 3; ++i) {
        const float v1 = a[i] + from.direction[i] * from.out * t, v2 = b[i] - to.direction[i] * from.out * (1 - t);
        out[i] = v1 + (v2 - v1) * ease;
    }
    return out;
}
// One tick: advances `progress` and returns the horizontal step from `position`,
// never faster than 1.5 times the ground speed. A negative progress is a leg
// just begun (or a restored one): it starts where the walker stands.
[[nodiscard]] inline Point Step(const Point& position, const Point& a, const Tangent& from, const Point& b, const Tangent& to,
                                float speed, float seconds, float& progress) {
    if (progress < 0) progress = std::clamp(1 - std::hypot(b[0] - position[0], b[2] - position[2]) / from.out, 0.0F, 1.0F);
    progress = std::min(1.0F, progress + speed * seconds / from.out);
    Point step = Minus(OnLeg(a, from, b, to, progress), position);
    step[1] = 0;
    const float length = std::hypot(step[0], step[2]), most = speed * 1.5F * seconds;
    if (length > most && length > 0) step = {step[0] * most / length, 0, step[2] * most / length};
    return step;
}

}  // namespace hpvr::quest::patrol_spline
