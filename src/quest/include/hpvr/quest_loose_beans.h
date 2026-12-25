#pragma once

// Tut1Gnome.DropBeans and the HProps.JellyBean pickups it throws
// (auto state beano). Metres, Y up; the retail constants are Unreal units.
//
// DropBeans(normal(gnome - Harry), 3): numBeans falls by up to three, and each
// bean spawns 30 uu to the gnome's side (yaw +-8000 for the second and third)
// and 65/75 uu up, with Velocity = that offset * (1 + rand(10)/10) + 70 up.
// JellyBean.Spawned sets PHYS_Falling; HitWall halves the speed and mirrors it
// (bean_bounce while |Vz| > 5). Within 60 uu of Harry the bean flies to him and
// AddBeans(1) hands it back; a Tut1Gnome that touches it destroys it.
// Dropped beans count as spent; those on the floor are saved with the checkpoint
// (LooseObjectsField, quest_passing_students.inl), as retail saves its pickups.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

namespace hpvr::quest::loose_beans {

inline constexpr float kUnit = 0.02F;
inline constexpr float kGravity = 950.0F * kUnit;    // ZoneInfo.ZoneGravity.Z
inline constexpr float kAttract = 60.0F * kUnit;
inline constexpr float kRadius = 10.0F * kUnit;      // Jellybean CollisionRadius = CollisionHeight
inline constexpr std::size_t kMaximum = 24;          // the scene draws a bounded pool

struct Bean {
    std::array<float, 3> position{}, velocity{};
    std::uint32_t id = 0;
    float age = 0;
    bool resting = false;
};

// Distance to the nearest surface along a unit ray, or infinity; `normal` faces the origin.
using Trace = std::function<float(const std::array<float, 3>&, const std::array<float, 3>&, std::array<float, 3>*)>;

struct Events {
    unsigned collected = 0;                          // beans that reached Harry this step
    std::vector<std::array<float, 3>> collected_from, bounces;
};

class Field {
public:
    [[nodiscard]] const std::vector<Bean>& beans() const { return beans_; }
    void Clear() { beans_.clear(); }
    // A checkpoint bean goes back where it lay (it falls on if it was in the air).
    void Lay(const std::array<float, 3>& position, std::uint32_t id) {
        if (beans_.size() >= kMaximum) return;
        Bean bean; bean.position = position; bean.id = id;
        serial_ = std::max(serial_, id); beans_.push_back(bean);
    }
    void Remove(std::size_t index) { if (index < beans_.size()) beans_.erase(beans_.begin() + static_cast<std::ptrdiff_t>(index)); }

    // `harry` and `gnome` are the actors' centres; returns the number thrown.
    unsigned Drop(const std::array<float, 3>& harry, const std::array<float, 3>& gnome, unsigned count) {
        count = std::min(count, 3U);
        float dx = gnome[0] - harry[0], dz = gnome[2] - harry[2];
        const float length = std::hypot(dx, dz);
        if (length < 1e-4F) { dx = 1; dz = 0; } else { dx /= length; dz /= length; }
        for (unsigned number = count; number > 0; --number) {
            const float angle = number == 3 ? 0.0F : (number == 1 ? 1.0F : -1.0F) * 8000.0F / 65536.0F * 6.2831853F;
            const float c = std::cos(angle), s = std::sin(angle), up = number == 3 ? 75.0F : 65.0F;
            const std::array<float, 3> offset{(dx * c - dz * s) * 30, up, (dx * s + dz * c) * 30};
            const float speed = 1.0F + static_cast<float>(Roll(10)) / 10.0F;
            Bean bean;
            bean.id = ++serial_;
            // The first bean leaves the gnome, the others Harry.
            const auto& from = number == 3 ? gnome : harry;
            for (unsigned a = 0; a < 3; ++a) {
                bean.position[a] = from[a] + offset[a] * kUnit;
                bean.velocity[a] = (offset[a] * speed + (a == 1 ? 70.0F : 0.0F)) * kUnit;
            }
            if (beans_.size() >= kMaximum) beans_.erase(beans_.begin());
            beans_.push_back(bean);
        }
        return count;
    }

