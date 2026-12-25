#pragma once

// ZoneInfo TexUPanSpeed / TexVPanSpeed on surfaces flagged PF_AutoUPan /
// PF_AutoVPan (river and waterfall surfaces in maps 5, 11, 12, Snare).
// UE1 renders auto-panned surfaces with PanU/PanV advanced by
// LevelTime * 35 texels per second per unit of zone speed (ASSUMPTION from the
// UE1 renderer convention, to be confirmed against a retail capture), wrapped to
// the texture size. The prepared geometry keeps texel-normalised UVs, so the
// offset is returned in UV units for one texture.

#include "hpvr/hp1_gesture.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace hpvr::quest::texture_pan {

inline constexpr std::uint32_t kPolyFlagAutoUPan = 0x00000200U;  // PF_AutoUPan (Texture.bAutoUPan, bit 9)
inline constexpr std::uint32_t kPolyFlagAutoVPan = 0x00000400U;  // PF_AutoVPan (Texture.bAutoVPan, bit 10)
inline constexpr float kTexelsPerSecondPerSpeed = 35.0F;

struct ZonePan {
    std::int32_t actor_reference{};
    float u_speed{1};  // ZoneInfo defaults: TexUPanSpeed = TexVPanSpeed = 1
    float v_speed{1};
};

[[nodiscard]] inline bool AutoPanned(std::uint32_t polygon_flags) {
    return (polygon_flags & (kPolyFlagAutoUPan | kPolyFlagAutoVPan)) != 0;
}

// UV offset for a surface of `texture_width` x `texture_height` texels at `seconds`.
[[nodiscard]] inline std::array<float, 2> Offset(std::uint32_t polygon_flags, const ZonePan& zone, double seconds,
                                                 float texture_width, float texture_height) {
    std::array<float, 2> result{};
    if (!std::isfinite(seconds) || texture_width < 1 || texture_height < 1) return result;
    const auto axis = [&](float speed, float size) {
        if (!std::isfinite(speed)) return 0.0F;
        const double texels = seconds * static_cast<double>(kTexelsPerSecondPerSpeed) * static_cast<double>(speed);
        const double wrapped = std::fmod(texels, static_cast<double>(size));
        return static_cast<float>((wrapped < 0 ? wrapped + size : wrapped) / size);
    };
    if (polygon_flags & kPolyFlagAutoUPan) result[0] = axis(zone.u_speed, texture_width);
    if (polygon_flags & kPolyFlagAutoVPan) result[1] = axis(zone.v_speed, texture_height);
    return result;
}

// Every ZoneInfo / SkyZoneInfo / WaterZone in a map with its pan speeds.
[[nodiscard]] inline std::vector<ZonePan> ZonesFromCensus(const wand::Hp1ActorVisualCensus& census) {
    std::vector<ZonePan> zones;
    if (census.status != wand::Hp1ProfileStatus::ok) return zones;
    for (const auto& actor : census.actors) {
        std::string name = actor.qualified_class_name;
        for (auto& c : name) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
        if (!name.ends_with("zoneinfo") && !name.ends_with("zone")) continue;
        ZonePan zone;
        zone.actor_reference = actor.actor_reference;
        for (const auto& p : actor.serialized_properties) {
            std::string key = p.name;
            for (auto& c : key) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
            if (p.value.size() != 4 || (key != "texupanspeed" && key != "texvpanspeed")) continue;
            const float value = std::bit_cast<float>(std::uint32_t(p.value[0]) | (std::uint32_t(p.value[1]) << 8U) |
                (std::uint32_t(p.value[2]) << 16U) | (std::uint32_t(p.value[3]) << 24U));
            if (!std::isfinite(value)) continue;
            (key == "texupanspeed" ? zone.u_speed : zone.v_speed) = std::clamp(value, -64.0F, 64.0F);
        }
        zones.push_back(zone);
    }
    return zones;
}

[[nodiscard]] inline std::optional<ZonePan> FindZone(const std::vector<ZonePan>& zones, std::int32_t actor_reference) {
    for (const auto& zone : zones) if (zone.actor_reference == actor_reference) return zone;
    return std::nullopt;
}

}  // namespace hpvr::quest::texture_pan
