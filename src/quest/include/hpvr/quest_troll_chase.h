#pragma once
// Lev3_Troll corridor chase (Hog2.BossTrollChase on an HP PatrolPoint chain).
// Pure logic in Unreal units with Unreal axes (X forward, Y right, Z up); the
// renderer converts with PackageMeters(). Retail sources: BossTrollChase.uc,
// baseChar.patrol/MoveTo_Fray, PatrolPoint.InitNextPatrolPoint.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace hpvr::quest::troll {

using Vec = std::array<float, 3>;
inline constexpr float kMetersPerUnrealUnit = .02F;
inline Vec Add(const Vec& a, const Vec& b) { return {a[0] + b[0], a[1] + b[1], a[2] + b[2]}; }
inline Vec Sub(const Vec& a, const Vec& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
inline Vec Scale(const Vec& a, float s) { return {a[0] * s, a[1] * s, a[2] * s}; }
inline float Length(const Vec& v) { return std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); }
inline float Length2d(const Vec& v) { return std::hypot(v[0], v[1]); }
inline bool Finite(const Vec& v) {
    return std::all_of(v.begin(), v.end(), [](float x) { return std::isfinite(x) && std::abs(x) < 1e6F; });
}
// Same package-space mapping as ActorLocalPosition() in A/quest_scene.cpp
// (before the player-start offset and yaw are applied).
inline Vec PackageMeters(const Vec& unreal) {
    return {unreal[1] * kMetersPerUnrealUnit, unreal[2] * kMetersPerUnrealUnit, -unreal[0] * kMetersPerUnrealUnit};
}
inline Vec UnrealFromPackageMeters(const Vec& meters) {
    return {-meters[2] / kMetersPerUnrealUnit, meters[0] / kMetersPerUnrealUnit, meters[1] / kMetersPerUnrealUnit};
}

// Small deterministic generator standing in for Rand()/FRand().
struct Random {
    std::uint32_t state = 0x9e3779b9U;
    std::uint32_t Next() {
        state ^= state << 13U; state ^= state >> 17U; state ^= state << 5U;
        return state;
    }
    std::uint32_t Below(std::uint32_t n) { return n == 0 ? 0 : Next() % n; }
    float Unit() { return static_cast<float>(Next() >> 8U) / 16777216.F; }
    float Range(float a, float b) { return a + (b - a) * Unit(); }
};

struct PatrolPointData {
    std::string object_name, link_tag, event_to_send;  // names folded to lower case
    Vec location{};
    bool start_of_chain = false, jump = false, stop_encounter = false, destroy_pawn = false;
    float jump_horizontal = 0, jump_vertical = 0, jump_anim_multiplier = 0;
};

// Literal port of PatrolPoint.InitNextPatrolPoint for a bStartOfUnlinkedChain
// head: repeatedly link the current point to the closest point with the same
// link tag whose NextPatrolPoint is unset (strict <, actor order breaks ties).
// Each point first links to itself, so the last point keeps Next == itself;
// the returned order stops there.
inline std::vector<std::size_t> LinkPatrolChain(std::span<const PatrolPointData> points, std::size_t head) {
    std::vector<std::size_t> order;
    if (head >= points.size() || points[head].link_tag.empty()) return order;
    constexpr std::size_t kNone = static_cast<std::size_t>(-1);
    std::vector<std::size_t> next(points.size(), kNone);
    std::size_t current = head;
    for (std::size_t guard = 0; guard <= 2 * points.size() + 2; ++guard) {
        float closest = 100000000.F;
        std::size_t found = kNone;
        for (std::size_t i = 0; i < points.size(); ++i) {
            if (points[i].link_tag != points[head].link_tag || next[i] != kNone) continue;
            const float d = Length(Sub(points[current].location, points[i].location));
            if (d < closest) { closest = d; found = i; }
        }
        if (found == kNone) break;
        next[current] = found;
        current = found;
    }
    for (std::size_t i = head; i != kNone && order.size() <= points.size();) {
        order.push_back(i);
        if (next[i] == i) break;
        i = next[i];
    }
    return order;
}

