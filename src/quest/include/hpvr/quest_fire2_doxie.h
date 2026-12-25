#pragma once

// Hog2.Doxie1, from the owned class script and defaults (scene metres, +Y up):
// - startstate -> patrol (bMoveAround). Without patrol data it hovers in place
//   ('hover') and ignores Harry (bAttackOnSight defaults false).
// - Trigger() (authored Tag, e.g. Mover7 Event DoxF) -> PreMovePrep: optional
//   nAttackDelay, 'hover_to_fly', then MoveToScowl.
// - MoveToScowl chases Harry at AirSpeed; under 128 UU -> SwoopAttacking,
//   which locks Harry's position, plays 'hover_to_fly' and dives there.
//   A bump in either state deals int(nDoxieDamage) and goes to Backoff.
// - Backoff flies home, then MoveToScowl again.
// - Flipendo in patrol/prep/chase/swoop: strength-1 -> KnockBack
//   (velocity reversed, +160 UU/s up, 'hover_to_spin', 1 s 'spin'),
//   home = current location, then KillDoxie when strength <= 0 (startstrength
//   1, so one hit) or Backoff otherwise. KillDoxie flies at the camera for
//   0.25 s and is destroyed.
// KnockBack cue timing/picks: after 'hover_to_spin' finishes, a
//   defeated doxie plays doxy_defeated, a hurt one Rand(3) 1/2/else ->
//   doxy_ouch1/ouch2/ouch3 (SLOT_Talk, bNoOverride: the doxy_stunned1-3 cue
//   that follows in the same slot is suppressed while the ouch plays).

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>

