#pragma once

// ZoneInfo reverb as retail plays it. Default.ini switches UseReverb on, and
// UGalaxyAudioSubsystem::Update (GalaxyAudio driver, disassembled from the owned Galaxy.dll) hands the
// view actor's zone to glxSetSampleReverb while bReverbZone is set:
//   volume MasterGain/255, damping CutoffHz (0..44100), six taps of Delay*0.002 s (0.001..0.34) and
//   Gain/255 (0.001..0.999).
// The driver runs three all-pass stages in series. A stage has one damped delay line per channel:
// taps 0, 2, 4 on the left, 1, 3, 5 on the right. The input is half the sum of the dry sample and the
// OTHER channel of the previous output. Sounds are sent at 127/128; music is never sent.
// Portable; Configure() before the stream starts, Select() from the game thread, Process() on the
// audio thread.

#include "hpvr/hp1_gesture.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string_view>
#include <vector>

namespace hpvr::quest::reverb {

struct Preset {
    float volume{}, cutoff_hz{};
    std::array<float, 6> delay_seconds{}, gain{};
    friend bool operator==(const Preset&, const Preset&) = default;
};

// ZoneInfo class defaults (owned Engine.u): MasterGain 100, CutoffHz 6000, Delay 20 34, Gain 150 70.
[[nodiscard]] inline Preset MakePreset(int master = 100, int cutoff = 6000,
    std::array<int, 6> delay = {20, 34, 0, 0, 0, 0}, std::array<int, 6> gain = {150, 70, 0, 0, 0, 0}) {
    Preset p;
    p.volume = static_cast<float>(master) / 255.0F;
    p.cutoff_hz = static_cast<float>(std::clamp(cutoff, 0, 44100));
    for (std::size_t i = 0; i < 6; ++i) {
        p.delay_seconds[i] = std::clamp(static_cast<float>(delay[i]) * 0.002F, 0.001F, 0.34F);
        p.gain[i] = std::clamp(static_cast<float>(gain[i]) / 255.0F, 0.001F, 0.999F);
    }
    return p;
}

// The presets of a level and which one each BSP zone uses (-1: dry).
struct ZoneTable {
    std::vector<Preset> presets;
    std::vector<int> by_zone;
};
[[nodiscard]] inline bool EqualName(std::string_view a, std::string_view b) {
    return std::ranges::equal(a, b, [](char x, char y) {
        const auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + ('a' - 'A')) : c; };
        return lower(x) == lower(y);
    });
}
[[nodiscard]] inline bool IsReverbZone(const wand::Hp1ActorVisual& actor) {
    return std::ranges::any_of(actor.serialized_properties, [](const auto& p) {
        return p.boolean_value_serialized && p.boolean_value && EqualName(p.name, "bReverbZone"); });
}
[[nodiscard]] inline Preset ZonePreset(const wand::Hp1ActorVisual& actor) {
    int master = 100, cutoff = 6000;
    std::array<int, 6> delay{20, 34, 0, 0, 0, 0}, gain{150, 70, 0, 0, 0, 0};
    for (const auto& p : actor.serialized_properties) {
        const auto index = static_cast<std::size_t>(std::max<std::int64_t>(p.array_index, 0));
        if (p.value.size() == 1) {
            const int value = p.value.front();
            if (EqualName(p.name, "MasterGain")) master = value;
            else if (index < 6 && EqualName(p.name, "Delay")) delay[index] = value;
            else if (index < 6 && EqualName(p.name, "Gain")) gain[index] = value;
        } else if (p.value.size() == 4 && EqualName(p.name, "CutoffHz")) {
            std::int32_t value = 0;
            std::memcpy(&value, p.value.data(), 4);
            cutoff = value;
        }
    }
    return MakePreset(master, cutoff, delay, gain);
}
// zone_actor_references: Hp1BspTopology::zone_actor_references.
[[nodiscard]] inline ZoneTable LoadZones(const std::vector<std::int32_t>& zone_actor_references,
    const wand::Hp1ActorVisualCensus& census) {
    ZoneTable table;
    table.by_zone.assign(zone_actor_references.size(), -1);
    for (std::size_t zone = 0; zone < zone_actor_references.size(); ++zone) {
        const auto actor = std::ranges::find(census.actors, zone_actor_references[zone], &wand::Hp1ActorVisual::actor_reference);
        if (actor == census.actors.end() || !IsReverbZone(*actor)) continue;
        const auto preset = ZonePreset(*actor);
        if (!(preset.volume > 0)) continue;  // glxSetSampleReverb with no volume switches it off
        const auto known = std::ranges::find(table.presets, preset);
        table.by_zone[zone] = static_cast<int>(known - table.presets.begin());
        if (known == table.presets.end()) table.presets.push_back(preset);
    }
    return table;
}

