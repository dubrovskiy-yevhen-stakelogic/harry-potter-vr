#pragma once

// Hub2.SpikyBush, from the owned class script and defaults:
// - auto state ReadyAndWaiting loops: Sleep(Rand(2)); playAnim('idle');
//   FinishAnim; then, outside cutscenes, ShootSpikes when Harry is closer
//   than 200 UU. A proximity volley never wilts the bush.
// - ShootSpikes spawns 8 SpikeyPlantSpike at Location + (0,0,DrawScale*3),
//   yaw i*65536/8, pitched toward Harry's head (Location.z+CollisionHeight/2).
//   Spike: Velocity (300,0,0) rotated by that direction, PHYS_Falling,
//   Lift 400, 1 damage on touching Harry (not in a cutscene), dies on land.
// - TakeSpellEffect (any spell; targeting uses eVulnerableToSpell=2, Incendio)
//   or a BaseHarry bump: ShootSpikes, then KillMaimDestroy -> SpikyBushNoThorns
//   plays 'wither', the wilt sound after 1 s, and drops collision at AnimEnd.

#include "hpvr/quest_creature_projectile.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace hpvr::quest::spiky_bush {

using creature_projectile::kMetersPerUnit;
using creature_projectile::Projectile;
using creature_projectile::Vec3;

inline constexpr float kProximityMeters = 200 * kMetersPerUnit;
inline constexpr unsigned kSpikesPerVolley = 8;
inline constexpr unsigned kSpikeDamage = 1;
inline constexpr float kSpikeSpeed = 300 * kMetersPerUnit;
inline constexpr float kSpikeLift = 400 * kMetersPerUnit;
inline constexpr float kDefaultDrawScale = 2.4F;
inline constexpr float kDefaultCollisionRadius = 48 * kMetersPerUnit;
inline constexpr float kWiltSoundDelay = 1.0F;
inline constexpr float kTau = 6.283185307179586F;

enum class Phase : std::uint8_t { sleeping, idle, withering, withered };
struct Config {
    float idle_seconds = 1;    // owned 'idle' clip duration
    float wither_seconds = 1;  // owned 'wither' clip duration
};
struct Bush {
    Phase phase = Phase::sleeping;
    float elapsed = 0, sleep = 0;
    std::uint32_t seed = 1;  // deterministic stand-in for Rand(2); saved
    bool wilt_sound_sent = false;
};
struct Step {
    bool volley = false, wilt_sound = false;
    const char* clip = "idle";
    float clip_time = 0;
    bool loop = false, blocking = true, targetable = true;
};

inline float NextSleep(Bush& b) {
    b.seed = b.seed * 1103515245U + 12345U;
    return float((b.seed >> 16) & 1U);
}
inline Bush Make(std::uint32_t seed) {
    Bush b;
    b.seed = seed ? seed : 1;
    b.sleep = NextSleep(b);
    return b;
}
inline bool Alive(const Bush& b) { return b.phase == Phase::sleeping || b.phase == Phase::idle; }
inline Step Presentation(const Bush& b) {
    Step s;
    s.clip_time = b.elapsed;
    if (b.phase == Phase::sleeping) s.clip_time = 0;
    if (!Alive(b)) {
        s.clip = "wither";
        s.targetable = false;
        s.blocking = b.phase == Phase::withering;
    }
    return s;
}
// Spell hit or bump. Returns true when this call fired the final volley.
inline bool Destroy(Bush& b) {
    if (!Alive(b)) return false;
    b.phase = Phase::withering;
    b.elapsed = 0;
    b.wilt_sound_sent = false;
    return true;
}
inline Step Advance(Bush& b, const Config& c, float seconds, float player_distance, bool cutscene) {
    if (!std::isfinite(seconds) || seconds <= 0) return Presentation(b);
    const float dt = std::min(seconds, .25F);
    Step out;
    b.elapsed += dt;
    switch (b.phase) {
    case Phase::sleeping:
        if (b.elapsed >= b.sleep) { b.phase = Phase::idle; b.elapsed = 0; }
        break;
    case Phase::idle:
        if (b.elapsed >= std::max(.05F, c.idle_seconds)) {
            out.volley = !cutscene && std::isfinite(player_distance) && player_distance < kProximityMeters;
            b.phase = Phase::sleeping;
            b.elapsed = 0;
            b.sleep = NextSleep(b);
        }
        break;
    case Phase::withering:
        if (!b.wilt_sound_sent && b.elapsed >= kWiltSoundDelay) { b.wilt_sound_sent = true; out.wilt_sound = true; }
        if (b.elapsed >= std::max(kWiltSoundDelay, c.wither_seconds)) {
            if (!b.wilt_sound_sent) { b.wilt_sound_sent = true; out.wilt_sound = true; }
            b.phase = Phase::withered;
        }
        break;
    case Phase::withered: break;
    }
    const auto p = Presentation(b);
    out.clip = p.clip;
    out.clip_time = p.clip_time;
    out.blocking = p.blocking;
    out.targetable = p.targetable;
    return out;
}

// Builds the 8-spike volley in scene metres (+Y up). `bush` is the actor
// origin; `head` is Harry's head point. Yaw 0 maps to scene +Z.
inline std::array<Projectile, kSpikesPerVolley> Volley(const Vec3& bush, float draw_scale, const Vec3& head) {
    std::array<Projectile, kSpikesPerVolley> out{};
    const Vec3 start{bush[0], bush[1] + draw_scale * 3 * kMetersPerUnit, bush[2]};
    const float dx = head[0] - bush[0], dy = head[1] - bush[1], dz = head[2] - bush[2];
    const float pitch = std::atan2(dy, std::hypot(dx, dz));
    for (unsigned i = 0; i < kSpikesPerVolley; ++i) {
        const float yaw = kTau * float(i) / float(kSpikesPerVolley);
        auto& p = out[i];
        p.position = start;
        p.velocity = {std::sin(yaw) * std::cos(pitch) * kSpikeSpeed, std::sin(pitch) * kSpikeSpeed,
                      std::cos(yaw) * std::cos(pitch) * kSpikeSpeed};
        p.lift = kSpikeLift;
        p.damage = kSpikeDamage;
        p.remaining = 10;
    }
    return out;
}

}  // namespace hpvr::quest::spiky_bush
