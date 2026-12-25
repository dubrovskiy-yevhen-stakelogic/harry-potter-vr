#pragma once
// Engine.BlockAll / Engine.BlockPlayer keypoints as analytic
// player blockers. One reader of the authored shape and one solver for every
// map that has no controller of its own for them (kMapBlockVolumes rows).
//
// Shape, from the owned package:
//   * Engine.Keypoint defaults CollisionRadius 10 and CollisionHeight 10 (they
//     override Engine.Actor's 22/22), BlockAll/BlockPlayer add only flags.
//   * CollideType 0 is an upright cylinder, 1 an oriented one, 2 (CT_Box) an
//     oriented box with half extents CollisionRadius (local X), CollisionWidth
//     (local Y) and CollisionHeight (local Z).
//   * No class serializes a CollisionWidth default. A box authored without one
//     is square: on Lev_Tut2 the boxes BlockAll175/176/177/178 (radius 768 and
//     1280, no width) share the inner edges y = -1541/-1558 and +1538/+1538 only
//     when the width equals the radius, which closes the broom arena's ring.
//
// The solver never deepens an overlap instead of forbidding it: a cutscene, a
// checkpoint or a fall may leave Harry inside a volume, and he must be able to
// walk out. Tops are not floors, as with the triangle fences of maps 8/10/16.
#include "hpvr/hp1_gesture.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace hpvr::quest::block_volumes {
using Vec = std::array<float, 3>;
inline constexpr float kKeypointRadius = 10.0F;
inline constexpr float kKeypointHeight = 10.0F;
inline constexpr float kMaximumExtent = 100000.0F;

struct Shape {
    std::uint8_t type = 0;  // ECollideType: 0 aligned cylinder, 1 oriented cylinder, 2 box
    float radius = kKeypointRadius, width = kKeypointRadius, height = kKeypointHeight;
    bool blocks_players = true, movable = false;
    [[nodiscard]] bool box() const { return type == 2; }
};

