#pragma once

// UE1 zone pain as authored in the owned Engine.Pawn/ZoneInfo scripts:
// - DamagePerSec != 0 implies bPainZone.
// - Entering a pain zone with the feet arms PainTimer after 0.01 s; it then
//   repeats every 1.0 s while Harry lives.
// - Each tick deals int(DamagePerSec * depth): feet 0.4, body +0.4, head +0.2.
// - The damage type is 'ZonePain' unless authored, which also destroys
//   FireCrabs (FireCrab.TakeDamage).

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace hpvr::quest::pain_zone {

struct Zone {
    std::int32_t damage_per_second = 0;
    bool pain = false;
    bool kill = false;
};
inline constexpr Zone Normalize(Zone zone) {
    if (zone.damage_per_second != 0) zone.pain = true;
    return zone;
}
struct Exposure {
    Zone feet{}, body{}, head{};
};
struct Timer {
    float pain_time = -1;  // Pawn.PainTime; <0 means disarmed
};
inline constexpr unsigned TickDamage(const Exposure& e) {
    if (!e.feet.pain || e.feet.damage_per_second <= 0) return 0;
    float depth = .4F;
    if (e.body.pain) depth += .4F;
    if (e.head.pain) depth += .2F;
    return static_cast<unsigned>(static_cast<float>(e.feet.damage_per_second) * depth);
}
// Returns damage to apply this frame (0 most frames).
inline unsigned Advance(Timer& timer, const Exposure& exposure, float seconds, bool alive) {
    if (!std::isfinite(seconds) || seconds < 0) return 0;
    if (!exposure.feet.pain) { timer.pain_time = -1; return 0; }
    if (timer.pain_time < 0) timer.pain_time = .01F;
    timer.pain_time -= std::min(seconds, .25F);
    if (timer.pain_time > 0) return 0;
    const unsigned damage = alive ? TickDamage(exposure) : 0;
    timer.pain_time = 1.0F;
    return damage;
}

}  // namespace hpvr::quest::pain_zone