struct ChaseConfig {
    float min_ground_speed = 150, anim_rate_100 = .6F, jump_horizontal = 300, jump_vertical = 400,
        jump_anim_multiplier = 3, swing_rate = 1, draw_scale = 1.3F, max_speed = 800, gravity = 950,
        collision_radius = 22, collision_height = 22;
};

enum class ChaseState : std::uint8_t { idle, roar, patrol, jump, club_approach, stomp, destroyed };
enum class ChaseEventKind : std::uint8_t {
    patrol_started, reached_point, send_event, stop_encounter, destroyed, jump_takeoff, jump_landing,
    swing_started, swing_whoosh, club_kill, freeze_harry, kill_harry, allow_harry_death, ambient_door,
    ambient_attack
};
struct ChaseEvent {
    ChaseEventKind kind{};
    std::string tag{};        // send_event: the folded event name
    std::uint32_t point = 0;  // reached_point: chain index
    std::uint8_t variant = 0; // sound variant (Rand(2)/Rand(3)) or left/right foot for jumps
};

// Engine.Trigger with TriggerType=TT_ClassProximity on Hog2.BossTrollChase.
struct ProximityTrigger {
    Vec location{};
    float radius = 40, height = 40;
    std::string event;
    bool once = true, fired = false;
    std::int32_t reference = 0;  // the census Trigger; the controller alone fires it
};

struct ChaseCourse {
    std::vector<PatrolPointData> chain;  // linked order from the head
    std::vector<ProximityTrigger> triggers;
};

struct ChaseTroll {
    ChaseState state = ChaseState::idle;
    Vec position{}, velocity{}, leg_start{}, approach_target{};
    std::size_t target = 0, previous = 0;
    float ground_speed = 150, state_time = 0, swing_time = 0, jump_start_z = 0, jump_floor_z = 0,
        jump_anim_rate = 0, ambient_door_timer = 2, ambient_attack_timer = 8, anim_rate = .5F;
    std::uint8_t approach_phase = 0;
    bool swinging = false, swing_checked = false, swing_sound = false, ignore_harry = false,
        harry_killed = false, landing = false, left_foot = false, stomp_moving = false, death_allowed = false;
    std::string_view animation = "breath";
    Random random;
};

inline float RunningAnimRate(const ChaseTroll& t, const ChaseConfig& c) {
    return std::clamp(c.anim_rate_100 * t.ground_speed / 100 / std::max(.01F, c.draw_scale), .45F, 3.F);
}

inline bool BeginChase(ChaseTroll& t, const ChaseCourse& course, const Vec& start, const ChaseConfig& c,
                       std::uint32_t seed = 1) {
    if (course.chain.empty() || !Finite(start) || !(c.min_ground_speed > 0) || !(c.gravity > 0)) return false;
    t = ChaseTroll{};
    t.position = start; t.leg_start = start; t.ground_speed = c.min_ground_speed;
    t.random.state = seed ? seed : 1;
    t.ambient_door_timer = t.random.Range(1.5F, 3.F);
    return true;
}

// BossTrollChase.Trigger: restarts the 1 s stateDoRoar unless jumping or killing.
inline bool TriggerChase(ChaseTroll& t) {
    if (t.state == ChaseState::jump || t.state == ChaseState::club_approach || t.state == ChaseState::stomp ||
        t.state == ChaseState::destroyed) return false;
    t.state = ChaseState::roar; t.state_time = 0;
    return true;
}