namespace detail {
constexpr char Lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + ('a' - 'A')) : c; }
constexpr bool Same(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i)
        if (Lower(a[i]) != Lower(b[i])) return false;
    return true;
}
inline Vec Add(const Vec& a, const Vec& b) { return {a[0] + b[0], a[1] + b[1], a[2] + b[2]}; }
inline Vec Sub(const Vec& a, const Vec& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
inline Vec Scale(const Vec& a, float s) { return {a[0] * s, a[1] * s, a[2] * s}; }
inline float Dot(const Vec& a, const Vec& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
}  // namespace detail

constexpr bool IsBlockAll(std::string_view qualified_class) { return detail::Same(qualified_class, "Engine.BlockAll"); }
constexpr bool IsBlockPlayer(std::string_view qualified_class) { return detail::Same(qualified_class, "Engine.BlockPlayer"); }

inline Shape ReadShape(const wand::Hp1ActorVisual& a) {
    Shape shape;
    if (a.collision_radius_serialized) shape.radius = a.collision_radius;
    if (a.collision_height_serialized) shape.height = a.collision_height;
    float width = 0;
    bool blocks = true, collides = true, is_static = true;  // Keypoint: bStatic True
    for (const auto& p : a.serialized_properties) {
        if (detail::Same(p.name, "CollideType") && p.value.size() == 1) shape.type = p.value[0];
        else if (detail::Same(p.name, "CollisionWidth") && p.value.size() == 4) std::memcpy(&width, p.value.data(), 4);
        else if (!p.boolean_value_serialized) continue;
        else if (detail::Same(p.name, "bBlockPlayers")) blocks = p.boolean_value;
        else if (detail::Same(p.name, "bCollideActors")) collides = p.boolean_value;
        else if (detail::Same(p.name, "bStatic")) is_static = p.boolean_value;
    }
    // A width on a cylinder (Lev2_HogFront BlockAll2, Lev2_RemChase BlockAll14) is inert.
    shape.width = shape.box() && std::isfinite(width) && width > 0 ? width : shape.radius;
    shape.blocks_players = blocks && collides;
    shape.movable = !is_static;
    return shape;
}
inline bool ValidShape(const Shape& s) {
    const auto ok = [](float v) { return std::isfinite(v) && v > 0 && v < kMaximumExtent; };
    return ok(s.radius) && ok(s.width) && ok(s.height);
}

// Local axes of an Unreal rotator (pitch, yaw, roll), Unreal space.
inline std::array<Vec, 3> RotatorAxes(const std::array<std::int32_t, 3>& units) {
    constexpr float kUnit = 6.28318530717958647692F / 65536.0F;
    const float cp = std::cos(float(units[0]) * kUnit), sp = std::sin(float(units[0]) * kUnit);
    const float cy = std::cos(float(units[1]) * kUnit), sy = std::sin(float(units[1]) * kUnit);
    const float cr = std::cos(float(units[2]) * kUnit), sr = std::sin(float(units[2]) * kUnit);
    return {{{cp * cy, cp * sy, sp},
             {sr * sp * cy - cr * sy, sr * sp * sy + cr * cy, -sr * cp},
             {-(cr * sp * cy + sr * sy), cy * sr - cr * sp * sy, cr * cp}}};
}

// One blocker in scene metres (y up). `half` runs along axes[0..2]; a cylinder
// uses half[0] as its radius round axes[2].
struct Volume {
    std::int32_t actor = 0, carrier = 0;  // carrier: the mover whose AttachTag names it
    bool box = false, block_all = false;
    Vec center{}, half{};
    std::array<Vec, 3> axes{{{1, 0, 0}, {0, 0, 1}, {0, 1, 0}}};
    Vec authored_center{};                // before the carrier moved it
    std::array<Vec, 3> authored_axes{};
};
// Harry's collision cylinder.
struct Body {
    float radius = 0, half_height = 0;
};

namespace detail {
struct Contact {
    float depth = -std::numeric_limits<float>::infinity();  // > 0: overlap, metres
    Vec out{};                                              // horizontal way out (unit)
};
inline Vec Horizontal(const Vec& v) {
    const float l = std::hypot(v[0], v[2]);
    return l > 1.0e-6F ? Vec{v[0] / l, 0, v[2] / l} : Vec{};
}
// Signed distance of a planar offset to the box/disc footprint; n is outward.
inline float Footprint(const Volume& v, const Vec& d, Vec& n) {
    if (!v.box) {
        const float l = std::hypot(d[0], d[2]);
        n = l > 1.0e-5F ? Vec{d[0] / l, 0, d[2] / l} : Vec{1, 0, 0};
        return l - v.half[0];
    }
    const float x = Dot(d, v.axes[0]), y = Dot(d, v.axes[1]);
    const float qx = std::abs(x) - v.half[0], qy = std::abs(y) - v.half[1];
    const Vec ax = Scale(v.axes[0], x < 0 ? -1.0F : 1.0F), ay = Scale(v.axes[1], y < 0 ? -1.0F : 1.0F);
    if (qx > 0 && qy > 0) {
        const float l = std::hypot(qx, qy);
        n = Add(Scale(ax, qx / l), Scale(ay, qy / l));
        return l;
    }
    n = qx > qy ? ax : ay;
    return std::max(qx, qy);
}
inline Contact Touch(const Volume& v, const Body& body, const Vec& p) {
    Contact contact;
    const auto d = Sub(p, v.center);
    if (v.axes[2][1] > 0.9999F || v.axes[2][1] < -0.9999F) {
        if (std::abs(d[1]) >= v.half[2] + body.half_height) return contact;
        contact.depth = body.radius - Footprint(v, d, contact.out);
        return contact;
    }
    // Tilted (a banked or leaning guard): spheres along the body's axis.
    const float reach = std::max(0.0F, body.half_height - body.radius);
    constexpr int kSpheres = 5;
    for (int i = 0; i < kSpheres; ++i) {
        auto s = d;
        s[1] += reach * (2.0F * float(i) / float(kSpheres - 1) - 1.0F);
        const Vec l{Dot(s, v.axes[0]), Dot(s, v.axes[1]), Dot(s, v.axes[2])};
        float distance = 0;
        Vec n{};
        if (v.box) {
            Vec outside{};
            float inside = -std::numeric_limits<float>::infinity();
            unsigned face = 0;
            for (unsigned k = 0; k < 3; ++k) {
                const float q = std::abs(l[k]) - v.half[k];
                outside[k] = std::max(q, 0.0F) * (l[k] < 0 ? -1.0F : 1.0F);
                if (q > inside) { inside = q; face = k; }
            }
            const float length = std::sqrt(Dot(outside, outside));
            if (length > 1.0e-6F) {
                distance = length;
                for (unsigned k = 0; k < 3; ++k) n = Add(n, Scale(v.axes[k], outside[k] / length));
            } else {
                distance = inside;
                n = Scale(v.axes[face], l[face] < 0 ? -1.0F : 1.0F);
            }
        } else {
            const float radial = std::hypot(l[0], l[1]) - v.half[0], axial = std::abs(l[2]) - v.half[2];
            const float length = std::hypot(std::max(radial, 0.0F), std::max(axial, 0.0F));
            distance = length > 0 ? length : std::max(radial, axial);
            const float r = std::hypot(l[0], l[1]);
            n = radial >= axial && r > 1.0e-5F
                ? Add(Scale(v.axes[0], l[0] / r), Scale(v.axes[1], l[1] / r))
                : Scale(v.axes[2], l[2] < 0 ? -1.0F : 1.0F);
        }
        if (body.radius - distance > contact.depth) {
            contact.depth = body.radius - distance;
            contact.out = n;
        }
    }
    auto flat = Horizontal(contact.out);
    if (flat == Vec{}) flat = Horizontal(d);
    contact.out = flat;
    return contact;
}
}  // namespace detail

inline constexpr float kSlack = 0.002F;    // resting contact, metres
inline constexpr float kNoise = 0.00005F;  // float noise at map coordinates
// How deep the body at `p` overlaps `v` (0 when clear), metres.
inline float Depth(const Volume& v, const Body& body, const Vec& p) {
    return std::max(0.0F, detail::Touch(v, body, p).depth);
}
// First volume that `to` overlaps more than `from` does; -1 when none.
inline int Entered(std::span<const Volume> volumes, const Body& body, const Vec& from, const Vec& to) {
    for (std::size_t i = 0; i < volumes.size(); ++i) {
        const float after = Depth(volumes[i], body, to);
        if (after > kSlack && after > Depth(volumes[i], body, from) + kNoise) return static_cast<int>(i);
    }
    return -1;
}
// Slides a walking step along the volumes it would enter. The vertical part is
// untouched (a fall onto a top overlaps without the horizontal step being at
// fault); a corner that leaves no way out drops the horizontal step.
// Returns the actor of the last contact, 0 when the step was free.
inline std::int32_t Slide(std::span<const Volume> volumes, const Body& body, const Vec& from, Vec& step) {
    std::int32_t touched = 0;
    Vec base = from;
    base[1] += step[1];
    for (int i = 0; i < 4; ++i) {
        const auto to = detail::Add(from, step);
        const int hit = Entered(volumes, body, base, to);
        if (hit < 0) return touched;
        const auto& v = volumes[static_cast<std::size_t>(hit)];
        touched = v.actor;
        const auto contact = detail::Touch(v, body, to);
        const float push = contact.depth - Depth(v, body, base);
        if (contact.out == Vec{}) break;
        step[0] += contact.out[0] * push;
        step[2] += contact.out[2] * push;
    }
    if (Entered(volumes, body, base, detail::Add(from, step)) >= 0) step[0] = step[2] = 0;
    return touched;
}
// The same rule for a step another solver already moved (world collision): only
// shortens it, so it cannot push the body back into a wall. True when changed.
inline bool Limit(std::span<const Volume> volumes, const Body& body, const Vec& from, Vec& step) {
    Vec base = from;
    base[1] += step[1];
    if (Entered(volumes, body, base, detail::Add(from, step)) < 0) return false;
    for (const auto& kept : {Vec{step[0], step[1], 0}, Vec{0, step[1], step[2]}})
        if (Entered(volumes, body, base, detail::Add(from, kept)) < 0) { step = kept; return true; }
    step[0] = step[2] = 0;
    return true;
}
// Broom flight: full 3D, tops and undersides stop it too.
inline bool Blocks(std::span<const Volume> volumes, const Body& body, const Vec& from, const Vec& to) {
    return Entered(volumes, body, from, to) >= 0;
}
// Distance along the unit ray to the first BlockAll it enters, `limit` when none. HPBase.Target
// ends its lock-on trace on any bBlockActors actor and Engine.Projectile.Touch explodes on a
// BlockAll; Engine.BlockPlayer lets both through. A ray that starts inside is not stopped.
inline float RayDistance(std::span<const Volume> volumes, const Vec& origin, const Vec& direction, float limit) {
    for (const auto& v : volumes) {
        if (!v.block_all) continue;
        const auto d = detail::Sub(origin, v.center);
        Vec o{}, r{};
        for (unsigned k = 0; k < 3; ++k) { o[k] = detail::Dot(d, v.axes[k]); r[k] = detail::Dot(direction, v.axes[k]); }
        float in = -std::numeric_limits<float>::infinity(), out = std::numeric_limits<float>::infinity();
        for (unsigned k = v.box ? 0U : 2U; k < 3; ++k) {
            if (std::abs(r[k]) < 1.0e-7F) {
                if (std::abs(o[k]) >= v.half[k]) out = in;
                continue;
            }
            const float a = (-v.half[k] - o[k]) / r[k], b = (v.half[k] - o[k]) / r[k];
            in = std::max(in, std::min(a, b));
            out = std::min(out, std::max(a, b));
        }
        if (!v.box) {
            const float a = r[0] * r[0] + r[1] * r[1], b = o[0] * r[0] + o[1] * r[1];
            const float c = o[0] * o[0] + o[1] * o[1] - v.half[0] * v.half[0], root = b * b - a * c;
            if (a < 1.0e-9F ? c >= 0 : root <= 0) continue;
            if (a >= 1.0e-9F) {
                in = std::max(in, (-b - std::sqrt(root)) / a);
                out = std::min(out, (-b + std::sqrt(root)) / a);
            }
        }
        if (in < out && in > 0 && in < limit) limit = in;
    }
    return limit;
}
}  // namespace hpvr::quest::block_volumes
