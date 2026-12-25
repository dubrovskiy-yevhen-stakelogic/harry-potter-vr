#pragma once

// Unreal <-> scene-space conversion for the chess session, matching the
// Android scene's ActorLocalPosition (A/quest_scene.cpp): package metres are
// (Y, Z, -X) * 0.02, minus the PlayerStart package position, then rotated by
// RotateYaw(player_start_yaw). The scene's wand ray and rig use scene space.

#include "hpvr/quest_authored_pose.h"
#include "hpvr/quest_chess_input.h"

#include <array>
#include <cmath>

namespace hpvr::quest::chess {

inline constexpr float kSceneMetersPerUnrealUnit = 0.02F;

struct SceneFrame {
    std::array<float, 3> origin_m{};  // PlayerStart package position (position_m)
    float yaw{};                      // player_start_yaw (radians)

    static std::array<float, 3> Rotate(const std::array<float, 3>& v, float yaw) {
        const float c = std::cos(yaw), s = std::sin(yaw);
        return {c * v[0] + s * v[2], v[1], -s * v[0] + c * v[2]};
    }
    [[nodiscard]] std::array<float, 3> PointToScene(const std::array<float, 3>& unreal) const {
        const float k = kSceneMetersPerUnrealUnit;
        return Rotate({unreal[1] * k - origin_m[0], unreal[2] * k - origin_m[1], -unreal[0] * k - origin_m[2]}, yaw);
    }
    [[nodiscard]] std::array<float, 3> PointToUnreal(const std::array<float, 3>& scene) const {
        const auto p = Rotate(scene, -yaw);
        const float k = kSceneMetersPerUnrealUnit;
        return {-(p[2] + origin_m[2]) / k, (p[0] + origin_m[0]) / k, (p[1] + origin_m[1]) / k};
    }
    [[nodiscard]] std::array<float, 3> DirectionToUnreal(const std::array<float, 3>& scene) const {
        const auto p = Rotate(scene, -yaw);
        return {-p[2], p[0], p[1]};
    }
    [[nodiscard]] Ray RayToUnreal(const std::array<float, 3>& origin, const std::array<float, 3>& direction) const {
        return {PointToUnreal(origin), DirectionToUnreal(direction)};
    }
    // Unreal yaw units -> scene yaw (radians) for drawing a piece mesh.
    [[nodiscard]] float YawToScene(std::int32_t yaw_units) const {
        return authored_pose::MeshYaw(yaw, static_cast<float>(yaw_units));
    }
};

}  // namespace hpvr::quest::chess
