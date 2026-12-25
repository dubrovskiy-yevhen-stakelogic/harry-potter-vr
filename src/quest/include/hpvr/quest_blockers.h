#pragma once

// Engine.BlockAll / BlockPlayer volumes as invisible collision for flying and
// walking players. Unreal units, z up.
//   * default collision is an upright cylinder (CollisionRadius, CollisionHeight
//     are half-extents, as in UE1);
//   * CollideType=2 (KAT CT_Box) is a yaw-rotated box with half-extents
//     CollisionRadius (local x), CollisionWidth (local y), CollisionHeight (z).
// A BlockAll that serializes no CollisionHeight inherits Engine.Actor's
// CollisionHeight=22 (Engine.BlockAll's defaults set only the collision flags).
// On Lev2_RemChase those are thin invisible ceiling slabs (z -144..+52) above a
// course that runs at z -788..-70, not walls.
//
// Contacts report whether they are a flat ceiling (Unreal-space normal
// z < -0.9999): BroomHarry.HitWall ignores those (no damage, sound or Bump).

#include "hpvr/hp1_gesture.h"
#include "hpvr/quest_broom_lesson.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <span>
#include <string>
#include <vector>

namespace hpvr::quest::blockers {

using Point = std::array<float, 3>;

// Engine.Actor defaultproperties CollisionRadius=22, CollisionHeight=22.
inline constexpr float kActorDefaultCollisionHeight = 22.0F;
// BroomHarry.HitWall: `if (HitNormal.Z < -0.9999) return;`
inline constexpr float kCeilingNormalZ = -0.9999F;

[[nodiscard]] inline bool IsCeilingContact(const std::array<float, 3>& unreal_normal) {
    return unreal_normal[2] < kCeilingNormalZ;
}

struct Blocker {
    std::int32_t reference{};
    bool box{};
    Point center{};
    float radius{};        // cylinder radius, or box half-extent along local x
    float width{};         // box half-extent along local y
    float half_height{};
    float yaw_radians{};
    bool blocks_players{true};
};

struct BlockerSet {
    bool valid{};
    std::string error;
    std::vector<Blocker> blockers;
};

namespace blocker_detail {
inline std::uint8_t Byte(const std::vector<wand::Hp1ClassDefaultProperty>& properties,
                         std::string_view name, std::uint8_t fallback) {
    const auto* p = broom::lesson_detail::Property(properties, name);
    if (!p) return fallback;
    if (p->kind != 1 || p->value.size() != 1) throw std::runtime_error("Malformed blocker byte property");
    return p->value[0];
}
} // namespace blocker_detail

[[nodiscard]] inline bool IsBlockerClass(std::string_view qualified_class) {
    const auto cls = broom::lesson_detail::Fold(qualified_class);
    return cls == "engine.blockall" || cls == "engine.blockplayer";
}

[[nodiscard]] inline BlockerSet LoadBlockers(const wand::Hp1ActorVisualCensus& census) {
    BlockerSet set;
    try {
        using namespace broom::lesson_detail;
        if (census.status != wand::Hp1ProfileStatus::ok) throw std::runtime_error(census.error);
        for (const auto& actor : census.actors) {
            if (!IsBlockerClass(actor.qualified_class_name)) continue;
            if (!actor.location_serialized || !actor.collision_radius_serialized)
                throw std::runtime_error("Blocker without location or radius: " + actor.object_name);
            Blocker b;
            b.reference = actor.actor_reference;
            b.center = {actor.location_unreal.x, actor.location_unreal.y, actor.location_unreal.z};
            b.radius = actor.collision_radius;
            b.half_height = actor.collision_height_serialized ? actor.collision_height : kActorDefaultCollisionHeight;
            const auto collide_type = blocker_detail::Byte(actor.serialized_properties, "CollideType", 0);
            b.box = collide_type == 2;
            if (b.box) b.width = Number(actor.serialized_properties, "CollisionWidth", 0);
            b.yaw_radians = static_cast<float>(actor.rotation_units[1]) * (6.283185307179586F / 65536.0F);
            b.blocks_players = !actor.block_players_serialized || actor.block_players;
            if (!std::all_of(b.center.begin(), b.center.end(), [](float v) { return std::isfinite(v); }) ||
                !std::isfinite(b.radius) || b.radius <= 0 || !std::isfinite(b.half_height) || b.half_height <= 0 ||
                (b.box && (!std::isfinite(b.width) || b.width <= 0)))
                throw std::runtime_error("Invalid blocker extent: " + actor.object_name);
            set.blockers.push_back(b);
        }
        set.valid = true;
    } catch (const std::exception& error) {
        set.blockers.clear();
        set.error = error.what();
    }
    return set;
}

// Signed horizontal penetration test of a sphere against one blocker. Returns
// the outward push (zero when clear). The push is horizontal for side contact
// and vertical when the sphere is above or below the blocker's top/bottom.
[[nodiscard]] inline Point Penetration(const Blocker& b, const Point& p, float sphere_radius) {
    const float dz = p[2] - b.center[2];
    const float vertical = b.half_height + sphere_radius - std::abs(dz);
    if (vertical <= 0) return {};
    float lx = p[0] - b.center[0], ly = p[1] - b.center[1];
    Point push{};
    if (!b.box) {
        const float d = std::hypot(lx, ly);
        const float side = b.radius + sphere_radius - d;
        if (side <= 0) return {};
        if (side < vertical) {
            const float nx = d > 1.0e-4F ? lx / d : 1.0F, ny = d > 1.0e-4F ? ly / d : 0.0F;
            return {nx * side, ny * side, 0};
        }
        return {0, 0, dz >= 0 ? vertical : -vertical};
    }
    const float c = std::cos(b.yaw_radians), s = std::sin(b.yaw_radians);
    const float x = c * lx + s * ly, y = -s * lx + c * ly;
    const float ox = b.radius + sphere_radius - std::abs(x), oy = b.width + sphere_radius - std::abs(y);
    if (ox <= 0 || oy <= 0) return {};
    if (vertical < std::min(ox, oy))
        return {0, 0, dz >= 0 ? vertical : -vertical};
    float px = 0, py = 0;
    if (ox < oy) px = x >= 0 ? ox : -ox;
    else py = y >= 0 ? oy : -oy;
    push = {c * px - s * py, s * px + c * py, 0};
    return push;
}

[[nodiscard]] inline bool Blocked(std::span<const Blocker> set, const Point& p, float sphere_radius) {
    for (const auto& b : set) {
        if (!b.blocks_players) continue;
        const auto push = Penetration(b, p, sphere_radius);
        if (push[0] != 0 || push[1] != 0 || push[2] != 0) return true;
    }
    return false;
}

// Iteratively pushes a sphere out of every player-blocking volume. Returns true
// if any contact was resolved; `normal` receives the last contact direction and
// `wall_contact` is set when any contact was not a flat ceiling.
inline bool ResolveSphere(std::span<const Blocker> set, Point& p, float sphere_radius, Point* normal = nullptr,
                          bool* wall_contact = nullptr) {
    bool hit = false;
    for (unsigned iteration = 0; iteration < 4; ++iteration) {
        bool moved = false;
        for (const auto& b : set) {
            if (!b.blocks_players) continue;
            const auto push = Penetration(b, p, sphere_radius);
            if (push[0] == 0 && push[1] == 0 && push[2] == 0) continue;
            for (unsigned axis = 0; axis < 3; ++axis) p[axis] += push[axis] * 1.001F;
            const float l = std::sqrt(push[0] * push[0] + push[1] * push[1] + push[2] * push[2]);
            const Point n{push[0] / l, push[1] / l, push[2] / l};
            if (normal) *normal = n;
            if (wall_contact && !IsCeilingContact(n)) *wall_contact = true;
            hit = moved = true;
        }
        if (!moved) break;
    }
    return hit;
}

} // namespace hpvr::quest::blockers
