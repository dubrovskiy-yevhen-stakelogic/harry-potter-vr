#pragma once

// Tut1.tut1Peeves outside the ambush (Lev_Tut1). Scene metres, Y up.
//   waitforTrigger --Trigger24--> patrol  HPath_A1 .. A3 -> baseStation1, 130 uu/s, PeevesTrail
//   waitforTrigger2 at baseStation1: loops 'look' facing Harry until Trigger25 (attackCamera)
//   taunt  flies to basestation2 at 200 uu/s, then 5.5 s 'scheming' + 'seeharry' with a line, forever
//   obspatrol  Trigger26: HPath_B1 and back to basestation2, 120 uu/s, PeevesTrail; then waitforTrigger2,
//              which no trigger ends (all three are bTriggerOnceOnly).

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

namespace hpvr::quest::tut1_peeves {

using Vec3 = std::array<float, 3>;
inline constexpr float kUnit = 0.02F;
inline constexpr float kPatrolSpeed = 130 * kUnit, kTauntSpeed = 200 * kUnit, kLapSpeed = 120 * kUnit;
inline constexpr float kSchemingSeconds = 5.5F;
// Trigger24/25/26 cylinders: radius of the instance, class height 40, plus Harry's radius.
inline constexpr float kPatrolTriggerRadius = 300 * kUnit, kLapTriggerRadius = 100 * kUnit;
// 'taunt' speaks 111Peeves3, 2, 4, 5 in turn; the patrols EmotivePeeves19..22.
inline constexpr std::array<const char*, 4> kTauntLines{"111Peeves3", "111Peeves2", "111Peeves4", "111Peeves5"};
inline constexpr std::array<const char*, 4> kPatrolLines{"EmotivePeeves19", "EmotivePeeves20", "EmotivePeeves21", "EmotivePeeves22"};

struct Route {
    Vec3 spawn{}, wait{}, taunt{}, lap{};  // tut1peeves0, baseStation1, basestation2, HPath_B1
    std::vector<Vec3> patrol;              // HPath_A1 .. A3
    Vec3 patrol_trigger{}, lap_trigger{};  // Trigger24, Trigger26
};
enum class Phase { hidden, patrol, wait, to_taunt, scheming, see_harry, lap, hover };
struct State {
    Phase phase = Phase::hidden;
    Vec3 position{};
    float time = 0;
    std::size_t leg = 0;
    unsigned taunt_line = 0, patrol_line = 0;
};
struct Step {
    const char* clip = "look";   // authored sequence; 'float' while he flies
    const char* voice = nullptr;
    bool visible = false, trail = false;
};

inline bool Move(Vec3& at, const Vec3& to, float distance) {
    const Vec3 d{to[0] - at[0], to[1] - at[1], to[2] - at[2]};
    const float length = std::hypot(d[0], d[1], d[2]);
    if (length <= distance || length < 1e-4F) { at = to; return true; }
    for (unsigned a = 0; a < 3; ++a) at[a] += d[a] / length * distance;
    return false;
}
inline bool Inside(const Vec3& harry, const Vec3& trigger, float radius) {
    return std::hypot(harry[0] - trigger[0], harry[2] - trigger[2]) < radius && std::abs(harry[1] - trigger[1]) < 3.0F;
}

// Before the ambush: Trigger24 sends him from his spawn point to baseStation1.
inline Step AdvanceBefore(State& s, const Route& r, const Vec3& harry, float seconds) {
    Step out;
    if (s.phase > Phase::wait) s = {};
    if (s.phase == Phase::hidden) {
        s.position = r.spawn;
        // A resumed game can start behind the trigger, next to the ambush.
        if (!Inside(harry, r.patrol_trigger, kPatrolTriggerRadius)) return out;
        s.phase = Phase::patrol; s.leg = 0;
        out.voice = kPatrolLines[s.patrol_line++ % 4];
    }
    if (s.phase == Phase::patrol) {
        const auto& to = s.leg < r.patrol.size() ? r.patrol[s.leg] : r.wait;
        if (Move(s.position, to, kPatrolSpeed * seconds)) {
            if (s.leg >= r.patrol.size()) s.phase = Phase::wait;
            else ++s.leg;
        }
    }
    out.visible = true;
    out.trail = s.phase == Phase::patrol;
    out.clip = out.trail ? "float" : "look";
    return out;
}

// After the ambush (state taunt); `see_harry` is the length of that clip.
inline Step AdvanceAfter(State& s, const Route& r, const Vec3& harry, float seconds, float see_harry, bool may_speak) {
    Step out;
    out.visible = true;
    if (s.phase < Phase::to_taunt) { s.phase = Phase::to_taunt; s.time = 0; }
    s.time += seconds;
    const bool taunting = s.phase == Phase::to_taunt || s.phase == Phase::scheming || s.phase == Phase::see_harry;
    if (taunting && Inside(harry, r.lap_trigger, kLapTriggerRadius)) {
        s.phase = Phase::lap; s.leg = 0; s.time = 0;
        out.voice = kPatrolLines[s.patrol_line++ % 4];
    }
    switch (s.phase) {
        case Phase::to_taunt:
            if (Move(s.position, r.taunt, kTauntSpeed * seconds)) { s.phase = Phase::scheming; s.time = 0; }
            break;
        case Phase::scheming:
            if (s.time >= kSchemingSeconds) {
                s.phase = Phase::see_harry; s.time = 0;
                if (may_speak) out.voice = kTauntLines[s.taunt_line++ % 4];
            }
            break;
        case Phase::see_harry:
            if (s.time >= std::max(see_harry, 0.1F)) { s.phase = Phase::scheming; s.time = 0; }
            break;
        case Phase::lap:
            if (Move(s.position, s.leg ? r.taunt : r.lap, kLapSpeed * seconds) && ++s.leg > 1) s.phase = Phase::hover;
            break;
        default: break;
    }
    out.trail = s.phase == Phase::lap;
    out.clip = s.phase == Phase::to_taunt || s.phase == Phase::lap ? "float" : s.phase == Phase::scheming ? "scheming" :
        s.phase == Phase::see_harry ? "seeharry" : "look";
    return out;
}

}  // namespace hpvr::quest::tut1_peeves
