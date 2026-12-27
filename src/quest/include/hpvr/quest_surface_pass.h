#pragma once

// UE1 surface styles of the world BSP and of the mover brushes: which faces leave the
// opaque pass for the blended one, how auto-panned / unlit faces are marked for the shader, and the
// constants shaders/hogwarts.* use. Pure data, shared by the cooker, the runtime and the tests.
//
// UE1 blending (public UE1 renderer behaviour): PF_Translucent = source + destination*(1-source),
// PF_Modulated = 2*source*destination, translucent wins when both are set, neither writes depth.
// Both are commutative among themselves, so the pass needs no back-to-front sorting.

#include "hpvr/quest_texture_pan.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

namespace hpvr::quest::surface_pass {

inline constexpr std::uint32_t kInvisible = 0x00000001U, kTranslucent = 0x00000004U, kModulated = 0x00000040U;
inline constexpr std::uint32_t kTwoSided = 0x00000100U, kUnlit = 0x00400000U;
inline constexpr std::uint32_t kAutoPan = texture_pan::kPolyFlagAutoUPan | texture_pan::kPolyFlagAutoVPan;
// Port-reserved bits (retail PF_* above 0x00FFFFFF never reach the renderer).
inline constexpr std::uint32_t kFlipbook = 0x01000000U;   // texture_layer is the first of eight fire frames
inline constexpr std::uint32_t kWet = 0x02000000U;        // Fire.WetTexture: rippled texture coordinates
inline constexpr std::uint32_t kMirror = 0x04000000U;     // planar mirror surface
inline constexpr std::uint32_t kSky = 0x08000000U;        // eye-relative sky room
inline constexpr std::uint32_t kPortReserved = 0xFC000000U;
inline constexpr std::uint32_t kRawTexel = 0x80000000U;   // GPU copy only: PF_Unlit, texel without light
inline constexpr float kFlipbookFramesPerSecond = 12.0F;
inline constexpr unsigned kFlipbookFrames = 8U;
// Pan speeds travel in packed_light as two signed 16-bit counts of 1/2048 texture (256 texels) per
// second; the shared clock wraps after 2048 s, where every speed has covered whole textures.
inline constexpr float kPanUnitsPerTexture = 2048.0F;
inline constexpr double kClockPeriodSeconds = 2048.0;

enum class Blend { opaque, modulated, translucent };

[[nodiscard]] constexpr Blend BlendOf(std::uint32_t flags) {
    if (flags & (kInvisible | kMirror)) return Blend::opaque;
    if (flags & kTranslucent) return Blend::translucent;
    if (flags & kModulated) return Blend::modulated;
    return Blend::opaque;
}

// Retail PolyFlags use the high bits for editor/portal state (PF_Portal 0x04000000 on every pool,
// PF_Mirrored 0x08000000, PF_FlatShaded 0x40000000). They collide with the port's own markers.
[[nodiscard]] constexpr std::uint32_t StripRetailHighBits(std::uint32_t flags, bool sky) {
    return (flags & ~kPortReserved) | (sky ? kSky : 0U);
}

// The Mirror of Erised: a PF_Mirrored face reflects its room (Lev4_Sneak2); the invisible PF_Portal
// faces of Lev5_Final are the two ends of a warp zone view and keep PF_Invisible for everybody else.
[[nodiscard]] constexpr std::uint32_t ErisedMirrorBit(std::uint32_t retail_flags) {
    if (retail_flags & kInvisible) return (retail_flags & 0x04000000U) ? kMirror : 0U;
    return (retail_flags & 0x08000000U) ? kMirror : 0U;
}

[[nodiscard]] inline std::uint32_t PackPan(std::uint32_t flags, const texture_pan::ZonePan& zone) {
    const auto units = [](float speed) {
        const float value = speed * texture_pan::kTexelsPerSecondPerSpeed * (kPanUnitsPerTexture / 256.0F);
        return static_cast<std::uint32_t>(static_cast<std::uint16_t>(static_cast<std::int16_t>(
            std::lround(std::clamp(std::isfinite(value) ? value : 0.0F, -32767.0F, 32767.0F)))));
    };
    return ((flags & texture_pan::kPolyFlagAutoUPan) ? units(zone.u_speed) : 0U) |
           (((flags & texture_pan::kPolyFlagAutoVPan) ? units(zone.v_speed) : 0U) << 16U);
}

// Same arithmetic as hogwarts.vert.
[[nodiscard]] inline std::array<float, 2> PanOffset(std::uint32_t packed, double seconds) {
    const double clock = std::fmod(std::max(0.0, seconds), kClockPeriodSeconds);
    const auto axis = [&](std::uint32_t bits) {
        return static_cast<float>(double(static_cast<std::int16_t>(static_cast<std::uint16_t>(bits & 0xFFFFU))) / kPanUnitsPerTexture * clock);
    };
    return {axis(packed), axis(packed >> 16U)};
}

struct DrawRange { std::uint32_t first = 0, count = 0; };
struct DoorBlend { std::uint32_t door = 0; DrawRange modulated, translucent; };

template <class Vertex>
struct Pass {
    std::vector<Vertex> vertices;           // blended copies; two-sided faces carry their back as well
    DrawRange modulated, translucent, sky;  // world, world, eye-relative sky sheets
    std::vector<DoorBlend> doors;
    [[nodiscard]] bool empty() const { return vertices.empty(); }
};

// Flags of one uploaded vertex. World and mover faces keep the style bits; every other mesh drops
// the ones the shader would misread. Blended faces are hidden here and drawn from the pass buffer.
[[nodiscard]] constexpr std::uint32_t GpuFlags(std::uint32_t flags, bool world, bool mover, bool has_lightmap) {
    if (!world && !mover) return flags & ~(kFlipbook | kWet | kAutoPan | kRawTexel | kTranslucent);
    flags &= ~kRawTexel;
    // UE1 draws a BSP face without a light map as the plain texel; that is what PF_Unlit produces.
    if ((flags & kUnlit) != 0U || (world && !has_lightmap)) flags |= kRawTexel;
    if (!world || (!has_lightmap && (flags & kRawTexel) == 0U)) flags &= ~kAutoPan;
    return flags;
}

// Same test as Build's `sky` range: such maps draw the sky room before the world only.
template <class Vertex>
[[nodiscard]] bool HasSkySheets(std::span<const Vertex> world) {
    for (std::size_t i = 0; i + 2 < world.size(); i += 3)
        if ((world[i].polygon_flags & kSky) != 0U && BlendOf(world[i].polygon_flags) == Blend::translucent) return true;
    return false;
}

template <class Vertex, class Door>
[[nodiscard]] Pass<Vertex> Build(std::span<const Vertex> vertices, std::uint32_t world_count, std::span<const Door> doors) {
    Pass<Vertex> pass;
    const auto collect = [&](std::size_t first, std::size_t count, bool world, Blend wanted, bool sky) {
        DrawRange range{static_cast<std::uint32_t>(pass.vertices.size()), 0};
        const auto end = std::min(first + count / 3 * 3, vertices.size());
        for (std::size_t i = first; i + 2 < end; i += 3) {
            const auto flags = vertices[i].polygon_flags;
            if (BlendOf(flags) != wanted || ((flags & kSky) != 0U) != sky) continue;
            std::array<Vertex, 3> copy{vertices[i], vertices[i + 1], vertices[i + 2]};
            for (auto& v : copy) v.polygon_flags = GpuFlags(v.polygon_flags, world, !world, v.has_lightmap != 0);
            pass.vertices.insert(pass.vertices.end(), copy.begin(), copy.end());
            if (flags & kTwoSided) { std::swap(copy[1], copy[2]); pass.vertices.insert(pass.vertices.end(), copy.begin(), copy.end()); }
        }
        range.count = static_cast<std::uint32_t>(pass.vertices.size()) - range.first;
        return range;
    };
    pass.modulated = collect(0, world_count, true, Blend::modulated, false);
    pass.translucent = collect(0, world_count, true, Blend::translucent, false);
    pass.sky = collect(0, world_count, true, Blend::translucent, true);
    for (std::size_t d = 0; d < doors.size(); ++d) {
        if (doors[d].collision_only) continue;
        DoorBlend entry{static_cast<std::uint32_t>(d), collect(doors[d].first_vertex, doors[d].vertex_count, false, Blend::modulated, false), {}};
        entry.translucent = collect(doors[d].first_vertex, doors[d].vertex_count, false, Blend::translucent, false);
        if (entry.modulated.count || entry.translucent.count) pass.doors.push_back(entry);
    }
    return pass;
}

}  // namespace hpvr::quest::surface_pass