namespace detail {
inline void SwingClub(ChaseTroll& t, std::vector<ChaseEvent>& out) {
    t.swinging = true; t.swing_checked = false; t.swing_sound = false; t.swing_time = 0;
    out.push_back({ChaseEventKind::swing_started});
}
inline void EnterStomp(ChaseTroll& t, const Vec& harry, const ChaseConfig& c) {
    t.state = ChaseState::stomp; t.state_time = 0; t.stomp_moving = false;
    Vec away = Sub(t.position, harry); away[2] = 0;
    const float d = Length2d(away);
    if (d > 170) {
        t.ground_speed = c.min_ground_speed * 2;
        t.approach_target = Add(harry, Scale(away, 50 / d));
        t.approach_target[2] = t.position[2];
        t.stomp_moving = true;
    }
}
inline void EnterApproach(ChaseTroll& t, const Vec& harry, bool harry_dead, const ChaseConfig& c,
                          std::vector<ChaseEvent>& out) {
    t.state = ChaseState::club_approach; t.state_time = 0;
    if (!harry_dead) out.push_back({ChaseEventKind::freeze_harry});
    t.ground_speed = c.min_ground_speed * 2;
    Vec away = Sub(t.position, harry); away[2] = 0;
    const float d = Length2d(away);
    t.approach_phase = 2;
    if (d > 100) {
        t.approach_target = Add(harry, Scale(away, 100 / d));
        t.approach_target[2] = t.position[2];
        t.approach_phase = 1;
    }
}
// MoveTo for the scripted approach/stomp walks; true on arrival.
inline bool StepToward(ChaseTroll& t, const Vec& target, float distance) {
    Vec delta = Sub(target, t.position); delta[2] = 0;
    const float d = Length2d(delta);
    if (d <= distance || d < .001F) { t.position[0] = target[0]; t.position[1] = target[1]; return true; }
    t.position = Add(t.position, Scale(delta, distance / d));
    return false;
}
inline float FloorAt(const ChaseTroll& t, const ChaseCourse& course) {
    const Vec& goal = course.chain[t.target].location;
    const float leg = Length2d(Sub(goal, t.leg_start));
    if (leg < .001F) return goal[2];
    const float remaining = std::min(leg, Length2d(Sub(goal, t.position)));
    return t.leg_start[2] + (goal[2] - t.leg_start[2]) * (1 - remaining / leg);
}
inline void ArriveAtPoint(ChaseTroll& t, const ChaseCourse& course, const ChaseConfig& c,
                          std::vector<ChaseEvent>& out) {
    const std::size_t here = t.target;
    const auto& point = course.chain[here];
    out.push_back({ChaseEventKind::reached_point, {}, static_cast<std::uint32_t>(here)});
    if (!point.event_to_send.empty() && point.event_to_send != "none")
        out.push_back({ChaseEventKind::send_event, point.event_to_send});
    const std::size_t next = here + 1 < course.chain.size() ? here + 1 : here;  // the last point links to itself
    t.previous = here; t.target = next; t.leg_start = t.position;
    // PostPawnAtPatrolPoint: PatrolAnim 'Jump' launches toward the next point.
    if (point.jump) {
        Vec dir = Sub(course.chain[next].location, point.location); dir[2] = 0;
        const float len = Length2d(dir);
        dir = len > .001F ? Scale(dir, 1 / len) : Vec{1, 0, 0};
        const float horizontal = point.jump_horizontal > 0 ? point.jump_horizontal : c.jump_horizontal;
        const float vertical = point.jump_vertical > 0 ? point.jump_vertical : c.jump_vertical;
        const float multiplier = point.jump_anim_multiplier > 0 ? point.jump_anim_multiplier : c.jump_anim_multiplier;
        t.velocity = Scale(dir, horizontal); t.velocity[2] = vertical;
        t.jump_anim_rate = .25F / (vertical / std::max(1.F, c.jump_vertical)) * multiplier;
        // Run-cycle frame decides the foot; approximated from the swing-free run phase.
        t.left_foot = std::fmod(t.state_time * RunningAnimRate(t, c), 1.F) >= 13.F / 45.F &&
                      std::fmod(t.state_time * RunningAnimRate(t, c), 1.F) <= 35.F / 45.F;
        t.jump_start_z = t.position[2];
        t.jump_floor_z = course.chain[next].location[2];
        t.landing = false;
        t.state = ChaseState::jump; t.state_time = 0;
        t.animation = t.left_foot ? "JumpLeftStart" : "JumpRightStart"; t.anim_rate = 2;
        out.push_back({ChaseEventKind::jump_takeoff, {}, static_cast<std::uint32_t>(here),
                       static_cast<std::uint8_t>(t.left_foot)});
    }
    if (point.destroy_pawn) {
        t.state = ChaseState::destroyed;
        out.push_back({ChaseEventKind::destroyed});
        return;
    }
    if (point.stop_encounter) {
        t.ignore_harry = true;
        out.push_back({ChaseEventKind::stop_encounter});
    }
}
inline void UpdateSwing(ChaseTroll& t, float dt, const Vec& harry, bool& harry_dead, const ChaseConfig& c,
                        std::vector<ChaseEvent>& out) {
    if (!t.swinging) return;
    const float rate = std::max(.01F, c.swing_rate);
    t.swing_time += dt;
    if (!t.swing_sound && t.swing_time > 1.5F / rate) { t.swing_sound = true; out.push_back({ChaseEventKind::swing_whoosh}); }
    if (!t.ignore_harry && !t.swing_checked && t.swing_time > 2.45F / rate) {
        t.swing_checked = true;
        if (Length2d(Sub(t.position, harry)) < 165) {
            if (!harry_dead) { out.push_back({ChaseEventKind::club_kill}); harry_dead = t.harry_killed = true; }
            EnterStomp(t, harry, c);
        }
    }
    if (t.swing_time > 4.F / rate) t.swinging = false;
}
inline void FireTriggers(const ChaseTroll& t, ChaseCourse& course, const ChaseConfig& c,
                         std::vector<ChaseEvent>& out) {
    for (auto& trigger : course.triggers) {
        if (trigger.fired && trigger.once) continue;
        if (Length2d(Sub(trigger.location, t.position)) < trigger.radius + c.collision_radius &&
            std::abs(trigger.location[2] - t.position[2]) < trigger.height + c.collision_height) {
            trigger.fired = true;
            if (!trigger.event.empty()) out.push_back({ChaseEventKind::send_event, trigger.event});
        }
    }
}
}  // namespace detail