    Events Advance(float seconds, const std::array<float, 3>& harry, const Trace& trace) {
        Events events;
        if (!std::isfinite(seconds) || seconds <= 0) return events;
        const float dt = std::min(seconds, 0.1F);
        std::erase_if(beans_, [&](Bean& bean) {
            bean.age += dt;
            if (!bean.resting) Fall(bean, dt, trace, events);
            const float d = std::hypot(bean.position[0] - harry[0], bean.position[1] - harry[1], bean.position[2] - harry[2]);
            if (d < kAttract) { ++events.collected; events.collected_from.push_back(bean.position); return true; }
            return bean.position[1] < harry[1] - 200.0F;  // fell out of the level
        });
        return events;
    }

    // The world stands still while Harry faints, but a bean already in the air falls on and rests (beans a gnome
    // dropped in the fainting frame hung 2 m up for the whole faint). Nothing is collected.
    void Settle(float seconds, const Trace& trace) {
        if (!std::isfinite(seconds) || seconds <= 0) return;
        const float dt = std::min(seconds, 0.1F);
        Events ignored;
        for (auto& bean : beans_) if (!bean.resting) { bean.age += dt; Fall(bean, dt, trace, ignored); }
    }

private:
    std::uint32_t Roll(std::uint32_t n) {
        state_ ^= state_ << 13U; state_ ^= state_ >> 17U; state_ ^= state_ << 5U;
        return state_ % n;
    }
    static void Fall(Bean& bean, float dt, const Trace& trace, Events& events) {
        bean.velocity[1] -= kGravity * dt;
        const float speed = std::hypot(bean.velocity[0], bean.velocity[1], bean.velocity[2]);
        if (!(speed > 1e-4F)) return;
        std::array<float, 3> direction{}, normal{0, 1, 0};
        for (unsigned a = 0; a < 3; ++a) direction[a] = bean.velocity[a] / speed;
        // HProps.Jellybean CollisionRadius/Height 10 uu, so a bean rests with its
        // origin 10 uu (0.20 m) over the floor, as the barrage beans do (spawn_visuals::kBeanCollisionRadius).
        constexpr float radius = kRadius;
        const float step = speed * dt, hit = trace ? trace(bean.position, direction, &normal) : INFINITY;
        if (!(hit < step + radius)) {
            for (unsigned a = 0; a < 3; ++a) bean.position[a] += direction[a] * step;
            return;
        }
        // The cylinder stops touching the surface: its origin one radius off the plane (a floor: 10 uu up),
        // not one radius back along a slanted flight, which left it 3-4 cm low.
        const float cosine = std::abs(direction[0] * normal[0] + direction[1] * normal[1] + direction[2] * normal[2]);
        const float travel = cosine > 1e-3F ? std::max(0.0F, hit - radius / cosine) : std::max(0.0F, hit - radius);
        for (unsigned a = 0; a < 3; ++a) bean.position[a] += direction[a] * travel;
        const float into = bean.velocity[0] * normal[0] + bean.velocity[1] * normal[1] + bean.velocity[2] * normal[2];
        for (unsigned a = 0; a < 3; ++a) bean.velocity[a] = (bean.velocity[a] - 2 * into * normal[a]) * 0.5F;
        if (std::abs(bean.velocity[1]) > 5 * kUnit) events.bounces.push_back(bean.position);
        // A slow bounce off a floor (or five seconds of bouncing) ends in rest.
        if ((normal[1] > 0.7F && std::abs(bean.velocity[1]) < 20 * kUnit) || bean.age > 5.0F) {
            bean.resting = true;
            bean.velocity = {};
        }
    }
    std::vector<Bean> beans_;
    std::uint32_t serial_ = 0, state_ = 0x6C8E9CF5U;
};

}  // namespace hpvr::quest::loose_beans
