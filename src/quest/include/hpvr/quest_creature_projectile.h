#pragma once

// Ballistic projectiles thrown by map-11 creatures (SpikyBush spikes and
// FireCrab fire blasts). Scene metres, +Y up. Values come from the owned
// class defaults: 1 UU = 0.02 m, UE1 default zone gravity 950 UU/s^2.

#include <algorithm>
#include <array>
#include <cmath>

namespace hpvr::quest::creature_projectile {

using Vec3 = std::array<float, 3>;
inline constexpr float kMetersPerUnit = .02F;
inline constexpr float kZoneGravity = 950 * kMetersPerUnit;

struct Projectile {
    Vec3 position{}, velocity{};
    float gravity = kZoneGravity;  // downward acceleration (PHYS_Falling)
    float lift = 0;                // SpikeyPlantSpike.Lift, upward
    float terminal_speed = -1;     // spellFire drags toward 100 UU/s; <0 disables
    float drag_rate = 10;          // s2 = tv + (s1-tv)/(1+rate*dt)
    float remaining = 10;          // baseSpell LifeSpan
    float radius = 1 * kMetersPerUnit;
    unsigned damage = 0;
    bool fire = false;  // FireCrab spellFire (drawn as a Crabfire glow); false = SpikeyPlantSpike
    std::uint32_t visual_id = 0;   // stable id for gameplay_visuals (0 = untracked)
};
// Harry's capsule in scene metres: vertical cylinder around centre.
struct Capsule {
    Vec3 centre{};
    float radius = .35F, half_height = .9F;
};
enum class Outcome { flying, hit_player, hit_world, expired };

inline bool Finite(const Vec3& v) { return std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]); }
inline bool Touches(const Vec3& p, float radius, const Capsule& c) {
    const float dx = p[0] - c.centre[0], dz = p[2] - c.centre[2];
    return std::hypot(dx, dz) < c.radius + radius && std::abs(p[1] - c.centre[1]) < c.half_height + radius;
}
// blocked(from,to) reports whether world geometry stops the segment.
// `harmless` mirrors the retail cutscene gate: the spike keeps flying.
template <class Blocked>
Outcome Step(Projectile& p, float seconds, const Capsule& player, Blocked&& blocked, bool harmless) {
    if (!std::isfinite(seconds) || seconds <= 0) return Outcome::flying;
    const float dt = std::min(seconds, .05F);
    p.remaining -= dt;
    if (p.remaining <= 0 || !Finite(p.position) || !Finite(p.velocity)) return Outcome::expired;
    if (p.terminal_speed >= 0) {
        const float s1 = std::sqrt(p.velocity[0] * p.velocity[0] + p.velocity[1] * p.velocity[1] + p.velocity[2] * p.velocity[2]);
        if (s1 > .0001F) {
            const float s2 = p.terminal_speed + (s1 - p.terminal_speed) / (1 + p.drag_rate * dt);
            for (auto& v : p.velocity) v *= s2 / s1;
        }
    }
    p.velocity[1] += (p.lift - p.gravity) * dt;
    const Vec3 from = p.position;
    const Vec3 to{from[0] + p.velocity[0] * dt, from[1] + p.velocity[1] * dt, from[2] + p.velocity[2] * dt};
    // Sample the segment so fast blasts (2000 UU/s) cannot tunnel through Harry.
    for (int i = 1; i <= 4; ++i) {
        const float t = float(i) / 4;
        const Vec3 q{from[0] + (to[0] - from[0]) * t, from[1] + (to[1] - from[1]) * t, from[2] + (to[2] - from[2]) * t};
        if (!harmless && Touches(q, p.radius, player)) { p.position = q; return Outcome::hit_player; }
    }
    if (blocked(from, to)) return Outcome::hit_world;
    p.position = to;
    return Outcome::flying;
}

}  // namespace hpvr::quest::creature_projectile