// Advances the troll. `harry` is Harry's Unreal Location (collision centre);
// `harry_dead` is the runtime's death state. Substeps keep the 2.45 s swing
// check and point crossings exact on slow frames (MoveTo_Fray clamps 0.1 s).
inline std::vector<ChaseEvent> AdvanceChase(ChaseTroll& t, ChaseCourse& course, const ChaseConfig& c,
                                            float seconds, const Vec& harry, bool harry_dead) {
    std::vector<ChaseEvent> out;
    if (!std::isfinite(seconds) || seconds <= 0 || course.chain.empty() || !Finite(harry) ||
        t.state == ChaseState::destroyed || t.target >= course.chain.size()) return out;
    harry_dead = harry_dead || t.harry_killed;
    float remaining = std::min(seconds, .25F);
    while (remaining > 1e-6F && t.state != ChaseState::destroyed) {
        const float dt = std::min(remaining, .01F);
        remaining -= dt;
        t.state_time += dt;
        // Global Tick (stateJump overrides it, so the swing timer pauses mid-air).
        if (t.state == ChaseState::patrol) {
            if (t.ignore_harry) {
                t.ground_speed = c.min_ground_speed;
            } else {
                if (harry[0] - t.position[0] < 0) {
                    if (!harry_dead) detail::EnterApproach(t, harry, harry_dead, c, out);
                    else detail::EnterStomp(t, harry, c);
                } else {
                    const float d = Length(Sub(t.position, harry));
                    t.ground_speed = d < 200 ? c.min_ground_speed : std::min(c.max_speed, c.min_ground_speed + (d - 200));
                    if (d < 180 && !t.swinging) detail::SwingClub(t, out);
                }
            }
            if (t.state == ChaseState::patrol) {
                if (!t.swinging) { t.animation = "run"; t.anim_rate = RunningAnimRate(t, c); }
                if ((t.ambient_door_timer -= dt) <= 0) {
                    t.ambient_door_timer = t.random.Range(1.5F, 3.F);
                    out.push_back({ChaseEventKind::ambient_door, {}, 0, static_cast<std::uint8_t>(t.random.Below(2))});
                }
                if ((t.ambient_attack_timer -= dt) <= 0) {
                    t.ambient_attack_timer = t.random.Range(4.F, 12.F);
                    out.push_back({ChaseEventKind::ambient_attack, {}, 0, static_cast<std::uint8_t>(t.random.Below(3))});
                }
            }
        }
        if (t.state != ChaseState::jump) detail::UpdateSwing(t, dt, harry, harry_dead, c, out);
        if (t.swinging) { t.animation = "swing"; t.anim_rate = c.swing_rate; }
        switch (t.state) {
        case ChaseState::idle:
            t.animation = "breath"; t.anim_rate = .5F;
            break;
        case ChaseState::roar:
            if (t.state_time >= 1) {
                t.state = ChaseState::patrol; t.state_time = 0; t.leg_start = t.position;
                out.push_back({ChaseEventKind::patrol_started});
            }
            break;
        case ChaseState::patrol: {
            const Vec goal = course.chain[t.target].location;
            Vec to_goal = Sub(goal, t.position); to_goal[2] = 0;
            const float d = Length2d(to_goal);
            const Vec before = t.position;
            const float step = t.ground_speed * dt;
            if (d > .001F) {
                t.position[0] += to_goal[0] / d * step;
                t.position[1] += to_goal[1] / d * step;
            }
            t.position[2] = detail::FloorAt(t, course);
            detail::FireTriggers(t, course, c, out);
            // MoveTo_Fray: arrived once the point has been crossed in 2D.
            const float crossed = (goal[0] - before[0]) * (goal[0] - t.position[0]) +
                                  (goal[1] - before[1]) * (goal[1] - t.position[1]);
            if (crossed <= 0 || d <= .001F) { t.position[2] = goal[2]; detail::ArriveAtPoint(t, course, c, out); }
            break;
        }
        case ChaseState::jump:
            t.velocity[2] -= c.gravity * dt;
            t.position = Add(t.position, Scale(t.velocity, dt));
            detail::FireTriggers(t, course, c, out);
            if (t.state_time > .2F && t.animation.ends_with("Start")) {
                t.animation = t.left_foot ? "JumpLeft" : "JumpRight"; t.anim_rate = t.jump_anim_rate;
            }
            if (!t.landing && t.velocity[2] < 0 && t.position[2] < t.jump_start_z + 15) {
                t.landing = true; t.animation = "run"; t.anim_rate = c.anim_rate_100;
            }
            if (t.velocity[2] < 0 && t.position[2] <= t.jump_floor_z) {
                t.position[2] = t.jump_floor_z; t.velocity = {};
                t.state = ChaseState::patrol; t.state_time = 0; t.leg_start = t.position;
                out.push_back({ChaseEventKind::jump_landing});
            }
            break;
        case ChaseState::club_approach:
            if (t.approach_phase == 1) {
                t.animation = "run"; t.anim_rate = RunningAnimRate(t, c);
                if (detail::StepToward(t, t.approach_target, t.ground_speed * dt)) t.approach_phase = 2;
            } else if (t.approach_phase == 2) {
                if (!t.swinging) {
                    if (!harry_dead) { detail::SwingClub(t, out); t.approach_phase = 3; }
                    else detail::EnterStomp(t, harry, c);
                }
            } else if (t.approach_phase == 3 && !t.swinging) {
                if (!harry_dead) { out.push_back({ChaseEventKind::kill_harry}); harry_dead = t.harry_killed = true; }
                detail::EnterStomp(t, harry, c);
            }
            break;
        case ChaseState::stomp:
            if (t.stomp_moving) {
                t.animation = "walk"; t.anim_rate = RunningAnimRate(t, c);
                t.stomp_moving = !detail::StepToward(t, t.approach_target, t.ground_speed * dt);
            } else {
                if (!t.swinging) { t.animation = "breathe"; t.anim_rate = 1; }
                if (!t.death_allowed) { t.death_allowed = true; out.push_back({ChaseEventKind::allow_harry_death}); }
            }
            break;
        case ChaseState::destroyed:
            break;
        }
    }
    return out;
}

