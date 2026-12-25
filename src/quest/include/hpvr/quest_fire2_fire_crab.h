#pragma once

// Hog2.FireCrab, from the owned class script and defaults (scene metres, +Y up):
// - Spawns a baseWand with spellFire (Speed 2000 UU/s, dragged toward
//   100 UU/s, Acceleration -250 UU/s^2, 5 damage to Harry).
// - Before its first attack the crab idles ('breath'); the global Tick tests
//   every TimeUntilNextFire (first FRand s, then 2 s) for Harry inside
//   fAttackRange (400 UU) and visible -> attackHarry.
// - attackHarry: SeeHarry sound, 0.05 s turn -> throwing: NumShots 3+Rand(2)
//   one time in four, else 1. Each shot: 'attack' clip, blast sound + cast
//   (yaw toward Harry, pitch 12 deg), 'throwobject2' clip.
// - PatrolForHarry wanders at 60 UU/s with a random yaw velocity, turns back
//   outside WanderDistance (50 UU) and attacks again every 4-7 s while seen.
// - Flipendo: iNumSpellHitsToFlip by eCrabSize (medium = 2). A non-flipping
//   hit plays attack/throwobject2 twice (stateHitBySpell). A flipping hit runs
//   DoFlip: 'flipover', dazed sound, fTimeSpentOnBack 5 s 'idleonback',
//   'flipback'. Hits while flipped add 400 UU/s slide away from Harry
//   (decaying 250 UU/s^2) and restart DoFlip.
// - TakeDamage with 'ZonePain' destroys it.
// retail fidelity:
// - attackHarry/throwing TurnTo(Location + Location - Harry): the crab faces
//   AWAY from Harry and fires out of its back (rotated 180 for the cast only);
//   afterwards it turns back to its wander direction (vMoveDir).
// - Sounds are Rand-picked: Hit_01/02 on every Flipendo (TakeSpellEffect),
//   Blast_07/08/09 per shot, Dazed_01/02 after flipover, and in PatrolForHarry
//   every 0.5 s tether check Rand(12) 0..4 plays Idle_02..06.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>

