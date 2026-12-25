#pragma once

// Desk bench probes: the pure logic behind the developer-only input-script commands
// `walkto` / `route` and the [hpvr.bench.pickup] life-cycle log (quest_bench_probes.inl, PCVR developer
// builds only). Metres, scene frame (X, Y up, Z); nothing here runs in Quest or release builds.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <vector>

namespace hpvr::quest::bench_probes {

// ---- walkto / route -----------------------------------------------------------------------------------
// Harry walks with the normal stick input towards each point in turn. A leg ends ARRIVED within
// `arrive_radius` (XZ), STUCK when the remaining XZ distance has not shrunk by `progress_m` during
// `stuck_seconds` of controllable time, TIMEOUT after `timeout` seconds of the leg (all time counts).
enum class WalkStatus : std::uint8_t { idle, walking, arrived, stuck, timeout };
constexpr const char* WalkStatusName(WalkStatus s) {
    switch (s) {
    case WalkStatus::idle: return "IDLE";
    case WalkStatus::walking: return "WALKING";
    case WalkStatus::arrived: return "ARRIVED";
    case WalkStatus::stuck: return "STUCK";
    case WalkStatus::timeout: return "TIMEOUT";
    }
    return "?";
}
struct WalkStep {
    WalkStatus status = WalkStatus::idle;  // arrived/stuck/timeout: this frame finished a leg
    std::array<float, 2> direction{};      // unit XZ direction to walk this frame (zero when not walking)
    std::size_t leg = 0, legs = 0;         // the leg this step belongs to (0-based) and the route length
    float distance = 0, leg_seconds = 0;   // XZ distance left, seconds spent on the leg
    float control_seconds = 0;             // of leg_seconds, those Harry could move (no cutscene, menu, pause)
    bool finished = false;                 // the whole walk is over (last leg arrived, or stuck / timeout)
};
class Walker {
public:
    static constexpr float kArriveRadius = 0.5F, kProgress = 0.05F, kStuckSeconds = 2.0F, kDefaultTimeout = 30.0F;
    void Start(std::vector<std::array<float, 2>> points, float timeout_seconds = kDefaultTimeout) {
        points_ = std::move(points);
        timeout_ = std::isfinite(timeout_seconds) && timeout_seconds > 0 ? timeout_seconds : kDefaultTimeout;
        leg_ = 0;
        BeginLeg();
    }
    void Stop() { points_.clear(); leg_ = 0; }
    [[nodiscard]] bool active() const { return leg_ < points_.size(); }
    [[nodiscard]] std::size_t legs() const { return points_.size(); }
    [[nodiscard]] const std::array<float, 2>& target() const { return points_[leg_]; }
    // `body` = Harry's capsule centre; `control` = he can move this frame (no cutscene, menu or pause).
    WalkStep Step(const std::array<float, 3>& body, float seconds, bool control) {
        WalkStep step;
        step.legs = points_.size();
        if (!active()) return step;
        step.leg = leg_;
        const float dt = std::isfinite(seconds) && seconds > 0 ? seconds : 0.0F;
        const float dx = points_[leg_][0] - body[0], dz = points_[leg_][1] - body[2];
        const float distance = std::hypot(dx, dz);
        leg_seconds_ += dt;
        if (control) control_seconds_ += dt;
        step.distance = distance;
        step.leg_seconds = leg_seconds_;
        step.control_seconds = control_seconds_;
        const auto finish = [&](WalkStatus status, bool all) {
            step.status = status;
            step.finished = all;
            if (all) points_.clear(), leg_ = 0;
            else { ++leg_; BeginLeg(); }
            return step;
        };
        if (distance <= kArriveRadius) return finish(WalkStatus::arrived, leg_ + 1 >= points_.size());
        if (leg_seconds_ >= timeout_) return finish(WalkStatus::timeout, true);
        if (distance < best_ - kProgress) { best_ = distance; still_ = 0; }
        else if (control) {
            still_ += dt;
            if (still_ >= kStuckSeconds) return finish(WalkStatus::stuck, true);
        }
        step.status = WalkStatus::walking;
        step.direction = {dx / distance, dz / distance};
        return step;
    }

private:
    void BeginLeg() { best_ = INFINITY; still_ = 0; leg_seconds_ = 0; control_seconds_ = 0; }
    std::vector<std::array<float, 2>> points_;
    std::size_t leg_ = 0;
    float timeout_ = kDefaultTimeout, best_ = INFINITY, still_ = 0, leg_seconds_ = 0, control_seconds_ = 0;
};

// ---- Pickup life cycle ----------------------------------------------------------------------------------
// One observation per pickup per frame: whether the game shows it now, where (without the cosmetic bob),
// and whether the progress says it was taken. The tracker turns the stream into life-cycle events; the
// caller measures the floor gap for the events that carry one and logs them.
enum class PickupEvent : std::uint8_t {
    present_at_start,  // shown on the first observed frame of the level (static map pickup or restored reward)
    spawned,           // appeared later (chest, statue, spawner, gnome drop, checkpoint restore)
    rested,            // stopped moving (caller: RESTED, or FLOATING when its floor gap > kFloatingGap)
    stuck_airborne,    // still moving / not rested kStuckSeconds after it appeared
    collected,         // vanished and the progress marks it taken
    despawned,         // vanished without being taken
};
inline constexpr float kFloatingGap = 0.05F, kStuckAirborneSeconds = 6.0F;
inline constexpr float kStillMetres = 0.002F, kRestSeconds = 0.25F, kMovedMetres = 0.05F;
constexpr const char* RestStatusName(float floor_gap_m) {
    return floor_gap_m > kFloatingGap ? "FLOATING" : "RESTED";
}

struct PickupSample {
    std::uint64_t key = 0;
    bool shown = false, taken = false;
    std::array<float, 3> position{};
};
struct PickupChange {
    std::uint64_t key = 0;
    PickupEvent event{};
    std::array<float, 3> position{};
    float airborne_seconds = 0;  // from appearing until it stopped (rested) / until now (stuck, vanished)
};

class PickupTracker {
public:
    void Reset() { items_.clear(); started_ = false; }
    [[nodiscard]] bool started() const { return started_; }
    // `seconds` counts only while the world runs (0 while paused / in a menu). Samples missing from a frame
    // count as not shown.
    std::vector<PickupChange> Observe(const std::vector<PickupSample>& samples, float seconds) {
        std::vector<PickupChange> out;
        const float dt = std::isfinite(seconds) && seconds > 0 ? seconds : 0.0F;
        const bool first = !started_;
        started_ = true;
        for (auto& [key, item] : items_) item.seen = false;
        for (const auto& sample : samples) {
            auto [it, inserted] = items_.try_emplace(sample.key);
            auto& item = it->second;
            item.seen = true;
            item.taken = sample.taken;
            if (!sample.shown) { Vanish(sample.key, item, out); continue; }
            if (!item.shown) {  // appears
                item = Item{};
                item.seen = true; item.shown = true; item.taken = sample.taken; item.position = sample.position;
                if (first) { item.rested = true; item.rest_position = sample.position; out.push_back({sample.key, PickupEvent::present_at_start, sample.position, 0}); }
                else out.push_back({sample.key, PickupEvent::spawned, sample.position, 0});
                continue;
            }
            const float moved = Distance(sample.position, item.position);
            item.position = sample.position;
            if (item.rested) {
                if (Distance(sample.position, item.rest_position) > kMovedMetres) {  // carried / knocked away again
                    item.rested = false; item.airborne = 0; item.still = 0; item.stuck_reported = false;
                }
                else continue;
            }
            item.airborne += dt;
            item.still = moved <= kStillMetres ? item.still + dt : 0.0F;
            if (item.still >= kRestSeconds) {
                item.rested = true; item.rest_position = sample.position;
                out.push_back({sample.key, PickupEvent::rested, sample.position, std::max(0.0F, item.airborne - item.still)});
            } else if (!item.stuck_reported && item.airborne >= kStuckAirborneSeconds) {
                item.stuck_reported = true;
                out.push_back({sample.key, PickupEvent::stuck_airborne, sample.position, item.airborne});
            }
        }
        for (auto& [key, item] : items_) if (!item.seen) Vanish(key, item, out);
        return out;
    }

private:
    struct Item {
        bool seen = false, shown = false, taken = false, rested = false, stuck_reported = false;
        std::array<float, 3> position{}, rest_position{};
        float airborne = 0, still = 0;
    };
    static float Distance(const std::array<float, 3>& a, const std::array<float, 3>& b) {
        return std::hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]);
    }
    static void Vanish(std::uint64_t key, Item& item, std::vector<PickupChange>& out) {
        if (!item.shown) return;
        item.shown = false;
        out.push_back({key, item.taken ? PickupEvent::collected : PickupEvent::despawned, item.position, item.rested ? 0.0F : item.airborne});
    }
    std::map<std::uint64_t, Item> items_;
    bool started_ = false;
};

// Highest walkable surface at or below `point` (within `rise` above it, to tolerate a pickup sunk a little
// into the floor), by a vertical ray against triangles. `height_at` returns false when (x, z) is outside the
// triangle. Returns false when there is none within `drop` metres.
template <typename Triangles, typename HeightAt>
bool FloorBelow(const Triangles& triangles, const std::array<float, 3>& point, HeightAt&& height_at, float* floor,
                float drop = 60.0F, float rise = 0.02F) {
    float best = -INFINITY;
    for (const auto& triangle : triangles) {
        float h = 0;
        if (!height_at(triangle, point[0], point[2], &h)) continue;
        if (h > point[1] + rise || h < point[1] - drop) continue;
        best = std::max(best, h);
    }
    if (!std::isfinite(best)) return false;
    *floor = best;
    return true;
}

}  // namespace hpvr::quest::bench_probes