// ---- Harry's side of the chase (VR adaptations, logged as deviations) -----

// Retail bReverseInput: aForward = abs(aForward*2) and turn/strafe negated for
// the reversed camera. In first person the camera is not reversed, so strafe
// keeps its sign; any stick deflection on the forward axis runs toward +X.
inline Vec ChaseLocomotion(float stick_forward, float stick_strafe, float ground_speed = 300) {
    if (!std::isfinite(stick_forward) || !std::isfinite(stick_strafe) || !(ground_speed > 0)) return {};
    const float forward = std::min(1.F, std::abs(stick_forward) * 2);
    const float strafe = std::clamp(stick_strafe, -1.F, 1.F);
    Vec v{forward, strafe, 0};
    const float len = Length2d(v);
    if (len > 1) v = Scale(v, 1 / len);
    return Scale(v, ground_speed);
}

// One frame of VR locomotion turned into bReverseInput motion. `along_m` /
// `across_m` are the frame's request along the course (+X) and across it, in
// metres; `walk_mps` is the normal VR walk speed the request was made at, so
// request/(walk_mps*step) is the stick deflection. Returns {along, across}
// in metres for this frame at Harry's map GroundSpeed (uu/s).
inline std::array<float, 2> ChaseRequest(float along_m, float across_m, float walk_mps, float step,
                                         float ground_speed = 300, float meters_per_unit = kMetersPerUnrealUnit) {
    if (!(walk_mps > 0) || !(step > 0) || !std::isfinite(along_m) || !std::isfinite(across_m)) return {};
    const float full = walk_mps * step;
    const auto v = ChaseLocomotion(along_m / full, across_m / full, ground_speed);
    return {v[0] * meters_per_unit * step, v[1] * meters_per_unit * step};
}