namespace hpvr::quest::fire_crab {

using Vec3 = std::array<float, 3>;
inline constexpr float kMetersPerUnit = .02F;
inline constexpr float kAttackRange = 400 * kMetersPerUnit;
inline constexpr float kWanderSpeed = 60 * kMetersPerUnit;
inline constexpr float kWanderDistance = 50 * kMetersPerUnit;
inline constexpr float kBlastSpeed = 2000 * kMetersPerUnit;
inline constexpr float kBlastTerminal = 100 * kMetersPerUnit;
inline constexpr float kBlastAcceleration = 250 * kMetersPerUnit;
inline constexpr unsigned kBlastDamage = 5;
inline constexpr float kBlastPitch = 12.F * 6.283185307179586F / 360.F;
inline constexpr float kSlideImpulse = 400 * kMetersPerUnit;
inline constexpr float kSlideDecay = 250 * kMetersPerUnit;
inline constexpr float kMaxRotationVelocity = 500.F * 6.283185307179586F / 65536.F;  // per tick unit -> rad

enum class Phase : std::uint8_t { idle, wander, turn, attack, throwing, hit, flip, destroyed };
struct Config {
    unsigned hits_to_flip = 2;   // eCrabSize medium
    float delay_between_attacks = 1.5F;
    float time_on_back = 5;
    float attack = .5F, throw_object = .5F, flip_over = .5F, flip_back = .5F;  // owned clips
};
struct Crab {
    Phase phase = Phase::idle;
    Vec3 position{}, origin{}, slide_direction{};
    float yaw = 0, yaw_velocity = 0, elapsed = 0, next_fire = 0, slide_speed = 0, tether_timer = 0;
    unsigned hits_left = 2, shots_left = 0;
    std::uint32_t seed = 1;
    bool shot_fired = false, outside_tether = false, attacked_once = false;
    // Transient (not in the FIRE2 bank): wander yaw kept across an attack,
    // and the TakeSpellEffect hit cue waiting for the next Advance.
    float move_yaw = 0;
    bool hit_pending = false;
    std::uint32_t noise = 0;  // cue picks; kept apart from `seed` so gameplay draws are unchanged
};
struct Blast {
    Vec3 position{}, velocity{};
};
// Owned HPSounds.firecrab_sfx cue sets (Rand-picked in retail).
inline constexpr std::array<const char*, 2> kHitSounds{"Fire_Crab_Hit_01", "Fire_Crab_Hit_02"};
inline constexpr std::array<const char*, 3> kBlastSounds{"Fire_Crab_Blast_07", "Fire_Crab_Blast_08", "Fire_Crab_Blast_09"};
inline constexpr std::array<const char*, 2> kDazedSounds{"Fire_Crab_Dazed_01", "Fire_Crab_Dazed_02"};
inline constexpr std::array<const char*, 5> kIdleSounds{
    "Fire_Crab_Idle_02", "Fire_Crab_Idle_03", "Fire_Crab_Idle_04", "Fire_Crab_Idle_05", "Fire_Crab_Idle_06"};
struct Step {
    const char* clip = "breath";
    const char* sound = nullptr;
    const char* hit_sound = nullptr;  // TakeSpellEffect cue (SLOT_None, plays over the state cue)
    float clip_time = 0;
    bool loop = true, targetable = true, visible = true;
    std::optional<Blast> blast;
};

inline float Random(Crab& c) {
    c.seed = c.seed * 1103515245U + 12345U;
    return float((c.seed >> 8) & 0xffffU) / 65536.F;
}
// Rand-style cue pick from its own counter.
template <std::size_t N>
inline const char* PickSound(Crab& c, const std::array<const char*, N>& cues) {
    const std::uint32_t n = (c.noise++ + c.seed) * 2654435761U;
    return cues[(n >> 16) % N];
}
inline Crab Make(const Vec3& position, float yaw, const Config& config, std::uint32_t seed) {
    Crab c;
    c.position = c.origin = position;
    c.yaw = yaw;
    c.seed = seed ? seed : 1;
    c.hits_left = std::max(1U, config.hits_to_flip);
    c.next_fire = Random(c);
    c.move_yaw = yaw;
    return c;
}
inline bool Alive(const Crab& c) { return c.phase != Phase::destroyed; }
inline void ZonePain(Crab& c) { c.phase = Phase::destroyed; c.elapsed = 0; }
inline float AttackCooldown(const Config& config) { return config.delay_between_attacks + 1; }
// Flipendo from a caster at `from`. Returns true when handled.
inline bool Flipendo(Crab& c, const Config& config, const Vec3& from) {
    if (!Alive(c)) return false;
    c.hit_pending = true;  // TakeSpellEffect: Hit_01/02 on every Flipendo
    if (c.phase == Phase::flip) {
        Vec3 away{c.position[0] - from[0], 0, c.position[2] - from[2]};
        const float len = std::hypot(away[0], away[2]);
        if (len > 1e-4F) { away[0] /= len; away[2] /= len; }
        Vec3 sum{c.slide_direction[0] + away[0], 0, c.slide_direction[2] + away[2]};
        const float sl = std::hypot(sum[0], sum[2]);
        c.slide_direction = sl > 1e-4F ? Vec3{sum[0] / sl, 0, sum[2] / sl} : away;
        c.slide_speed += kSlideImpulse;
        c.elapsed = 0;  // GotoState('DoFlip') restarts the flip
        return true;
    }
    if (c.hits_left <= 1) {
        c.hits_left = std::max(1U, config.hits_to_flip);
        c.phase = Phase::flip;
    } else {
        --c.hits_left;
        c.phase = Phase::hit;
    }
    c.elapsed = 0;
    return true;
}
inline Blast MakeBlast(const Crab& c, const Vec3& target) {
    const float yaw = std::atan2(target[0] - c.position[0], target[2] - c.position[2]);
    Blast b;
    b.position = {c.position[0], c.position[1] + 20 * kMetersPerUnit, c.position[2]};
    b.velocity = {std::sin(yaw) * std::cos(kBlastPitch) * kBlastSpeed, std::sin(kBlastPitch) * kBlastSpeed,
                  std::cos(yaw) * std::cos(kBlastPitch) * kBlastSpeed};
    return b;
}

// walk(from,to) returns the supported destination or nullopt when blocked.
template <class Walk>
Step Advance(Crab& c, const Config& config, float seconds, const Vec3& player, bool player_sees, bool cutscene, Walk&& walk) {
    Step s;
    if (!Alive(c)) { s.visible = false; s.targetable = false; return s; }
    if (!std::isfinite(seconds) || seconds <= 0) return s;
    const float dt = std::min(seconds, .05F);
    c.elapsed += dt;
    s.clip_time = c.elapsed;
    const float dx = player[0] - c.position[0], dz = player[2] - c.position[2];
    const float distance = std::hypot(dx, dz);
    const auto begin_attack = [&]() {
        if (c.phase == Phase::wander || c.phase == Phase::idle) c.move_yaw = c.yaw;  // vMoveDir survives the attack
        c.phase = Phase::attack; c.elapsed = 0; s.sound = "Fire_Crab_SeeHarry"; c.attacked_once = true; };
    // TurnTo(Location + Location - Harry): face away, the shot leaves the crab's back.
    const float away_yaw = std::atan2(-dx, -dz);
    if (c.hit_pending) { c.hit_pending = false; s.hit_sound = PickSound(c, kHitSounds); }
    switch (c.phase) {
    case Phase::idle:
        c.next_fire -= dt;
        if (c.next_fire < 0) {
            if (!cutscene && distance < kAttackRange && player_sees) { c.next_fire = AttackCooldown(config); begin_attack(); }
            else c.next_fire = 2;
        }
        break;
    case Phase::wander: {
        s.clip = "walk";
        c.yaw_velocity = std::clamp(c.yaw_velocity + dt * 1000.F * (Random(c) * 1.98F - 1) * 6.283185307179586F / 65536.F,
                                    -kMaxRotationVelocity, kMaxRotationVelocity);
        // Retail adds fRotVel once per tick; normalise to a 30 Hz tick so
        // the wander does not depend on the headset refresh rate.
        c.yaw += c.yaw_velocity * dt * 30;
        const Vec3 to{c.position[0] + std::sin(c.yaw) * kWanderSpeed * dt, c.position[1], c.position[2] + std::cos(c.yaw) * kWanderSpeed * dt};
        if (const auto moved = walk(c.position, to)) c.position = *moved;
        else { c.yaw += 3.14159265F + (Random(c) * 2 - 1) * .2F * 3.14159265F; c.yaw_velocity = 0; c.phase = Phase::turn; c.elapsed = 0; break; }
        c.tether_timer += dt;
        if (c.tether_timer > .5F) {
            c.tether_timer = 0;
            // PatrolForHarry tether check: Rand(12) 0..4 -> Fire_Crab_Idle_02..06.
            {const std::uint32_t n = (c.noise++ + c.seed) * 2654435761U;
             if ((n >> 16) % 12 < kIdleSounds.size()) s.sound = kIdleSounds[(n >> 16) % 12];}
            const float ox = c.origin[0] - c.position[0], oz = c.origin[2] - c.position[2];
            if (std::hypot(ox, oz) > kWanderDistance) {
                if (!c.outside_tether) { c.outside_tether = true; c.yaw = std::atan2(ox, oz); c.yaw_velocity = 0; c.phase = Phase::turn; c.elapsed = 0; break; }
            } else c.outside_tether = false;
        }
        c.next_fire -= dt;
        if (c.next_fire < 0) {
            if (!cutscene && player_sees) { c.next_fire = 4 + Random(c) * 3; begin_attack(); }
            else c.next_fire = 2 + Random(c) * 2;
        }
        break;
    }
    case Phase::turn:
        if (c.elapsed >= .5F) { c.phase = Phase::wander; c.elapsed = 0; }
        break;
    case Phase::attack:
        c.yaw = away_yaw;
        if (c.elapsed >= .05F) {
            c.phase = Phase::throwing; c.elapsed = 0; c.shot_fired = false;
            c.shots_left = Random(c) < .25F ? 3 + (Random(c) < .5F ? 0U : 1U) : 1U;
        }
        break;
    case Phase::throwing:
        c.yaw = away_yaw;
        s.clip = c.elapsed < config.attack ? "attack" : "throwobject2";
        s.loop = false;
        s.clip_time = c.elapsed < config.attack ? c.elapsed : c.elapsed - config.attack;
        if (!c.shot_fired && c.elapsed >= config.attack) {
            c.shot_fired = true;
            if (!cutscene) s.blast = MakeBlast(c, player);
            s.sound = PickSound(c, kBlastSounds);
        }
        if (c.elapsed >= config.attack + config.throw_object) {
            c.elapsed = 0; c.shot_fired = false;
            if (c.shots_left > 1) --c.shots_left;
            else { c.shots_left = 0; c.phase = Phase::wander; c.yaw = c.move_yaw; }  // TurnTo(Location + vMoveDir)
        }
        break;
    case Phase::hit: {
        const float cycle = config.attack + config.throw_object;
        const float t = std::fmod(c.elapsed, std::max(.01F, cycle));
        s.clip = t < config.attack ? "attack" : "throwobject2";
        s.loop = false;
        s.clip_time = t < config.attack ? t : t - config.attack;
        if (c.elapsed >= 2 * cycle) { c.next_fire = AttackCooldown(config); c.phase = Phase::wander; c.elapsed = 0; }
        break;
    }
    case Phase::flip: {
        if (c.slide_speed > 0) {
            const Vec3 to{c.position[0] + c.slide_direction[0] * c.slide_speed * dt, c.position[1],
                          c.position[2] + c.slide_direction[2] * c.slide_speed * dt};
            if (const auto moved = walk(c.position, to)) c.position = *moved;
            c.slide_speed = std::max(0.F, c.slide_speed - kSlideDecay * dt);
        }
        const float back_end = config.flip_over + config.time_on_back;
        if (c.elapsed < config.flip_over) { s.clip = "flipover"; s.loop = false; }
        else if (c.elapsed < back_end) {
            s.clip = "idleonback"; s.clip_time = c.elapsed - config.flip_over;
            if (c.elapsed - dt < config.flip_over) s.sound = PickSound(c, kDazedSounds);
        } else { s.clip = "flipback"; s.loop = false; s.clip_time = c.elapsed - back_end; }
        if (c.elapsed >= back_end + config.flip_back) { c.next_fire = AttackCooldown(config); c.phase = Phase::wander; c.elapsed = 0; }
        break;
    }
    case Phase::destroyed: break;
    }
    return s;
}

}  // namespace hpvr::quest::fire_crab
