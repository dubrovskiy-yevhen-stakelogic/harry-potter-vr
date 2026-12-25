#pragma once

#include <array>
#include <cstdint>
#include <span>

namespace hpvr::quest {

struct AuthoredLight {
    std::array<float, 3> position{};
    std::array<float, 3> color{1.0F, 1.0F, 1.0F};
    float radius = 1.0F;
    float intensity = 1.0F;
    std::uint32_t effect = 0;
    bool special = false;  // bSpecialLit: reaches special actors and faces only
};

// What an actor adds to its light: bSpecialLit, AmbientGlow (already in light units)
// and ScaleGlow. The default is an ordinary actor.
struct ActorGlow {
    bool special = false;
    float ambient = 0.0F;
    float scale = 1.0F;
    bool operator==(const ActorGlow&) const = default;
};

// Two strongest authored dark lights, evaluated in the mover's local space.
// Together with its existing MVP this fits the Vulkan minimum 128-byte push limit.
struct AuthoredDarkLightPush {
    std::array<std::array<float, 4>, 2> position_radius{};
    std::array<std::array<float, 4>, 2> color_strength{};
};
static_assert(sizeof(AuthoredDarkLightPush) == 64);

[[nodiscard]] AuthoredDarkLightPush BuildAuthoredDarkLightPush(
    std::span<const AuthoredLight> lights,
    const std::array<float, 3>& world_reference,
    const std::array<float, 3>& local_origin,
    const std::array<std::array<float, 3>, 3>& local_axes);

// CPU equivalent of the vertex shader, for authored-light/transform regressions.
[[nodiscard]] std::array<float, 3> EvaluateAuthoredDarkLightPush(
    const std::array<float, 3>& local_position,
    const AuthoredDarkLightPush& lights) noexcept;

[[nodiscard]] std::uint32_t PackAuthoredLighting(
    const std::array<float, 3>& position,
    std::span<const AuthoredLight> lights);

// The same for one actor: lights of its own bSpecialLit class, its glow, its scale.
[[nodiscard]] std::uint32_t PackActorLighting(
    const std::array<float, 3>& position,
    std::span<const AuthoredLight> lights, const ActorGlow& glow);

[[nodiscard]] float PackedLightingLuminance(
    std::uint32_t packed_light) noexcept;

}  // namespace hpvr::quest