namespace hpvr::quest::doxie {

using Vec3 = std::array<float, 3>;
inline constexpr float kMetersPerUnit = .02F;
inline constexpr float kSwoopDistance = 128 * kMetersPerUnit;
inline constexpr float kKnockLift = 160 * kMetersPerUnit;
inline constexpr float kKillFlySeconds = .25F;
inline constexpr float kDefaultAirSpeed = 200 * kMetersPerUnit;
inline constexpr float kCollisionRadius = 17 * kMetersPerUnit;  // Pawn default
inline constexpr float kArrive = 4 * kMetersPerUnit;

enum class Phase : std::uint8_t { hover, prep, chase, swoop_windup, swoop, backoff, knockback, dying, gone };
struct Config {
    float air_speed = kDefaultAirSpeed;
    float attack_delay = 0;
    float start_strength = 1;
    unsigned damage = 5;  // int(nDoxieDamage); Fire2 instances use 2 and 2.5
    float hover_to_fly = .5F, hover_to_spin = .5F;  // owned clip durations
};
struct Doxie {
    Phase phase = Phase::hover;
    Vec3 position{}, home{}, target{}, velocity{};
    float strength = 1, elapsed = 0;
    std::uint32_t noise = 0;  // ouch pick; transient (not in the FIRE2 bank)
};
struct Player {
    Vec3 centre{}, camera{};
    float radius = .35F, half_height = .9F;
};
struct Step {
    unsigned damage = 0;
    const char* clip = "hover";
    const char* sound = nullptr;
    bool loop = true, targetable = true, visible = true, completed = false;
};

inline Doxie Make(const Vec3& position, const Config& c) {
    Doxie d;
    d.position = d.home = position;
    d.strength = c.start_strength > 0 ? c.start_strength : 1;
    return d;
}
inline bool Targetable(const Doxie& d) {
    return d.phase == Phase::hover || d.phase == Phase::prep || d.phase == Phase::chase ||
        d.phase == Phase::swoop_windup || d.phase == Phase::swoop;
}
inline bool Trigger(Doxie& d) {
    if (d.phase == Phase::knockback || d.phase == Phase::dying || d.phase == Phase::gone) return false;
    d.phase = Phase::prep;
    d.elapsed = 0;
    return true;
}
inline bool Flipendo(Doxie& d) {
    if (!Targetable(d)) return false;
    d.strength -= 1;
    d.velocity = {-d.velocity[0], -d.velocity[1] + kKnockLift, -d.velocity[2]};
    d.phase = Phase::knockback;
    d.elapsed = 0;
    return true;
}
namespace detail {
inline float Length(const Vec3& v) { return std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); }
inline Vec3 Sub(const Vec3& a, const Vec3& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
// Moves toward goal; returns true on arrival. Velocity is kept for KnockBack.
inline bool MoveTo(Doxie& d, const Vec3& goal, float speed, float dt) {
    const auto delta = Sub(goal, d.position);
    const float len = Length(delta);
    if (len <= kArrive) { d.velocity = {}; return true; }
    const float step = std::min(len, speed * dt);
    for (int i = 0; i < 3; ++i) {
        d.velocity[i] = delta[i] / len * speed;
        d.position[i] += delta[i] / len * step;
    }
    return step >= len - 1e-5F;
}
inline bool Bumps(const Doxie& d, const Player& p) {
    const float dx = d.position[0] - p.centre[0], dz = d.position[2] - p.centre[2];
    return std::hypot(dx, dz) < kCollisionRadius + p.radius && std::abs(d.position[1] - p.centre[1]) < kCollisionRadius + p.half_height;
}
}  // namespace detail

// bCollideWorld: `blocked` tests a segment against the level; a refused
// move slides along the free axes. Null keeps the open-air flight of the tests.
using Blocked = std::function<bool(const Vec3&, const Vec3&)>;
namespace detail {
inline void Sweep(Doxie& d, const Vec3& before, const Blocked& blocked) {
    const auto move = Sub(d.position, before);
    if (!blocked || Length(move) < 1e-5F) return;
    const auto open = [&](const Vec3& from, const Vec3& step) {
        const float l = Length(step);
        if (l < 1e-5F) return true;
        Vec3 to = from;
        for (int i = 0; i < 3; ++i) to[i] += step[i] * (l + kCollisionRadius) / l;
        return !blocked(from, to);
    };
    if (open(before, move)) return;
    d.position = before;
    for (int i = 0; i < 3; ++i) {
        Vec3 slide{};
        slide[i] = move[i];
        if (open(d.position, slide)) d.position[i] += move[i];
    }
}
}  // namespace detail

inline Step Advance(Doxie& d, const Config& c, float seconds, const Player& player, bool cutscene, const Blocked& blocked = nullptr) {
    Step s;
    if (d.phase == Phase::gone) { s.visible = false; s.targetable = false; return s; }
    if (!std::isfinite(seconds) || seconds <= 0) { s.targetable = Targetable(d); return s; }
    const float dt = std::min(seconds, .05F);
    const Vec3 before = d.position;
    const Phase flew = d.phase;
    const float speed = std::isfinite(c.air_speed) && c.air_speed > 0 ? c.air_speed : kDefaultAirSpeed;
    d.elapsed += dt;
    switch (d.phase) {
    case Phase::hover: break;
    case Phase::prep:
        if (d.elapsed < c.attack_delay) break;
        s.clip = "hover_to_fly"; s.loop = false;
        if (d.elapsed >= c.attack_delay + c.hover_to_fly) { d.phase = Phase::chase; d.elapsed = 0; }
        break;
    case Phase::chase:
        s.clip = "fly";
        if (cutscene) break;
        (void)detail::MoveTo(d, player.centre, speed, dt);
        if (detail::Bumps(d, player)) { s.damage = c.damage; d.phase = Phase::backoff; d.elapsed = 0; break; }
        if (detail::Length(detail::Sub(player.centre, d.position)) < kSwoopDistance) {
            d.phase = Phase::swoop_windup; d.target = player.centre; d.elapsed = 0;
        }
        break;
    case Phase::swoop_windup:
        s.clip = "hover_to_fly"; s.loop = false;
        if (d.elapsed >= c.hover_to_fly) { d.phase = Phase::swoop; d.elapsed = 0; }
        break;
    case Phase::swoop:
        s.clip = "fly";
        if (!cutscene && detail::Bumps(d, player)) { s.damage = c.damage; d.phase = Phase::backoff; d.elapsed = 0; break; }
        if (detail::MoveTo(d, d.target, speed, dt)) { s.sound = "doxy_attack3"; d.phase = Phase::backoff; d.elapsed = 0; }
        break;
    case Phase::backoff:
        if (detail::MoveTo(d, d.home, speed, dt)) { d.phase = Phase::chase; d.elapsed = 0; }
        break;
    case Phase::knockback: {
        s.clip = d.elapsed < c.hover_to_spin ? "hover_to_spin" : "spin";
        s.loop = d.elapsed >= c.hover_to_spin;
        // The cue follows FinishAnim('hover_to_spin').
        if (d.elapsed >= c.hover_to_spin && d.elapsed - dt < c.hover_to_spin) {
            static constexpr const char* kOuch[3] = {"doxy_ouch3", "doxy_ouch1", "doxy_ouch2"};
            s.sound = d.strength <= 0 ? "doxy_defeated" : kOuch[(d.noise++ * 2654435761U >> 16) % 3];
        }
        const float decay = std::max(0.F, 1 - 2 * dt);  // PHYS_Flying air friction
        for (int i = 0; i < 3; ++i) { d.position[i] += d.velocity[i] * dt; d.velocity[i] *= decay; }
        if (d.elapsed >= c.hover_to_spin + 1.0F) {
            d.home = d.position; d.velocity = {}; d.elapsed = 0;
            if (d.strength <= 0) { d.phase = Phase::dying; d.target = player.camera; s.sound = "doxy_run_away"; }
            else d.phase = Phase::backoff;
        }
        break;
    }
    case Phase::dying: {
        s.clip = "fly";
        const float remaining = std::max(dt, kKillFlySeconds - (d.elapsed - dt));
        const float t = std::min(1.F, dt / remaining);
        for (int i = 0; i < 3; ++i) d.position[i] += (player.camera[i] - d.position[i]) * t;
        if (d.elapsed >= kKillFlySeconds) { d.phase = Phase::gone; s.visible = false; s.completed = true; }
        break;
    }
    case Phase::gone: break;
    }
    if (flew == Phase::knockback || flew == Phase::chase || flew == Phase::swoop || flew == Phase::backoff) {
        detail::Sweep(d, before, blocked);
        // MoveTo times out where a wall holds it.
        if (flew == d.phase && (flew == Phase::swoop || flew == Phase::backoff) && d.elapsed > 6) {
            d.phase = flew == Phase::swoop ? Phase::backoff : Phase::chase;
            d.elapsed = 0;
        }
    }
    s.targetable = Targetable(d);
    return s;
}

}  // namespace hpvr::quest::doxie