// Rear-awareness cue: 0 beyond max_distance, 1 inside the 180 uu swing range.
inline float RearCueIntensity(const Vec& troll, const Vec& harry, float max_distance = 800) {
    const float d = Length(Sub(troll, harry));
    if (!std::isfinite(d) || max_distance <= 180) return 0;
    return std::clamp((max_distance - d) / (max_distance - 180), 0.F, 1.F);
}

// Floor height of the troll route at x (the chain is monotonic in X).
inline float RouteHeightAt(std::span<const PatrolPointData> chain, float x) {
    if (chain.empty()) return 0;
    if (x <= chain.front().location[0]) return chain.front().location[2];
    for (std::size_t i = 1; i < chain.size(); ++i) {
        const auto& a = chain[i - 1].location;
        const auto& b = chain[i].location;
        if (x <= b[0]) {
            const float span = b[0] - a[0];
            if (span <= .001F) return b[2];
            // A jump leg keeps the take-off height until the landing point.
            if (chain[i - 1].jump) return std::max(a[2], b[2]);
            return a[2] + (b[2] - a[2]) * (x - a[0]) / span;
        }
    }
    return chain.back().location[2];
}

// The 7 pain zones (DamagePerSec 200) are BSP zones under the gaps; without
// zone membership on the host, "inside" means far below the route height.
inline float PitDamagePerSecond(std::span<const PatrolPointData> chain, const Vec& harry, float zone_damage = 200,
                                float depth = 120) {
    return harry[2] < RouteHeightAt(chain, harry[0]) - depth ? zone_damage : 0;
}

