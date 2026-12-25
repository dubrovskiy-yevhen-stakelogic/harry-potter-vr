#pragma once

// Light map tiles that change at run time. UE1 merges a surface's static lights once and
// then adds, every frame, the lights that cannot be cached: Engine.TriggerLight (ramped by scripts),
// animated LightTypes (pulse, flicker, ...) and the wavering LightEffects. The tiles those lights
// touch are prepared at load time from the owned map (same texels as the cook) and merged here on the
// CPU; the renderer uploads a tile again only when it changed.

#include "hpvr/hp1_gesture.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace hpvr::wand {

struct Hp1DynamicLight {
    std::int32_t actor_reference{};
    bool trigger{};               // Engine.TriggerLight: the caller supplies its ramp
    bool dark{};
    std::uint8_t type{1}, effect{}, period{32}, phase{};
    std::array<float, 3> color{};  // this port's lighting units at full shade
    std::array<float, 3> retail{}; // the engine's light map units (1 = 127)
};
struct Hp1DynamicTileLight {
    std::uint32_t light{};             // index into Hp1DynamicLightmaps::lights
    std::vector<float> shade, retail;  // per texel, shadow bits included
    std::vector<float> wave;           // SlowWave: distance/64, Interference: angle; in turns
};
struct Hp1DynamicTile {
    std::uint32_t x{}, y{}, width{}, height{};  // atlas rectangle without its one-texel gutter
    std::array<float, 3> centre_unreal{};
    std::vector<std::array<float, 3>> base;     // ambient and static positive lights
    std::vector<std::array<float, 3>> retail_positive, retail_static;  // only on tiles with dark lights
    std::vector<Hp1DynamicTileLight> lights;    // in the surface's list order
    bool wavering{};                            // has per-texel noise or a travelling wave
};
struct Hp1DynamicLightmaps {
    Hp1ProfileStatus status{Hp1ProfileStatus::invalid_profile};
    std::string error;
    std::vector<Hp1DynamicLight> lights;
    std::vector<Hp1DynamicTile> tiles;
    std::size_t texels{};
};

// Expects the atlas the cook (or the load-time preparation) of the same map produced.
[[nodiscard]] Hp1DynamicLightmaps prepare_hp1_dynamic_lightmaps(
    const std::filesystem::path& map_package, std::uint32_t maximum_triangle_count,
    std::uint32_t atlas_width, std::uint32_t atlas_height);

