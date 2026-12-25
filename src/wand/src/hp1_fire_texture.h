#pragma once
// Fire.FireTexture has no authored pixels: its package data is a palette, a heat
// setting and a list of sparks, and the engine grows the picture from them every frame. This is an
// independent, deterministic version of that well-known heat-buffer effect: sparks write heat, each
// texel then takes the mean of itself, its two neighbours and the texel below, cooled by an amount
// set by RenderHeat, and a rising fire moves one row up per step. The result is a short looped
// flipbook in palette indices, prepared on the CPU.
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace hpvr::wand::detail {

struct FireSpark {
    std::uint8_t type{}, heat{}, x{}, y{}, a{}, b{}, c{}, d{};
};
struct FireSource {
    std::uint32_t width{}, height{};  // powers of two
    std::uint8_t render_heat{};
    bool rising{};
    std::vector<FireSpark> sparks;
};

// Heat lost per step. RenderHeat 255 keeps a fire hot longest; the slope is the one that lets the
// HP1 furnace, fireplace and torch sparks fill their textures the way their surfaces frame them.
[[nodiscard]] inline float FireCooling(std::uint8_t render_heat) noexcept {
    return std::max(0.25F, static_cast<float>(255 - render_heat) / 16.0F - 1.0F);
}

// `frames` images of width*height palette indices, `steps_per_frame` engine steps apart. The first
// images blend out of the ones after the last, so frame N-1 runs into frame 0 without a jump.
[[nodiscard]] inline std::vector<std::vector<std::uint8_t>> SimulateFire(
    const FireSource& source, std::uint32_t frames, std::uint32_t steps_per_frame, std::uint32_t warm_up_steps) {
    std::vector<std::vector<std::uint8_t>> result;
    const std::size_t width = source.width, height = source.height;
    if (!frames || !steps_per_frame || width < 2 || height < 2 || (width & (width - 1U)) || (height & (height - 1U))) return result;
    std::array<std::uint8_t, 1021> cooled{};
    const float cooling = FireCooling(source.render_heat);
    for (std::size_t i = 0; i < cooled.size(); ++i)
        cooled[i] = static_cast<std::uint8_t>(std::clamp(static_cast<float>(i) * 0.25F - cooling, 0.0F, 255.0F));
    std::uint32_t random = 0x9E3779B9U;
    const auto next = [&random] {
        random ^= random << 13U; random ^= random >> 17U; random ^= random << 5U;
        return static_cast<std::uint8_t>(random >> 11U);
    };
    std::vector<std::uint8_t> heat(width * height), scratch(width * height);
    const auto put = [&](std::size_t x, std::size_t y, std::uint8_t value) { heat[(y & (height - 1U)) * width + (x & (width - 1U))] = value; };
    const auto step = [&] {
        for (const auto& spark : source.sparks) {
            const auto jitter = [&](std::uint8_t range) { return static_cast<std::size_t>(next()) * (std::size_t(range) + 1U) / 256U; };
            switch (spark.type) {
                case 1: put(spark.x + jitter(spark.a), spark.y + jitter(spark.b), spark.heat); break;  // sparkle inside an area
                case 3: put(spark.x, spark.y, (next() & 1U) ? spark.heat : std::uint8_t{0}); break;    // on/off signal
                default: put(spark.x, spark.y, next()); break;                                         // burning point
            }
        }
        for (std::size_t y = 0; y < height; ++y) {
            const auto* row = heat.data() + y * width;
            const auto* below = heat.data() + ((y + 1U) & (height - 1U)) * width;
            auto* target = scratch.data() + (source.rising ? (y + height - 1U) & (height - 1U) : y) * width;
            for (std::size_t x = 0; x < width; ++x)
                target[x] = cooled[std::size_t(row[(x + width - 1U) & (width - 1U)]) + row[x] + row[(x + 1U) & (width - 1U)] + below[x]];
        }
        heat.swap(scratch);
    };
    for (std::uint32_t i = 0; i < warm_up_steps; ++i) step();
    const std::uint32_t blend = std::min(frames / 2U, 3U);
    result.reserve(frames);
    for (std::uint32_t frame = 0; frame < frames + blend; ++frame) {
        for (std::uint32_t i = 0; i < steps_per_frame; ++i) step();
        if (frame < frames) { result.push_back(heat); continue; }
        auto& first = result[frame - frames];
        const std::uint32_t weight = frame - frames + 1U;  // share of the original frame grows
        for (std::size_t i = 0; i < first.size(); ++i)
            first[i] = static_cast<std::uint8_t>((first[i] * weight + heat[i] * (blend + 1U - weight)) / (blend + 1U));
    }
    return result;
}

}  // namespace hpvr::wand::detail