class Processor {
public:
    static constexpr float kSampleRate = 48000.0F;

    void Configure(std::vector<Preset> presets) {  // no stream yet
        presets_ = std::move(presets);
        lines_.assign(presets_.empty() ? 0 : kLine * 6, 0.0F);
        selected_.store(-1, std::memory_order_relaxed);
        active_ = -1;
        mix_ = 0;
    }
    void Select(int preset) { selected_.store(preset, std::memory_order_relaxed); }
    [[nodiscard]] int selected() const { return selected_.load(std::memory_order_relaxed); }

    // Adds the wet signal of `dry` to left and right.
    void Process(float dry, float& left, float& right) {
        if (lines_.empty()) return;
        const int wanted = selected_.load(std::memory_order_relaxed);
        if (wanted != active_ && mix_ <= 0) Activate(wanted);
        if (active_ < 0) return;
        // The driver switches at once; five milliseconds keep the hand-off free of a click.
        mix_ = std::clamp(mix_ + (wanted == active_ ? kRamp : -kRamp), 0.0F, 1.0F);
        constexpr float kSend = 127.0F / 128.0F, kNoDenormals = 1e-9F;
        std::array<float, 2> x{(dry * kSend + last_[1]) * 0.5F + kNoDenormals, (dry * kSend + last_[0]) * 0.5F + kNoDenormals};
        for (std::size_t tap = 0; tap < 6; ++tap) {
            auto* line = lines_.data() + tap * kLine;
            auto& signal = x[tap & 1U];
            const float delayed = line[(position_ - delay_[tap]) & (kLine - 1)];
            damped_[tap] = delayed * damping_ + damped_[tap] * (1.0F - damping_);
            const float r = feedback_[tap];
            line[position_] = signal + damped_[tap] * r;
            signal = delayed * (1.0F - r * r) - signal * r;
        }
        position_ = (position_ + 1) & (kLine - 1);
        last_ = x;
        left += x[0] * volume_ * mix_;
        right += x[1] * volume_ * mix_;
    }

private:
    static constexpr std::size_t kLine = 16384;  // as the driver; 0.34 s at 48 kHz fits
    static constexpr float kRamp = 1.0F / 240.0F;
    void Activate(int preset) {
        active_ = preset >= 0 && static_cast<std::size_t>(preset) < presets_.size() ? preset : -1;
        if (active_ < 0) return;
        const auto& p = presets_[static_cast<std::size_t>(active_)];
        std::ranges::fill(lines_, 0.0F);
        damped_ = {};
        last_ = {};
        volume_ = p.volume;
        const float b = 1.0F - std::cos(6.282F * p.cutoff_hz / kSampleRate);
        damping_ = std::sqrt(b * (b + 2.0F)) - b;
        for (std::size_t tap = 0; tap < 6; ++tap) {
            feedback_[tap] = 1.0F - p.gain[tap];
            delay_[tap] = std::clamp<std::size_t>(static_cast<std::size_t>(p.delay_seconds[tap] * kSampleRate), 1, kLine - 1);
        }
    }
    std::vector<Preset> presets_;
    std::vector<float> lines_;
    std::atomic<int> selected_{-1};
    // audio thread
    int active_{-1};
    float mix_{}, volume_{}, damping_{};
    std::array<float, 6> feedback_{}, damped_{};
    std::array<std::size_t, 6> delay_{};
    std::array<float, 2> last_{};
    std::size_t position_{};
};

}  // namespace hpvr::quest::reverb
