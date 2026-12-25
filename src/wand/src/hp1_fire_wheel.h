#pragma once
// The retail rule of SPARK_Wheel (26), the spark of the potion cauldrons' puffs
// (HPParticle.u spin, SpinV, SpinO, SpinG), as Fire.dll computes it. A wheel spark writes no
// heat itself: every step it releases one moving spark (heat, position, B = life in steps, its
// own angle, D = turn rate) and advances its angle by C. A moving spark writes its heat, then
// steps one texel along sin/cos of its angle with that probability, and turns by D * 16 / 65536 rev.
// The whole buffer is then averaged and cooled by RenderHeat. Checked step by step against the
// retail code.
#include "hp1_fire_texture.h"

#include <cmath>
#include <numeric>

namespace hpvr::wand::detail {

inline constexpr std::uint8_t kSparkWheel = 26, kSparkWheelMover = 39;
inline constexpr std::size_t kWheelSparkLimit = 1024;

// Cooling of the retail table: clamp(sum / 4 + 1 - (255 - RenderHeat) / 16), truncated.
[[nodiscard]] inline std::uint8_t WheelCooled(std::size_t sum, std::uint8_t render_heat) noexcept {
    const float value = static_cast<float>(sum) * 0.25F + 1.0F - static_cast<float>(255 - render_heat) * 0.0625F;
    return static_cast<std::uint8_t>(std::clamp(value, 0.0F, 255.0F));
}
// sin over 256 steps in -127..127 (cos: angle + 64).
[[nodiscard]] inline int WheelSine(std::uint8_t angle) noexcept {
    return static_cast<int>(std::nearbyint(std::sin(static_cast<double>(angle) * (6.2831854820251465 / 256.0)) * 127.44999694824219 + 127.5)) - 128;
}

[[nodiscard]] inline bool IsWheelFire(const FireSource& source) noexcept {
    return !source.sparks.empty() && !source.rising &&
        std::all_of(source.sparks.begin(), source.sparks.end(), [](const FireSpark& s) { return s.type == kSparkWheel; });
}

// `random()` returns 32 random bits; the low seven decide a step. Retail deletes a spark by moving
// the last one into its slot, where that one waits a step; the list order then never repeats, so a
// loop (kOrdered) closes the gap instead and loses only that wait.
template <class Random, bool kOrdered = false>
class WheelFire {
public:
    WheelFire(const FireSource& source, std::size_t spark_limit, Random random)
        : width_(source.width), height_(source.height), limit_(std::min(spark_limit, kWheelSparkLimit)),
          sparks_(source.sparks), heat_(width_ * height_), scratch_(width_ * height_), random_(std::move(random)) {
        for (std::size_t i = 0; i < cooled_.size(); ++i) cooled_[i] = WheelCooled(i, source.render_heat);
        for (std::size_t i = 0; i < sine_.size(); ++i) sine_[i] = WheelSine(static_cast<std::uint8_t>(i));
        sparks_.reserve(std::max(limit_, sparks_.size()));
    }
    void Step() {
        for (std::size_t i = 0; i < sparks_.size(); ++i) {  // sparks released in this step move in it too
            if (sparks_[i].type == kSparkWheel) {
                const auto wheel = sparks_[i];
                if (sparks_.size() < limit_)
                    sparks_.push_back({kSparkWheelMover, wheel.heat, wheel.x, wheel.y, 0, wheel.a, wheel.b, wheel.d});
                sparks_[i].a = static_cast<std::uint8_t>(wheel.a + wheel.c);
                continue;
            }
            auto& s = sparks_[i];
            s.c = static_cast<std::uint8_t>(s.c - 1);
            if (s.c == 255) {
                if constexpr (kOrdered) sparks_.erase(sparks_.begin() + static_cast<std::ptrdiff_t>(i--));
                else { s = sparks_.back(); sparks_.pop_back(); }
                continue;
            }
            heat_[std::size_t(s.y) * width_ + s.x] = s.heat;
            const int across = sine_[static_cast<std::uint8_t>(s.b + 64)], down = sine_[s.b];
            const auto angle = static_cast<std::uint16_t>((s.b << 8) + s.a + (s.d << 4));
            s.a = static_cast<std::uint8_t>(angle); s.b = static_cast<std::uint8_t>(angle >> 8);
            Move(s.x, across, width_); Move(s.y, down, height_);
        }
        for (std::size_t y = 0; y < height_; ++y) {
            const auto* row = heat_.data() + y * width_;
            const auto* below = heat_.data() + ((y + 1) & (height_ - 1)) * width_;
            for (std::size_t x = 0; x < width_; ++x)
                scratch_[y * width_ + x] = cooled_[std::size_t(row[(x + width_ - 1) & (width_ - 1)]) + row[x] + row[(x + 1) & (width_ - 1)] + below[x]];
        }
        heat_.swap(scratch_);
    }
    [[nodiscard]] const std::vector<std::uint8_t>& heat() const noexcept { return heat_; }
    [[nodiscard]] const std::vector<FireSpark>& sparks() const noexcept { return sparks_; }
    [[nodiscard]] Random& random() noexcept { return random_; }

private:
    void Move(std::uint8_t& at, int speed, std::size_t size) {
        const int roll = static_cast<int>(random_() & 127U);
        if (roll < std::abs(speed)) at = static_cast<std::uint8_t>((at + (speed < 0 ? -1 : 1)) & (static_cast<int>(size) - 1));
    }
    std::size_t width_, height_, limit_;
    std::vector<FireSpark> sparks_;
    std::vector<std::uint8_t> heat_, scratch_;
    std::array<std::uint8_t, 1021> cooled_{};
    std::array<int, 256> sine_{};
    Random random_;
};

// Random bits for a loop: they depend only on the step inside the loop, so the whole simulation
// settles into a cycle of that length and the last image runs into the first one by itself.
// One short loop is one throw of the dice, 10 % too dim or too bright at worst. This start was picked for the
// four cauldron textures: their loops have the mean heat and spread of a long retail run (within 2 %).
inline constexpr std::uint32_t kWheelLoopSeed = 2753;
struct LoopRandom {
    std::uint32_t state{1};
    void Begin(std::uint32_t step) noexcept { state = (step + kWheelLoopSeed) * 0x9E3779B9U; }
    std::uint32_t operator()() noexcept {
        state ^= state << 13U; state ^= state >> 17U; state ^= state << 5U;
        return state >> 11U;
    }
};

// Steps after which every wheel points the same way again.
[[nodiscard]] inline std::uint32_t WheelPeriod(const FireSource& source) noexcept {
    std::uint32_t period = 1;
    for (const auto& s : source.sparks) period = std::lcm(period, 256U / std::gcd(256U, std::uint32_t(s.c)));
    return period;
}

// UTexture::Tick runs a FireTexture at most MaxFrameRate times a second (0: every game frame, taken as 60).
[[nodiscard]] inline float WheelFrameRate(float maximum_rate) noexcept {
    return maximum_rate > 0.0F ? std::clamp(maximum_rate, 0.1F, 60.0F) : 60.0F;
}

// The retail textures turn once in 16 steps; two turns leave room for different streaks.
inline constexpr std::uint32_t kWheelLoopMinimum = 32, kWheelLoopMaximum = 64;

// One image (palette indices) per engine step of a loop, or nothing when the source is no wheel fire.
[[nodiscard]] inline std::vector<std::vector<std::uint8_t>> SimulateWheelLoop(const FireSource& source, std::size_t spark_limit) {
    std::vector<std::vector<std::uint8_t>> result;
    if (!IsWheelFire(source) || source.width < 2 || source.height < 2 || (source.width & (source.width - 1U)) ||
        (source.height & (source.height - 1U)) || source.width > 256 || source.height > 256 ||
        std::any_of(source.sparks.begin(), source.sparks.end(), [&](const FireSpark& s) { return s.x >= source.width || s.y >= source.height; }))
        return result;
    std::uint32_t frames = WheelPeriod(source);
    while (frames < kWheelLoopMinimum) frames *= 2;
    if (frames > kWheelLoopMaximum) return result;
    WheelFire<LoopRandom, true> fire(source, spark_limit, {});
    std::vector<std::vector<std::uint8_t>> previous;
    for (std::uint32_t loop = 0; loop < 1024 / frames; ++loop) {
        previous.swap(result);
        result.clear();
        for (std::uint32_t step = 0; step < frames; ++step) {
            fire.random().Begin(step);
            fire.Step();
            result.push_back(fire.heat());
        }
        if (result == previous) return result;  // settled: every later loop is the same again
    }
    return {};
}

}  // namespace hpvr::wand::detail