// Auto-vault across each authored troll jump gap (VR deviation: there is no
// jump button). The arc mirrors the troll's take-off speeds.
struct Gap { float start_x = 0, end_x = 0, takeoff_z = 0, landing_z = 0, lateral_y = 0, limit_x = 0; };
// The gap ends where the troll's own ballistic jump lands (not at the next
// patrol point, which can be 800 uu further on).
inline std::vector<Gap> JumpGaps(std::span<const PatrolPointData> chain, const ChaseConfig& c = {}) {
    std::vector<Gap> gaps;
    for (std::size_t i = 0; i + 1 < chain.size(); ++i) {
        if (!chain[i].jump) continue;
        const auto& from = chain[i].location;
        const auto& to = chain[i + 1].location;
        const float h = chain[i].jump_horizontal > 0 ? chain[i].jump_horizontal : c.jump_horizontal;
        const float v = chain[i].jump_vertical > 0 ? chain[i].jump_vertical : c.jump_vertical;
        const float drop = std::max(0.F, from[2] - to[2]);
        const float flight = (v + std::sqrt(v * v + 2 * c.gravity * drop)) / c.gravity;
        gaps.push_back({from[0], std::min(to[0], from[0] + h * flight), from[2], to[2], from[1], to[0]});
    }
    return gaps;
}
struct Vault {
    bool active = false;
    float elapsed = 0, duration = 0, apex = 0;
    Vec from{}, to{};
    std::size_t gap = 0;
};
// Starts a vault when Harry moving forward reaches a take-off edge. `corridor`
// is the lateral half-width (uu) in which the vault applies; `lead` reaches back to
// where the pit lip stops his capsule (gap 2: x 1936 of a 2022 edge).
inline bool MaybeStartVault(Vault& v, std::span<const Gap> gaps, const Vec& harry, float forward_speed,
                            float speed = 300, float corridor = 260, float lead = 100) {
    if (v.active || forward_speed <= 1 || !Finite(harry) || !(speed > 0)) return false;
    for (std::size_t i = 0; i < gaps.size(); ++i) {
        const auto& g = gaps[i];
        if (harry[0] >= g.start_x - lead && harry[0] < g.start_x && std::abs(harry[1] - g.lateral_y) < corridor) {
            v = Vault{};
            v.active = true; v.gap = i; v.from = harry;
            v.to = {g.end_x + 20, harry[1], harry[2] + (g.landing_z - g.takeoff_z)};
            v.duration = std::max(.2F, (v.to[0] - v.from[0]) / speed);
            v.apex = .5F * 400 * 400 / 950.F;
            return true;
        }
    }
    return false;
}
// Where Harry would be on foot. Retail Harry runs over the take-off lip
// and jumps at its edge (JumpZ 245, apex ~31 uu), so the beans placed on the lip and on the jump line are
// collected; the VR vault leaves `lead` early with a 84 uu apex and passes over them. Pickups test this
// line (the arc without its apex) as well as the arc.
inline Vec VaultGroundPoint(const Vault& v) {
    const float s = v.duration > 0 ? std::clamp(v.elapsed / v.duration, 0.F, 1.F) : 1.F;
    return Add(v.from, Scale(Sub(v.to, v.from), s));
}
// The troll's ballistic landing (end_x) can still be over the pit:
// in Lev3_Troll gap 7 the BSP pit runs to scene z -295.7 (x 11550) and gap 8's
// to z -325.5 beside the route, both past end_x + 20, so a fixed target would drop Harry into the
// pain zone. Retail PC Harry jumps on to the floor beyond the pit; the VR auto-vault must do the
// same. `probe(x, y)` gives the capsule-centre height of a safe stand there (walkable floor near
// the route height, outside every pain zone) or nothing. The landing becomes the first x past
// end_x, up to the next patrol point (the troll's own floor), where both the axis and the
// capsule's back edge (`back` uu behind) stand safely. Harry keeps his own lateral line (as a
// retail jump would); the route line is used only when his line has no safe stand before the next
// patrol point. Without a safe stand the fixed target is kept.
using LandingProbe = std::function<std::optional<float>(float x, float y)>;
inline bool SettleVaultLanding(Vault& v, std::span<const Gap> gaps, const LandingProbe& probe, float speed = 300,
                               float step = 10, float back = 30) {
    if (!v.active || v.gap >= gaps.size() || !probe || !(speed > 0) || !(step > 0)) return false;
    const auto& g = gaps[v.gap];
    const float first = g.end_x + 20;
    const float last = std::max(first, g.limit_x);
    std::optional<Vec> best;
    for (const float y : {v.from[1], g.lateral_y}) {
        for (float x = first; x <= last + .01F && !best; x += step) {
            const auto stand = probe(x, y);
            if (!stand || !probe(x - back, y)) continue;
            best = Vec{x, y, *stand};
        }
        if (best) break;
    }
    if (!best) return false;
    v.to = *best;
    v.duration = std::max(.2F, (v.to[0] - v.from[0]) / speed);
    return true;
}
// Returns Harry's position on the arc; clears `active` on landing.
inline Vec AdvanceVault(Vault& v, float seconds) {
    if (!v.active) return v.to;
    v.elapsed = std::min(v.duration, v.elapsed + std::max(0.F, seconds));
    const float s = v.elapsed / v.duration;
    Vec p = Add(v.from, Scale(Sub(v.to, v.from), s));
    p[2] += 4 * v.apex * s * (1 - s);
    if (v.elapsed >= v.duration) v.active = false;
    return p;
}

}  // namespace hpvr::quest::troll