namespace dynamic_lightmap {

inline constexpr float kStepsPerSecond = 20.0F;  // the engine redraws the noise every frame
inline constexpr float kPi2 = 6.28318530718F;

[[nodiscard]] inline std::uint32_t Hash(std::uint32_t value) noexcept {
    value ^= value >> 16U; value *= 0x7feb352dU; value ^= value >> 15U; value *= 0x846ca68bU;
    return value ^ (value >> 16U);
}
[[nodiscard]] inline float Random(std::uint32_t value) noexcept {
    return static_cast<float>(Hash(value) & 0xFFFFU) / 65535.0F;
}

// LightType: the factor on LightBrightness at a noise step. LevelTime runs 35 ticks a second.
[[nodiscard]] inline float TypeLevel(const Hp1DynamicLight& light, double seconds, std::uint32_t step) noexcept {
    const double period = std::max<int>(light.period, 1);
    const auto sine = [&] {
        return static_cast<float>(std::sin(double(kPi2) * std::fmod(35.0 * seconds / period + light.phase / 256.0, 1.0)));
    };
    switch (light.type) {
        case 2: return 0.6F + 0.39F * sine();                                                    // LT_Pulse
        case 3: return (static_cast<std::int64_t>(seconds * 35.0 * 65536.0 / (light.period + 1.0) + light.phase * 256.0) & 1) ? 0.0F : 1.0F;  // LT_Blink
        case 4: { const float r = Random(step * 977U + std::uint32_t(light.actor_reference)); return r < 0.5F ? 0.0F : r; }  // LT_Flicker
        case 5: return (step & 1U) ? 0.0F : 1.0F;                                                // LT_Strobe
        case 7: return 0.9F + 0.09F * sine();                                                    // LT_SubtlePulse
        default: return 1.0F;
    }
}
[[nodiscard]] constexpr bool TypeAnimates(std::uint8_t type) noexcept {
    return type == 2 || type == 3 || type == 4 || type == 5 || type == 7;
}
[[nodiscard]] constexpr bool EffectAnimates(std::uint8_t effect) noexcept {
    return effect == 1 || effect == 2 || effect == 3 || effect == 5 || effect == 16;
}
// LightEffect: the factor on one texel's shade.
[[nodiscard]] inline float EffectLevel(const Hp1DynamicLight& light, float wave, std::uint32_t texel,
                                       double seconds, std::uint32_t step) noexcept {
    const auto travel = [&] {
        return static_cast<float>(std::fmod(16.0 * seconds / std::max<int>(light.period, 1), 1.0)) + light.phase / 256.0F;
    };
    switch (light.effect) {
        case 1: return 0.95F + 0.05F * Random(step * 7919U + texel);                             // LE_TorchWaver
        case 2: return 0.8F + 0.2F * Random(step * 7919U + texel);                               // LE_FireWaver
        case 3: {                                                                                // LE_WateryShimmer
            const float a = Random((step / 4U) * 7919U + texel), b = Random((step / 4U + 1U) * 7919U + texel);
            return 0.6F + 0.4F * (a + (b - a) * static_cast<float>(step % 4U) * 0.25F);
        }
        case 5: return 0.7F + 0.3F * std::sin(kPi2 * (wave - travel()));                         // LE_SlowWave
        case 16: return 0.5F + 0.5F * std::sin(kPi2 * (wave + travel()));                        // LE_Interference
        default: return 1.0F;
    }
}

[[nodiscard]] inline std::uint8_t EncodeSrgb(float value) noexcept {
    static const auto table = [] {
        std::array<std::uint8_t, 4097> result{};
        for (std::size_t i = 0; i < result.size(); ++i) {
            const float v = static_cast<float>(i) / 4096.0F;
            result[i] = static_cast<std::uint8_t>(std::lround(255.0F *
                (v <= 0.0031308F ? v * 12.92F : 1.055F * std::pow(v, 1.0F / 2.4F) - 0.055F)));
        }
        return result;
    }();
    return table[static_cast<std::size_t>(std::clamp(value, 0.0F, 1.0F) * 4096.0F + 0.5F)];
}

// Writes (width+2)*(height+2) RGBA texels, gutter included. `levels` holds TypeLevel times the ramp
// of a TriggerLight for every light; the stored value is lighting/2, alpha 128 (hp1_lightmap_baker.h).
inline void MergeTile(const Hp1DynamicTile& tile, const std::vector<Hp1DynamicLight>& lights,
                      const std::vector<float>& levels, double seconds, std::uint32_t step, std::uint8_t* rgba) {
    const std::size_t pitch = (std::size_t(tile.width) + 2U) * 4U;
    const bool dark = !tile.retail_positive.empty();
    for (std::uint32_t y = 0; y < tile.height; ++y)
        for (std::uint32_t x = 0; x < tile.width; ++x) {
            const std::size_t i = std::size_t(y) * tile.width + x;
            auto value = tile.base[i];
            auto positive = dark ? tile.retail_positive[i] : std::array<float, 3>{};
            auto merged = dark ? tile.retail_static[i] : std::array<float, 3>{};
            for (const auto& entry : tile.lights) {
                const auto& light = lights[entry.light];
                float level = levels[entry.light];
                if (!(level > 0.0F) || !(entry.retail[i] > 0.0F)) continue;
                level *= EffectLevel(light, entry.wave.empty() ? 0.0F : entry.wave[i],
                                     static_cast<std::uint32_t>(i) + entry.light * 4099U, seconds, step);
                for (std::size_t c = 0; c < 3; ++c) {
                    if (dark) {
                        const float add = std::min(1.0F, light.retail[c] * entry.retail[i] * level);
                        merged[c] = light.dark ? std::max(0.0F, merged[c] - add) : std::min(1.0F, merged[c] + add);
                        if (!light.dark) positive[c] = std::min(1.0F, positive[c] + add);
                    }
                    if (!light.dark) value[c] += light.color[c] * entry.shade[i] * level;
                }
            }
            std::uint8_t* out = rgba + (y + 1U) * pitch + (std::size_t(x) + 1U) * 4U;
            for (std::size_t c = 0; c < 3; ++c) {
                if (dark && merged[c] < positive[c])
                    value[c] *= std::pow(merged[c] / positive[c], 2.2F / 0.92F);
                out[c] = EncodeSrgb(value[c] * 0.5F);
            }
            out[3] = 128;
        }
    for (std::uint32_t y = 1; y <= tile.height; ++y) {
        std::uint8_t* row = rgba + y * pitch;
        std::copy_n(row + 4, 4, row);
        std::copy_n(row + std::size_t(tile.width) * 4U, 4, row + (std::size_t(tile.width) + 1U) * 4U);
    }
    std::copy_n(rgba + pitch, pitch, rgba);
    std::copy_n(rgba + tile.height * pitch, pitch, rgba + (std::size_t(tile.height) + 1U) * pitch);
}

}  // namespace dynamic_lightmap
}  // namespace hpvr::wand
