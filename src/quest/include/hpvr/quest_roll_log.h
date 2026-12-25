#pragma once

// HarryPotter.rolllog, from the owned class script and defaults:
// - auto state waitforspell loops 'stop'. Only spellFlip is handled:
//   big_boulder_roll, then baseChar patrol along firstPath (HPath_A) to
//   stationDestination (baseStation) at GroundSpeed 200 UU/s, 'Roll' clip.
// - atStation: rotate to the station rotation, 'stop', big_boulder_thump,
//   then the station aiData behaviour decides: BH_Idle1 -> waitforspell,
//   BH_Idle2/BH_Idle3 -> justwaitforever, BH_die -> destroyed, else patrol.
//   Fire2's baseStation5/9 use behaviour 2, so both logs stay as bridges.
// Scene metres, +Y up; the path is resolved by the caller from HPath_A
// names. The log never re-enters waitforspell in Fire2.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace hpvr::quest::roll_log {

using Vec3 = std::array<float, 3>;
inline constexpr float kMetersPerUnit = .02F;
inline constexpr float kDefaultSpeed = 200 * kMetersPerUnit;
inline constexpr float kArrive = 4 * kMetersPerUnit;

// baseStation EBehavior order: BH_Idle1, BH_Idle2, BH_Idle3, BH_None, BH_Die.
enum class StationBehavior : std::uint8_t { idle1 = 0, idle2 = 1, idle3 = 2, none = 3, die = 4 };
enum class Phase : std::uint8_t { waiting, rolling, settling, resting, destroyed };
struct Route {
    std::vector<Vec3> points;  // HPath waypoints then the station
    float station_yaw = 0;
    StationBehavior behavior = StationBehavior::idle3;
    float speed = kDefaultSpeed;
    float settle_seconds = .25F;
};
struct Log {
    Phase phase = Phase::waiting;
    Vec3 position{};
    float yaw = 0, elapsed = 0;
    unsigned next = 0;
};
struct Step {
    const char* clip = "stop";
    const char* sound = nullptr;
    bool loop = true, targetable = false, arrived = false, visible = true;
};

inline bool Flipendo(Log& log, const Route& route) {
    if (log.phase != Phase::waiting || route.points.empty()) return false;
    log.phase = Phase::rolling;
    log.next = 0;
    log.elapsed = 0;
    return true;
}
inline Step Advance(Log& log, const Route& route, float seconds) {
    Step s;
    s.targetable = log.phase == Phase::waiting && !route.points.empty();
    if (log.phase == Phase::destroyed) { s.visible = false; return s; }
    if (!std::isfinite(seconds) || seconds <= 0) return s;
    const float dt = std::min(seconds, .05F);
    log.elapsed += dt;
    if (log.phase == Phase::rolling) {
        s.clip = "roll";
        if (log.elapsed <= dt) s.sound = "big_boulder_roll";
        float budget = (std::isfinite(route.speed) && route.speed > 0 ? route.speed : kDefaultSpeed) * dt;
        while (budget > 0 && log.next < route.points.size()) {
            const auto& goal = route.points[log.next];
            const float dx = goal[0] - log.position[0], dy = goal[1] - log.position[1], dz = goal[2] - log.position[2];
            const float len = std::sqrt(dx * dx + dy * dy + dz * dz);
            if (len <= kArrive || len <= budget) { log.position = goal; budget -= len; ++log.next; continue; }
            if (std::hypot(dx, dz) > 1e-4F) log.yaw = std::atan2(dx, dz);
            log.position = {log.position[0] + dx / len * budget, log.position[1] + dy / len * budget, log.position[2] + dz / len * budget};
            budget = 0;
        }
        if (log.next >= route.points.size()) { log.phase = Phase::settling; log.elapsed = 0; s.sound = "big_boulder_thump"; s.arrived = true; }
    } else if (log.phase == Phase::settling) {
        const float t = std::min(1.F, log.elapsed / std::max(.01F, route.settle_seconds));
        log.yaw += std::remainder(route.station_yaw - log.yaw, 6.283185307179586F) * t;
        if (t >= 1) {
            log.yaw = route.station_yaw;
            switch (route.behavior) {
            case StationBehavior::idle1: log.phase = Phase::waiting; break;
            case StationBehavior::die: log.phase = Phase::destroyed; break;
            // BH_None would continue patrolling toward the next station;
            // Fire2 never authors it, so the log rests instead of guessing.
            default: log.phase = Phase::resting; break;
            }
            log.elapsed = 0;
        }
    }
    s.targetable = log.phase == Phase::waiting;
    s.visible = log.phase != Phase::destroyed;
    return s;
}

}  // namespace hpvr::quest::roll_log
